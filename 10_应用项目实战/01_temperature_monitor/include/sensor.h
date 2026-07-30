#ifndef SENSOR_H
#define SENSOR_H

/* 从指定文件读取毫摄氏度数值，例如 40500 表示 40.500°C。 */
int sensor_read_milli_c(const char *path, int *temperature_milli_c);

#endif

