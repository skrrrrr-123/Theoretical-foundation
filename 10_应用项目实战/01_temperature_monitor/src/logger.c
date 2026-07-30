#include "logger.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/*
    循环向fd写入数据，直到全部写入或发生错误。成功返回 0，失败返回 -1。
    出现信号中断的情况，继续写入剩余数据。
*/
static int write_all(int fd, const char *data, size_t length)
{
    while (length > 0) {
        ssize_t written = write(fd, data, length);
        if (written > 0) {
            data += written;
            length -= (size_t)written;
        } else if (written == -1 && errno == EINTR) {
            continue;
        } else {
            perror("write log");
            return -1;
        }
    }
    return 0;
}

int logger_log(const char *path, const char *level, const char *format, ...)
{
    char message[384];
    va_list arguments;
    va_start(arguments, format);
    int message_length = vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);//在message里面存入格式化后的日志消息，message_length是消息的长度

    if (message_length < 0 || (size_t)message_length >= sizeof(message)) {
        fprintf(stderr, "log message is too long\n");
        return -1;
    }

    time_t now = time(NULL);
    struct tm local_time;
    if (localtime_r(&now, &local_time) == NULL) {
        perror("localtime_r");
        return -1;
    }//获取当前时间并转换为本地时间，存入local_time结构体中

    char line[512];
    int line_length = snprintf(
        line, sizeof(line),
        "[%04d-%02d-%02d %02d:%02d:%02d] [%s] %s\n",
        local_time.tm_year + 1900,
        local_time.tm_mon + 1,
        local_time.tm_mday,
        local_time.tm_hour,
        local_time.tm_min,
        local_time.tm_sec,
        level,
        message);

    if (line_length < 0 || (size_t)line_length >= sizeof(line)) {
        fprintf(stderr, "formatted log line is too long\n");
        return -1;
    }

    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd == -1) {
        perror("open log");
        return -1;
    }

    int result = write_all(fd, line, (size_t)line_length);
    if (close(fd) == -1) {
        perror("close log");
        result = -1;
    }
    return result;
}//将日志消息格式化为带有时间戳和日志级别的行，并将其写入指定的日志文件中。

