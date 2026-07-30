#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#include <stddef.h>

#define APP_PATH_SIZE 256

struct app_config {
    char sensor_path[APP_PATH_SIZE];
    char log_path[APP_PATH_SIZE];
    int interval_ms;
    int threshold_milli_c;
    int sample_count;
};
/* 读取 key=value 配置。成功返回 0，失败返回 -1。 */
int app_config_load(const char *path, struct app_config *config);

#endif

