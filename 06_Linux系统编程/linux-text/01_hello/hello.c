/*
 * hello.c - 最基础的嵌入式Linux程序
 *
 * 学习要点:
 * 1. main函数的参数 argc/argv (命令行参数)
 * 2. 标准输入输出 (printf, fprintf)
 * 3. 系统调用 (write, read)
 * 4. 返回值和错误处理
 * 5. 文件操作基础
 */

#include <stdio.h>      /* printf, fprintf */
#include <stdlib.h>     /* exit, atoi */
#include <string.h>     /* strlen, strcmp */
#include <unistd.h>     /* write, read, close, getpid */
#include <fcntl.h>      /* open, O_WRONLY, O_CREAT */
#include <errno.h>      /* errno, perror */

/* 宏定义: 嵌入式开发中常用宏来管理常量 */
#define APP_NAME    "hello"
#define APP_VERSION "1.0"
#define LOG_FILE    "/tmp/hello.log"

/*
 * 简单的日志函数 - 嵌入式开发中常用的调试手段
 * level: 日志级别 (INFO, WARN, ERROR)
 * msg:   日志内容
 */
static void log_message(const char *level, const char *msg)    
{
    printf("[%s] %s: %s\n", level, APP_NAME, msg);                       //就是简单的打印日志到标准输出
}

/*
 * 演示系统调用方式写文件
 * 嵌入式开发中经常直接使用系统调用, 而不是标准库函数
 */
static int write_log_file(const char *path, const char *content)
{
    int fd;  /* 文件描述符 - Linux中一切皆文件 */

    /* open() 系统调用: 打开或创建文件
     * O_WRONLY: 只写模式
     * O_CREAT:  文件不存在则创建
     * O_TRUNC:  清空已有内容
     * 0644:     文件权限 (所有者可读写, 其他用户只读)
     */
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        /* perror会打印错误原因, 嵌入式调试必备 */
        perror("open failed");
        return -1;
    }

    /* write() 系统调用: 向文件描述符写入数据
     * 返回值: 实际写入的字节数, 失败返回-1
     */
    ssize_t written = write(fd, content, strlen(content));   //written是实际写入的字节数, content是要写入的内容, strlen(content)是内容的长度
    if (written < 0) {
        perror("write failed");
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

int main(int argc, char *argv[])    //两个参数即一个是命令行参数的个数, 一个是命令行参数的数组
{
    /* getpid() 获取当前进程ID - 嵌入式中用于区分不同进程 */
    printf("=== %s v%s (PID: %d) ===\n", APP_NAME, APP_VERSION, getpid());

    /* 处理命令行参数 */
    if (argc > 1) {
        /* strcmp比较字符串, 返回0表示相等 */
        if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
            printf("用法: %s [选项] [消息]\n", argv[0]);
            printf("选项:\n");
            printf("  -h, --help    显示帮助\n");
            printf("  -v, --version 显示版本\n");
            printf("  -w, --write   写入日志文件\n");
            return 0;
        }

        if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0) {
            printf("版本: %s\n", APP_VERSION);
            return 0;
        }

        if (strcmp(argv[1], "--write") == 0 || strcmp(argv[1], "-w") == 0) {
            const char *msg = (argc > 2) ? argv[2] : "默认日志消息";    //判断是否有第二个参数, 如果有就使用第二个参数作为日志消息, 否则使用默认消息
            log_message("INFO", "正在写入日志文件...");

            if (write_log_file(LOG_FILE, msg) == 0) {
                log_message("INFO", "日志写入成功");
            } else {
                log_message("ERROR", "日志写入失败");
                return 1;
            }
            return 0;
        }
    }

    /* 默认行为: 打印欢迎信息 */
    log_message("INFO", "程序启动成功");
    log_message("INFO", "这是一个基础的嵌入式Linux程序示例");

    /* 演示标准输入输出 */
    printf("\n--- 基础概念演示 ---\n");
    printf("1. printf()  - 标准输出函数\n");
    printf("2. write()   - 系统调用, 更底层\n");
    printf("3. open()    - 打开文件, 返回文件描述符\n");
    printf("4. close()   - 关闭文件描述符\n");
    printf("5. getpid()  - 获取进程ID\n");

    log_message("INFO", "程序正常退出");
    return 0;
}
