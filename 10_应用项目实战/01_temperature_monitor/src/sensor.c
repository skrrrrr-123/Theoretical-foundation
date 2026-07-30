#include "sensor.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int sensor_read_milli_c(const char *path, int *temperature_milli_c)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd == -1) {
        perror("open sensor");
        return -1;
    }

    char buffer[64];
    ssize_t received;
    do {
        received = read(fd, buffer, sizeof(buffer) - 1);
    } while (received == -1 && errno == EINTR);

    int saved_errno = errno;
    if (close(fd) == -1) {
        perror("close sensor");
    }

    if (received <= 0) {
        if (received == -1) {
            errno = saved_errno;
            perror("read sensor");
        } else {
            fprintf(stderr, "sensor file is empty: %s\n", path);
        }
        return -1;
    }

    buffer[received] = '\0';
    char *end = NULL;
    errno = 0;
    long value = strtol(buffer, &end, 10);
    while (end != NULL && isspace((unsigned char)*end)) {
        end++;
    }

    if (errno != 0 || end == buffer || end == NULL || *end != '\0' ||
        value < -100000 || value > 200000 ||
        value < INT_MIN || value > INT_MAX) {
        fprintf(stderr, "invalid sensor value in %s: %s\n", path, buffer);
        return -1;
    }

    *temperature_milli_c = (int)value;
    return 0;
}//读取数值之后转化为毫摄氏度数值并存入temperature_milli_c指针指向的变量中，成功返回0，失败返回-1。

