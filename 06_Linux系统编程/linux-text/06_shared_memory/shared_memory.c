/*
 * shared_memory.c - POSIX 共享内存示例
 *
 * 学习要点:
 * 1. shm_open     创建或打开共享内存对象
 * 2. ftruncate    设置共享内存大小
 * 3. mmap         把共享内存映射到进程地址空间
 * 4. sem_t        POSIX 信号量, 用于进程间同步
 * 5. 两个独立进程(writer/reader)通过共享内存通信
 *
 * writer 和 reader 是两个独立进程。共享内存适合传递较大数据或共享状态，
 * 但它本身不提供同步，所以示例把进程共享信号量也放进共享内存。
 *
 * 共享内存原理:
 *   内核分配一块物理内存, 同时映射到多个进程的虚拟地址空间
 *   多个进程访问同一块物理内存, 直接读写, 无需数据拷贝
 *   是最快的 IPC 方式(没有内核拷贝开销)，需要自己用信号量做一个同步机制
 */

#define _POSIX_C_SOURCE 200809L    /* 启用 POSIX 标准函数 */

#include <errno.h>         /* errno, EINTR, EEXIST, ETIMEDOUT */
#include <fcntl.h>         /* O_CREAT, O_EXCL, O_RDWR */
#include <semaphore.h>     /* sem_init, sem_wait, sem_post, sem_timedwait */
#include <stdint.h>        /* uint32_t */
#include <stdio.h>         /* printf, fprintf, snprintf */
#include <stdlib.h>        /* EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>        /* memset, strcmp, strerror */
#include <sys/mman.h>      /* shm_open, mmap, munmap, shm_unlink */
#include <sys/stat.h>      /* ftruncate, mode constants */
#include <time.h>          /* clock_gettime, struct timespec */
#include <unistd.h>        /* close */

#define SHM_NAME "/linux_text_shared_memory"    /* 共享内存对象名称, 以/开头 */
#define SHM_MAGIC 0x4C545854U                   /* 魔数: 用于校验共享内存是否已初始化 */
#define MESSAGE_SIZE 256                        /* 消息缓冲区大小 */

/*
 * 共享内存中的数据结构
 * 这个结构体直接放在共享内存里, 多个进程都能访问
 *
 * 包含:
 * - magic:      魔数, 校验是否已初始化
 * - mutex:      互斥信号量, 保护数据读写
 * - data_ready: 数据就绪信号量, 通知 reader 有新数据
 * - sequence:   消息序号, 每次写入递增
 * - message:    消息内容
 */
struct shared_block {
    uint32_t magic;              /* 魔数校验 */
    sem_t mutex;                 /* 互斥信号量: 保护 sequence 和 message */
    sem_t data_ready;            /* 数据就绪信号量: writer 写完后通知 reader */
    unsigned int sequence;       /* 消息序号 */
    char message[MESSAGE_SIZE];  /* 消息内容 */
};

/*
 * 把共享内存映射到进程地址空间
 * fd: 共享内存文件描述符
 * 返回: 映射后的地址, 失败返回 NULL
 *
 * mmap 参数说明:
 *   NULL:            让内核自动选择映射地址
 *   sizeof(...):     映射大小
 *   PROT_READ|WRITE: 可读可写
 *   MAP_SHARED:      共享映射(修改对其他进程可见)
 *   fd:              共享内存文件描述符
 *   0:               偏移量(从头开始)
 */
static struct shared_block *map_block(int fd)
{
    void *address = mmap(NULL, sizeof(struct shared_block),
                         PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (address == MAP_FAILED) {
        perror("mmap");
        return NULL;
    }
    return address;  //返回的是一个虚拟地址，对应的进程访问的是虚拟地址，
                     //但是内核会把这个虚拟地址映射到同一块物理内存上，所以不同进程访问的其实是同一块物理内存
}

/*
 * 初始化共享内存块(只在第一次创建时调用)
 * 清零整个结构体, 初始化两个信号量
 *
 * sem_init 参数:
 *   &block->mutex: 信号量地址
 *   1:             pshared=1, 表示可在进程间共享(不是线程间)
 *   1:             初始值=1, mutex 信号量初始为 1(可用)
 *
 *   &block->data_ready: pshared=1, 初始值=0(没有数据)
 */
static int initialize_block(struct shared_block *block)
{
    memset(block, 0, sizeof(*block)); //清零结构体

    /* mutex 信号量: 初始值 1, 同一时刻只有一个进程能操作数据 */
    if (sem_init(&block->mutex, 1, 1) == -1) {
        perror("sem_init mutex");
        return -1;
    }
//sem_init(&block->mutex,    1, 1);
//            ↑              ↑  ↑
//      信号量地址     pshared 初始值   	pshared=1，进程间共享（0 表示只能线程间共享）
    /* data_ready 信号量: 初始值 0, 表示没有数据可读
     * writer 写完后 sem_post 使值+1, reader 等待值>0 */
    if (sem_init(&block->data_ready, 1, 0) == -1) {
        perror("sem_init data_ready");
        sem_destroy(&block->mutex);
        return -1;
    }

    block->magic = SHM_MAGIC;    /* 写入魔数, 标记已初始化 */
    return 0;
}

/*
 * writer 进程: 创建共享内存, 写入消息
 * message: 要写入的消息
 *
 * 流程:
 *   1. shm_open 创建或打开共享内存
 *   2. ftruncate 设置大小
 *   3. mmap 映射到地址空间
 *   4. 加锁 → 写入数据 → 解锁 → 通知 reader
 *   5. munmap 解除映射
 */
static int writer_main(const char *message)
{
    int created = 0;

    /* shm_open: 创建或打开共享内存对象
     * O_CREAT|O_EXCL: 创建新的, 如果已存在则失败
     * O_RDWR: 可读可写
     * 0600: 所有者可读写
     *
     * 如果已存在(EEXIST), 则以 O_RDWR 方式打开
     */
    int fd = shm_open(SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd >= 0) {
        created = 1;    /* 新创建的, 需要初始化 */

        /* ftruncate: 设置共享内存大小
         * 共享内存刚创建时大小为 0, 必须设置大小才能使用
         */
        if (ftruncate(fd, sizeof(struct shared_block)) == -1) {
            perror("ftruncate");
            close(fd);
            shm_unlink(SHM_NAME);    /* 失败时删除共享内存 */
            return EXIT_FAILURE;
        }
    } else if (errno == EEXIST) {
        /* 已存在, 直接打开 */
        fd = shm_open(SHM_NAME, O_RDWR, 0600);
    }

    if (fd == -1) {
        perror("shm_open writer");
        return EXIT_FAILURE;
    }

    /* 映射到进程地址空间 */
    struct shared_block *block = map_block(fd);
    close(fd);    /* 映射后 fd 可以关闭, 映射仍然有效 */
    if (block == NULL) {
        return EXIT_FAILURE;
    }

    /* 如果是新创建的, 初始化信号量和魔数 */
    if (created && initialize_block(block) == -1) {
        munmap(block, sizeof(*block));
        shm_unlink(SHM_NAME);
        return EXIT_FAILURE;
    }

    /* 校验魔数: 如果共享内存没有初始化过, 提示用户先 cleanup */
    if (block->magic != SHM_MAGIC) {
        fprintf(stderr, "shared memory is not initialized; run --cleanup and retry\n");
        munmap(block, sizeof(*block));
        return EXIT_FAILURE;
    }

    /* 加锁: sem_wait 使 mutex 减 1, 如果已经是 0 则阻塞等待 */
    while (sem_wait(&block->mutex) == -1 && errno == EINTR) {
        /* 被信号打断时重试 */
    }

    /* 写入数据 */
    block->sequence++;
    snprintf(block->message, sizeof(block->message), "%s", message);
    unsigned int sequence = block->sequence;

    /* 解锁: sem_post 使 mutex 加 1 */
    sem_post(&block->mutex);

    /* 通知 reader: data_ready 加 1, 唤醒等待的 reader */
    sem_post(&block->data_ready);

    printf("[writer] sequence=%u, message=%s\n", sequence, message);

    /* 解除映射 */
    munmap(block, sizeof(*block));
    return EXIT_SUCCESS;
}

/*
 * reader 进程: 打开共享内存, 读取消息
 *
 * 流程:
 *   1. shm_open 打开共享内存(必须先启动 writer)
 *   2. mmap 映射到地址空间
 *   3. 等待 data_ready 信号量(有数据可读)
 *   4. 加锁 → 读取数据 → 解锁
 *   5. munmap 解除映射
 */
static int reader_main(void)
{
    /* 打开已存在的共享内存 */
    int fd = shm_open(SHM_NAME, O_RDWR, 0600);
    if (fd == -1) {
        perror("shm_open reader (start writer first)");
        return EXIT_FAILURE;
    }

    /* 映射到进程地址空间 */
    struct shared_block *block = map_block(fd);
    close(fd);
    if (block == NULL) {
        return EXIT_FAILURE;
    }

    /* 校验魔数 */
    if (block->magic != SHM_MAGIC) {
        fprintf(stderr, "shared memory magic mismatch\n");
        munmap(block, sizeof(*block));
        return EXIT_FAILURE;
    }

    /* 设置超时时间: 最多等 5 秒 */
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);    /* 获取当前时间 */
    deadline.tv_sec += 5;                         /* 加 5 秒 */

    /* sem_timedwait: 等待 data_ready 信号量, 超时返回错误
     * 如果 data_ready 值 > 0, 立即返回(有数据)
     * 如果 = 0, 阻塞等待直到 sem_post 或超时
     */
    while (sem_timedwait(&block->data_ready, &deadline) == -1) {
        if (errno == EINTR) {
            continue;    /* 被信号打断, 继续等 */
        }
        if (errno == ETIMEDOUT) {
            fprintf(stderr, "reader timed out waiting for data\n");
        } else {
            perror("sem_timedwait");
        }
        munmap(block, sizeof(*block));
        return EXIT_FAILURE;
    }

    /* 加锁读取数据 */
    while (sem_wait(&block->mutex) == -1 && errno == EINTR) {
        /* 被信号打断时重试 */
    }

    printf("[reader] sequence=%u, message=%s\n",
           block->sequence, block->message);

    /* 解锁 */
    sem_post(&block->mutex);

    munmap(block, sizeof(*block));
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    /* reader 子命令: 读取共享内存 */
    if (argc == 2 && strcmp(argv[1], "reader") == 0) {
        return reader_main();
    }

    /* writer 子命令: 写入共享内存 */
    if (argc >= 2 && strcmp(argv[1], "writer") == 0) {
        const char *message = argc >= 3 ? argv[2] : "default message";
        return writer_main(message);
    }

    /* --cleanup 子命令: 删除共享内存对象
     * 共享内存是持久化的, 即使进程退出也存在
     * 需要手动 shm_unlink 删除
     */
    if (argc == 2 && strcmp(argv[1], "--cleanup") == 0) {
        if (shm_unlink(SHM_NAME) == -1 && errno != ENOENT) {
            perror("shm_unlink");
            return EXIT_FAILURE;
        }
        printf("[cleanup] removed %s\n", SHM_NAME);
        return EXIT_SUCCESS;
    }

    fprintf(stderr,
            "usage:\n"
            "  %s writer [message]\n"
            "  %s reader\n"
            "  %s --cleanup\n",
            argv[0], argv[0], argv[0]);
    return EXIT_FAILURE;
}
