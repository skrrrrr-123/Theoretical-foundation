#include "app_config.h"
#include "logger.h"
#include "sensor.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static volatile sig_atomic_t running = 1;

static void stop_handler(int signal_number)
{
    (void)signal_number;
    /* 信号处理函数中只修改简单标志，不执行 printf、malloc 等复杂操作。 */
    running = 0;
}

static int install_signal_handlers(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_handler;
    sigemptyset(&action.sa_mask);//清空信号集，表示在处理信号时不阻塞其他信号
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return -1;
    }
    return 0;
}

static void sleep_ms(int milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,
        .tv_nsec = (long)(milliseconds % 1000) * 1000000L,
    };
    while (running && nanosleep(&delay, &delay) == -1 && errno == EINTR) {
        /* 收到退出信号后，running 变为 0，循环不会继续睡眠。 */
    }
}

static void print_usage(const char *program)
{
    printf("usage: %s [-c config_file]\n", program);
}

int main(int argc, char *argv[])
{
    const char *config_path = "config/app.conf";

    if (argc == 3 && strcmp(argv[1], "-c") == 0) {
        config_path = argv[2];
    } else if (argc == 2 &&
               (strcmp(argv[1], "-h") == 0 ||
                strcmp(argv[1], "--help") == 0)) {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    } else if (argc != 1) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    struct app_config config;
    if (app_config_load(config_path, &config) == -1) {
        return EXIT_FAILURE;
    }
    if (install_signal_handlers() == -1) {
        return EXIT_FAILURE;
    }

    printf("temperature monitor started\n");
    printf("  sensor:    %s\n", config.sensor_path);
    printf("  log:       %s\n", config.log_path);
    printf("  interval:  %d ms\n", config.interval_ms);
    printf("  threshold: %.3f C\n", config.threshold_milli_c / 1000.0);
    printf("  samples:   %d (0 means forever)\n", config.sample_count);

    if (logger_log(config.log_path, "INFO", "application started") == -1) {
        fprintf(stderr, "warning: startup log could not be written\n");
    }

    int attempts = 0;
    int successful_samples = 0;
    int alarms = 0;

    while (running &&
           (config.sample_count == 0 || attempts < config.sample_count)) {
        attempts++;
        int temperature;

        if (sensor_read_milli_c(config.sensor_path, &temperature) == -1) {
            fprintf(stderr, "[ERROR] sample %d failed\n", attempts);
            logger_log(config.log_path, "ERROR",
                       "sample %d failed", attempts);
        } else {
            successful_samples++;
            int alarm = temperature >= config.threshold_milli_c;
            if (alarm) {
                alarms++;
            }

            printf("[%s] sample=%d temperature=%.3f C\n",
                   alarm ? "ALARM" : "INFO",
                   attempts,
                   temperature / 1000.0);

            logger_log(config.log_path,
                       alarm ? "ALARM" : "INFO",
                       "sample=%d temperature_milli_c=%d threshold_milli_c=%d",
                       attempts, temperature, config.threshold_milli_c);
        }

        if (running &&
            (config.sample_count == 0 || attempts < config.sample_count)) {
            sleep_ms(config.interval_ms);
        }
    }

    printf("temperature monitor stopped: attempts=%d success=%d alarms=%d\n",
           attempts, successful_samples, alarms);
    logger_log(config.log_path, "INFO",
               "application stopped: attempts=%d success=%d alarms=%d",
               attempts, successful_samples, alarms);

    return successful_samples > 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

