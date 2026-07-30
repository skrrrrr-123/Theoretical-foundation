/*
 * thread_queue.c - 线程安全的生产者/消费者队列
 *
 * 学习要点:
 * 1. pthread_mutex_t  互斥锁, 保护共享数据
 * 2. pthread_cond_t   条件变量, 线程间通知
 * 3. 环形队列的实现
 * 4. 多线程协作: 1个生产者 + 2个消费者
 *
 * 典型应用:
 * - 采集线程把传感器数据放入队列
 * - 处理线程从队列取数据进行算法计算、存储或网络发送
 */

#define _POSIX_C_SOURCE 200809L    /* 启用 POSIX 标准函数, 如 nanosleep ，或者加#define _GNU_SOURCE，什么函数都能用*/

#include <errno.h>         /* errno, EINTR */
#include <pthread.h>       /* pthread_create, mutex, cond */
#include <stdio.h>         /* printf, fprintf */
#include <stdlib.h>        /* strtol, EXIT_SUCCESS */
#include <string.h>        /* strerror */
#include <time.h>          /* nanosleep, struct timespec */

#define QUEUE_CAPACITY 8   /* 队列最大容量 */
#define CONSUMER_COUNT 2   /* 消费者线程数量 */

/*
 * 工作队列结构体: 环形缓冲区 + 同步原语
 *
 * 环形队列原理:
 *   items[0..7] 是固定大小数组
 *   head: 下次取数据的位置
 *   tail: 下次放数据的位置，所以队尾写入，队首读取
 *   count: 当前队列中的数据个数
 *   head 和 tail 到末尾后会绕回开头(取模), 形成"环"
 */
struct work_queue {
    int items[QUEUE_CAPACITY];     /* 数据存储数组 */
    size_t head;                   /* 队头索引: 下次读取的位置 */
    size_t tail;                   /* 队尾索引: 下次写入的位置 */
    size_t count;                  /* 当前队列中的元素个数 */
    int closed;                    /* 队列关闭标志: 1=已关闭 */
    pthread_mutex_t mutex;         /* 互斥锁: 保护队列数据, 同一时刻只有一个线程能操作队列 */
    pthread_cond_t not_empty;      /* 条件变量: 队列非空时通知消费者 */
    pthread_cond_t not_full;       /* 条件变量: 队列非满时通知生产者 */
};

/* 生产者线程的参数结构体 */
struct producer_arg {
    struct work_queue *queue;      /* 操作哪个队列 */
    int item_count;                /* 要生产多少个数据 */
};

/* 消费者线程的参数结构体 */
struct consumer_arg {
    struct work_queue *queue;      /* 操作哪个队列 */
    int id;                        /* 消费者编号(用于打印区分) */
    long sum;                      /* 本消费者消费的数据总和 */
};

/*
 * 毫秒级睡眠函数
 * milliseconds: 要睡眠的毫秒数
 *
 * nanosleep() 比 usleep() 更精确, 且是 POSIX 标准
 * 如果被信号中断(errno==EINTR), 会继续睡完剩余时间
 */
static void sleep_ms(long milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,                    /* 秒部分 */
        .tv_nsec = (milliseconds % 1000) * 1000000L,      /* 纳秒部分 */
    };

    /* nanosleep 被信号中断时, delay 会更新为剩余时间, 继续睡 */
    while (nanosleep(&delay, &delay) == -1 && errno == EINTR) {
        /* 被信号打断时, 继续睡完剩余时间 */
    }
}

/*
 * 向队列推入一个数据(生产者调用)
 * queue: 目标队列
 * value: 要推入的数据
 * 返回: 0=成功, -1=队列已关闭
 *
 * 流程:
 *   1. 加锁(同一时刻只有一个线程能操作队列)
 *   2. 队列满了就等待(not_full 条件变量)
 *   3. 数据放入 tail 位置, tail 前进一位(取模实现环绕)
 *   4. count++, 通知消费者(not_empty)
 *   5. 解锁
 */
static int queue_push(struct work_queue *queue, int value)
{
    pthread_mutex_lock(&queue->mutex);   // 加锁, 保护队列数据

    /* 队列满了且没关闭: 等待消费者取走数据
     * 用 while 不用 if: 防止虚假唤醒(spurious wakeup)
     * 被唤醒后重新检查条件, 不满足就继续等
     */
    while (queue->count == QUEUE_CAPACITY && !queue->closed) {
        pthread_cond_wait(&queue->not_full, &queue->mutex);
    }  //等待非满消息到来，当消息到来就继续往下执行

    /* 队列已关闭: 不再推入数据, 返回-1 */
    if (queue->closed) {
        pthread_mutex_unlock(&queue->mutex);
        return -1;
    }

    /* 在 tail 位置放入数据 */
    queue->items[queue->tail] = value;

    /* tail 前进一位, 取模实现环绕
     * 例如 QUEUE_CAPACITY=8, tail=7 时, (7+1)%8=0, 回到开头
     */
    queue->tail = (queue->tail + 1U) % QUEUE_CAPACITY;
    queue->count++;

    /* 通知消费者: 队列有数据了(not_empty) */
    pthread_cond_signal(&queue->not_empty);
    pthread_mutex_unlock(&queue->mutex);
    return 0;
}

/*
 * 从队列弹出一个数据(消费者调用)
 * queue: 目标队列
 * value: 输出参数, 存储取出的数据
 * 返回: 1=成功取到数据, 0=队列关闭且已空(退出信号)
 *
 * 流程:
 *   1. 加锁
 *   2. 队列空且没关闭: 等待生产者放入数据
 *   3. 从 head 位置取出数据, head 前进一位(取模实现环绕)
 *   4. count--, 通知生产者(not_full)
 *   5. 解锁
 */
static int queue_pop(struct work_queue *queue, int *value)
{
    pthread_mutex_lock(&queue->mutex);

    /* 队列空且没关闭: 等待生产者放入数据 */
    while (queue->count == 0 && !queue->closed) {
        pthread_cond_wait(&queue->not_empty, &queue->mutex);
    }

    /* 队列空且已关闭: 所有数据都消费完了, 返回0通知消费者退出 */
    if (queue->count == 0 && queue->closed) {
        pthread_mutex_unlock(&queue->mutex);
        return 0;
    }

    /* 从 head 位置取出数据 */
    *value = queue->items[queue->head];

    /* head 前进一位, 取模实现环绕 */
    queue->head = (queue->head + 1U) % QUEUE_CAPACITY;
    queue->count--;

    /* 通知生产者: 队列有空位了(not_full) */
    pthread_cond_signal(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
    return 1;
}

/*
 * 关闭队列(生产者生产完毕后调用)
 * 设置 closed 标志, 并唤醒所有等待中的线程
 * 消费者被唤醒后发现队列关闭且为空, 就会退出
 */
static void queue_close(struct work_queue *queue)
{
    pthread_mutex_lock(&queue->mutex);
    queue->closed = 1;

    /* broadcast 唤醒所有等待的线程(不只是一个)
     * 消费者在 not_empty 上等待, 生产者在 not_full 上等待
     * 都需要被唤醒, 检查 closed 状态后退出
     */
    pthread_cond_broadcast(&queue->not_empty);
    pthread_cond_broadcast(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
}

/*
 * 生产者线程函数
 * 循环生产 item_count 个数据, 每个间隔 30ms
 * 生产完毕后关闭队列, 通知消费者退出
 */
static void *producer_main(void *arg)
{
    struct producer_arg *producer = arg;

    for (int value = 1; value <= producer->item_count; value++) {
        /* queue_push 返回-1 表示队列已关闭, 停止生产 */
        if (queue_push(producer->queue, value) != 0) {
            break;
        }
        printf("[producer] produced %d\n", value);
        sleep_ms(30);    /* 模拟生产耗时 */
    }

    /* 生产完毕, 关闭队列
     * 消费者会继续消费队列中剩余的数据
     * 消费完后发现队列关闭, 就会退出
     */
    queue_close(producer->queue);
    return NULL;
}

/*
 * 消费者线程函数
 * 不断从队列取数据, 直到队列关闭且为空
 * 每个消费者独立累加自己消费的数据总和
 */
static void *consumer_main(void *arg)
{
    struct consumer_arg *consumer = arg;
    int value;

    /* queue_pop 返回0 表示队列关闭且为空, 退出循环 */
    while (queue_pop(consumer->queue, &value)) {
        consumer->sum += value;
        printf("[consumer %d] consumed %d\n", consumer->id, value);
        sleep_ms(50);    /* 模拟消费耗时(比生产慢, 队列会堆积) */
    }

    printf("[consumer %d] exit, local sum=%ld\n",
           consumer->id, consumer->sum);
    return NULL;
}

/*
 * 解析命令行参数: 要生产的项目数量
 * text: 字符串参数
 * 返回: 解析后的整数(1~100000), 失败返回-1
 */
static int parse_item_count(const char *text)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);    //字符串转成10进制整数

    /* 检查:
     * end == text: 没有解析出任何数字
     * *end != '\0': 字符串后面有多余字符(如 "12abc")
     * value <= 0: 必须是正数
     * value > 100000: 防止测试时间过长
     */
    if (end == text || *end != '\0' || value <= 0 || value > 100000) {
        return -1;
    }
    return (int)value;
}

int main(int argc, char *argv[])
{
    int item_count = 20;    /* 默认生产20个数据 */

    /* 初始化队列: 用宏初始化互斥锁和条件变量为默认值 */
    struct work_queue queue = {
        .mutex = PTHREAD_MUTEX_INITIALIZER,       /* 静态初始化互斥锁 */
        .not_empty = PTHREAD_COND_INITIALIZER,    /* 静态初始化条件变量 */
        .not_full = PTHREAD_COND_INITIALIZER,     /* 静态初始化条件变量 */
    };

    pthread_t producer_thread;
    pthread_t consumer_threads[CONSUMER_COUNT];  //一个生产者线程 + 两个消费者线程
    struct producer_arg producer = { .queue = &queue, .item_count = item_count };
    struct consumer_arg consumers[CONSUMER_COUNT];

    /* 解析命令行参数 */
    if (argc > 1) {
        item_count = parse_item_count(argv[1]);
        if (item_count < 0) {
            fprintf(stderr, "usage: %s [item_count: 1..100000]\n", argv[0]);
            return EXIT_FAILURE;
        }
        producer.item_count = item_count;
    }

    /* 先创建消费者(它们会阻塞等待队列非空) */
    for (int i = 0; i < CONSUMER_COUNT; i++) {
        consumers[i] = (struct consumer_arg){ .queue = &queue, .id = i + 1 };
        int rc = pthread_create(&consumer_threads[i], NULL,
                                consumer_main, &consumers[i]);
        if (rc != 0) {
            /* 创建失败: 关闭队列, 等待已创建的消费者退出 */
            fprintf(stderr, "pthread_create consumer: %s\n", strerror(rc));
            queue_close(&queue);
            for (int j = 0; j < i; j++) {
                pthread_join(consumer_threads[j], NULL);
            }
            return EXIT_FAILURE;
        }
    }

    /* 创建生产者 */
    int rc = pthread_create(&producer_thread, NULL, producer_main, &producer);
    if (rc != 0) {
        fprintf(stderr, "pthread_create producer: %s\n", strerror(rc));
        queue_close(&queue);
        for (int i = 0; i < CONSUMER_COUNT; i++) {
            pthread_join(consumer_threads[i], NULL);
        }
        return EXIT_FAILURE;
    }

    /* 等待生产者结束 */
    pthread_join(producer_thread, NULL);

    /* 等待所有消费者结束, 累加总和 */
    long total = 0;
    for (int i = 0; i < CONSUMER_COUNT; i++) {
        pthread_join(consumer_threads[i], NULL);
        total += consumers[i].sum;
    }

    /* 验证: 所有消费者消费的总和应该等于 1+2+...+item_count
     * 用等差数列求和公式: n*(n+1)/2
     */
    printf("[main] total=%ld, expected=%ld\n",
           total, (long)item_count * (item_count + 1L) / 2L);

    /* 销毁互斥锁和条件变量, 释放资源 */
    pthread_cond_destroy(&queue.not_empty);
    pthread_cond_destroy(&queue.not_full);
    pthread_mutex_destroy(&queue.mutex);

    /* 总和正确返回成功, 否则返回失败 */
    return total == (long)item_count * (item_count + 1L) / 2L
        ? EXIT_SUCCESS : EXIT_FAILURE;
}
