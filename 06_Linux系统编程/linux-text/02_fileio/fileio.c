/*
 * fileio.c - 文件IO操作示例
 *
 * 学习要点:
 * 1. read() 读文件
 * 2. lseek() 移动文件位置
 * 3. stat() 获取文件信息
 * 4. 复制文件的实现
 * 5. 缓冲区读写
 */
                        //fprintf可以输出到指定的位置
#include <stdio.h>      /* printf, fprintf */
#include <stdlib.h>     /* exit */
#include <string.h>     /* strlen */
#include <unistd.h>     /* read, write, close, lseek */
#include <fcntl.h>      /* open, O_WRONLY, O_CREAT, O_TRUNC */
#include <errno.h>      /* errno, perror */
#include <sys/stat.h>   /* stat, struct stat, 文件信息 */

#define TEST_FILE    "/tmp/fileio_test.txt"
#define COPY_FILE    "/tmp/fileio_copy.txt"
#define BUF_SIZE     1024

/*
 * 向文件写入内容
 * path:    文件路径
 * content: 要写入的字符串内容
 * 返回值:  0=成功, -1=失败
 *
 * 系统调用说明:
 *   open()  - 打开或创建文件, 返回文件描述符(fd)
 *   write() - 向fd写入数据, 返回实际写入字节数
 *   close() - 关闭fd, 释放资源
 */
static int write_file(const char *path, const char *content)
{
    /* open() 系统调用: 打开或创建文件
     * O_WRONLY: 只写模式
     * O_CREAT:  文件不存在则创建
     * O_TRUNC:  文件存在则清空内容
     * 0644:     文件权限, 所有者可读写(6), 其他用户只读(4)
     * 返回值:   文件描述符(>=0), 失败返回-1
     */
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open for write");    /* 打印错误原因, 如"open for write: Permission denied" */
        return -1;
    }

    /* write() 系统调用: 向文件描述符写入数据
     * fd:        文件描述符
     * content:   要写入的数据指针
     * strlen():  要写入的字节数
     * 返回值:    实际写入的字节数, 失败返回-1
     */
    ssize_t ret = write(fd, content, strlen(content));
    if (ret < 0) {
        perror("write");
        close(fd);     /* 出错也要关闭fd, 防止资源泄漏 */
        return -1;
    }

    printf("[INFO] 写入 %ld 字节到 %s\n", ret, path);
    close(fd);         /* 写完关闭fd */
    return 0;
}

/*
 * 读取文件全部内容并打印到终端
 * path:    文件路径
 * 返回值:  0=成功, -1=失败
 *
 * read() 每次最多读 BUF_SIZE-1 字节(留一位给 '\0')
 * 返回值: 实际读到的字节数, 0=文件结束(EOF), -1=错误
 */
static int read_file(const char *path)
{
    char buf[BUF_SIZE];

    /* O_RDONLY: 只读模式打开文件 */
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror("open for read");
        return -1;
    }

    ssize_t bytes;
    printf("[INFO] 读取文件 %s:\n", path);

    /* 循环读取: 每次最多读 BUF_SIZE-1 字节
     * 文件可能很大, 一次读不完, 所以要循环
     * read() 返回 0 表示读到文件末尾, 退出循环
     */
    while ((bytes = read(fd, buf, BUF_SIZE - 1)) > 0) {
        buf[bytes] = '\0';  /* 手动加字符串结尾符, 让printf能正常打印 */
        printf("%s", buf);
    }

    if (bytes < 0) {
        perror("read");
        close(fd);
        return -1;
    }

    printf("\n");
    close(fd);
    return 0;
}

/*
 * 复制文件: 从src复制到dst
 * src:     源文件路径
 * dst:     目标文件路径
 * 返回值:  0=成功, -1=失败
 *
 * 注意: write() 不一定一次写完所有数据(可能被信号中断等)
 * 所以写入部分也需要循环, 确保全部数据都写入
 */
static int copy_file(const char *src, const char *dst)
{
    char buf[BUF_SIZE];
    ssize_t bytes_read, bytes_written;

    /* 以只读方式打开源文件 */
    int fd_src = open(src, O_RDONLY);
    if (fd_src < 0) {
        perror("open src");
        return -1;
    }

    /* 以写入方式打开目标文件
     * O_WRONLY | O_CREAT | O_TRUNC: 写入, 不存在则创建, 存在则清空
     */
    int fd_dst = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd_dst < 0) {
        perror("open dst");
        close(fd_src);     /* 打开失败也要关闭已打开的源文件 */
        return -1;
    }

    /* 循环读取源文件, 写入目标文件 */
    while ((bytes_read = read(fd_src, buf, BUF_SIZE)) > 0) {
        /* write() 可能没有一次写完全部数据, 需要循环写
         * ptr: 当前写入位置指针
         * remaining: 剩余未写入的字节数
         */
        char *ptr = buf;
        ssize_t remaining = bytes_read;

        while (remaining > 0) {
            bytes_written = write(fd_dst, ptr, remaining);
            if (bytes_written < 0) {
                perror("write dst");
                close(fd_src);
                close(fd_dst);
                return -1;
            }
            remaining -= bytes_written;   /* 减去已写入的字节 */
            ptr += bytes_written;         /* 指针前进到未写入的位置 */
        }
    }

    close(fd_src);
    close(fd_dst);
    printf("[INFO] 文件复制完成: %s -> %s\n", src, dst);
    return 0;
}

/*
 * 使用stat获取文件信息
 * path:    文件路径
 * 返回值:  0=成功, -1=失败
 *
 * stat() 把文件的元信息(大小、权限、时间等)填充到 struct stat 结构体
 */
static int show_file_info(const char *path)
{
    struct stat st;

    /* stat() 获取文件元信息, 填充到st结构体
     * path: 文件路径
     * &st:  结构体指针, stat()会把信息写进去
     * 返回值: 0=成功, -1=失败
     */
    if (stat(path, &st) < 0) {
        perror("stat");
        return -1;
    }

    printf("[INFO] 文件信息: %s\n", path);
    printf("  大小: %ld 字节\n", st.st_size);         /* 文件大小(字节) */
    printf("  权限: %o\n", st.st_mode & 0777);         /* 八进制权限, 如644 */
    printf("  inode: %ld\n", st.st_ino);                /* inode编号, 文件系统中唯一标识 */

    /* 判断文件类型
     * S_ISREG(): 普通文件
     * S_ISDIR(): 目录
     * S_ISLNK(): 符号链接(软链接)
     * S_ISCHR(): 字符设备
     * S_ISBLK(): 块设备
     * S_ISFIFO(): 管道
     */
    if (S_ISREG(st.st_mode))
        printf("  类型: 普通文件\n");
    else if (S_ISDIR(st.st_mode))
        printf("  类型: 目录\n");
    else if (S_ISLNK(st.st_mode))
        printf("  类型: 符号链接\n");

    return 0;
}

/*
 * 使用lseek在文件中移动读写位置
 * path:    文件路径
 * 返回值:  0=成功, -1=失败
 *
 * lseek() 用来移动文件的读写位置(光标), 类似于翻书翻到某一页
 * 参数说明:
 *   SEEK_SET: 从文件开头算偏移
 *   SEEK_CUR: 从当前位置算偏移
 *   SEEK_END: 从文件末尾算偏移
 */
static int seek_demo(const char *path)
{
    char buf[16];

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return -1;
    }

    /* lseek(fd, 7, SEEK_SET): 从文件开头跳过7个字节
     * 文件内容: "Hello, Linux!\n这是第二行内容。\n嵌入式开发基础。\n"
     * 前7个字节是 "Hello, " (ASCII字符, 每个1字节)
     * 所以位置7正好是 "Linux" 的开头
     * 返回值: 移动后的位置(7)
     */
    off_t pos = lseek(fd, 7, SEEK_SET);
    printf("[INFO] lseek移动到位置: %ld\n", pos);

    /* 从位置7开始读取5个字节, 得到 "Linux" */
    ssize_t n = read(fd, buf, 5);
    if (n > 0) {
        buf[n] = '\0';
        printf("[INFO] 从位置7读取的内容: \"%s\"\n", buf);
    }

    /* 获取文件总大小的技巧:
     * lseek(fd, 0, SEEK_END): 移到文件末尾
     * 返回值就是文件开头到末尾的偏移量, 即文件大小
     */
    off_t size = lseek(fd, 0, SEEK_END);
    printf("[INFO] 文件总大小: %ld 字节\n", size);

    close(fd);
    return 0;
}

int main(void)
{
    printf("=== 文件IO操作演示 ===\n\n");

    /* 1. 写入测试文件 */
    printf("--- 1. 写入文件 ---\n");
    write_file(TEST_FILE, "Hello, Linux!\n这是第二行内容。\n嵌入式开发基础。\n");

    /* 2. 读取文件 */
    printf("\n--- 2. 读取文件 ---\n");
    read_file(TEST_FILE);

    /* 3. 获取文件信息 */
    printf("\n--- 3. 文件信息 ---\n");
    show_file_info(TEST_FILE);

    /* 4. 文件定位 */
    printf("\n--- 4. 文件定位(lseek) ---\n");
    seek_demo(TEST_FILE);

    /* 5. 复制文件 */
    printf("\n--- 5. 复制文件 ---\n");
    copy_file(TEST_FILE, COPY_FILE);
    show_file_info(COPY_FILE);

    /* 清理测试文件
     * unlink() 系统调用: 删除文件(减少硬链接计数)
     * 计数为0时, 文件真正被删除
     */
    unlink(TEST_FILE);
    unlink(COPY_FILE);    //删除两个目录项
    printf("\n[INFO] 测试文件已清理\n");

    return 0;
}
