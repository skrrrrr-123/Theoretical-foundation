#ifndef LOGGER_H
#define LOGGER_H

/* 追加一行带时间和级别的日志。成功返回 0，失败返回 -1。 */
int logger_log(const char *path, const char *level, const char *format, ...);

#endif

