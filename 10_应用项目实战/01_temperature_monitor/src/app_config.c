#include "app_config.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim(char *text)
{
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') {
        text++;
    }

    char *end = text + strlen(text);
    while (end > text &&
           (end[-1] == ' ' || end[-1] == '\t' ||
            end[-1] == '\r' || end[-1] == '\n')) {
        *--end = '\0';
    }
    return text;
}//去掉头尾空白

static int copy_path(char *destination, size_t capacity, const char *value)
{
    int length = snprintf(destination, capacity, "%s", value);
    if (length < 0 || (size_t)length >= capacity) {
        return -1;
    }
    return 0;
}//把 value 字符串复制到 destination 缓冲区中

static int parse_integer(const char *text, int minimum, int maximum, int *result)
{
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);

    if (errno != 0 || end == text || *end != '\0' ||
        value < minimum || value > maximum) {
        return -1;
    }
    *result = (int)value;
    return 0;
}

/*
    从path指定的配置文件中读取key=value配置，并将其存储在config结构体中。
*/
int app_config_load(const char *path, struct app_config *config)
{
    *config = (struct app_config){
        .sensor_path = "/tmp/temperature",
        .log_path = "/tmp/temperature_monitor.log",
        .interval_ms = 1000,
        .threshold_milli_c = 40000,
        .sample_count = 0,
    };

    FILE *file = fopen(path, "r");
    if (file == NULL) {
        perror("fopen config");
        return -1;
    }

    char line[512];
    unsigned int line_number = 0;

    while (fgets(line, sizeof(line), file) != NULL) {
        line_number++;
        char *content = trim(line);
        if (*content == '\0' || *content == '#') {
            continue;
        }

        char *separator = strchr(content, '=');
        if (separator == NULL) {
            fprintf(stderr, "config line %u: missing '='\n", line_number);
            fclose(file);
            return -1;
        }

        *separator = '\0';
        char *key = trim(content);
        char *value = trim(separator + 1);

        if (strcmp(key, "sensor_path") == 0) {
            if (*value == '\0' ||
                copy_path(config->sensor_path,
                          sizeof(config->sensor_path), value) == -1) {
                fprintf(stderr, "config line %u: invalid sensor_path\n",
                        line_number);
                fclose(file);
                return -1;
            }
        } else if (strcmp(key, "log_path") == 0) {
            if (*value == '\0' ||
                copy_path(config->log_path,
                          sizeof(config->log_path), value) == -1) {
                fprintf(stderr, "config line %u: invalid log_path\n",
                        line_number);
                fclose(file);
                return -1;
            }
        } else if (strcmp(key, "interval_ms") == 0) {
            if (parse_integer(value, 10, 3600000, &config->interval_ms) == -1) {
                fprintf(stderr, "config line %u: invalid interval_ms\n",
                        line_number);
                fclose(file);
                return -1;
            }
        } else if (strcmp(key, "threshold_milli_c") == 0) {
            if (parse_integer(value, -100000, 200000,
                              &config->threshold_milli_c) == -1) {
                fprintf(stderr,
                        "config line %u: invalid threshold_milli_c\n",
                        line_number);
                fclose(file);
                return -1;
            }
        } else if (strcmp(key, "sample_count") == 0) {
            if (parse_integer(value, 0, 1000000, &config->sample_count) == -1) {
                fprintf(stderr, "config line %u: invalid sample_count\n",
                        line_number);
                fclose(file);
                return -1;
            }
        } else {
            fprintf(stderr, "config line %u: unknown key '%s'\n",
                    line_number, key);
        }
    }

    if (ferror(file)) {
        perror("fgets config");
        fclose(file);
        return -1;
    }

    fclose(file);
    return 0;
}

