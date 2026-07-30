/*
 * inotify_config.c - 监听配置文件并热加载
 *
 * 学习要点:
 * 1. inotify_init1     创建 inotify 实例
 * 2. inotify_add_watch 添加文件/目录监听
 * 3. read              读取 inotify 事件
 * 4. 配置文件解析       key=value 格式解析
 * 5. 热加载机制         文件变化时自动重新加载配置
 *
 * inotify 是 Linux 内核提供的文件系统事件监控机制
 * 可以监听:
 * - 文件创建、删除、修改
 * - 目录内容变化
 * - 文件属性变化
 * - 文件关闭、移动
 *
 * 典型应用:
 * - 配置文件热加载: 修改配置后自动生效, 无需重启
 * - 日志文件监控: 实时监控日志文件变化
 * - 文件同步: 检测文件变化后触发同步
 * - 安全监控: 监控敏感文件的访问
 *
 * 热加载流程:
 *   1. 首次加载配置文件
 *   2. 创建 inotify 实例
 *   3. 监听配置文件所在目录
 *   4. 循环等待文件变化事件
 *   5. 事件触发时重新加载配置
 *   6. 应用新配置
 */

#define _POSIX_C_SOURCE 200809L    /* 启用 POSIX 标准函数 */

#include <errno.h>         /* errno, EINTR */
#include <limits.h>        /* PATH_MAX, NAME_MAX */
#include <stdio.h>         /* printf, fprintf, perror, fgets */
#include <stdlib.h>        /* strtol, EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>        /* strcmp, strlen, strchr, strrchr, memcpy */
#include <sys/inotify.h>   /* inotify_init1, inotify_add_watch, inotify_event */
#include <unistd.h>        /* read, close */

#define EVENT_BUFFER_SIZE 4096    /* inotify 事件缓冲区大小 */

/*
 * 应用配置结构体
 * 存储从配置文件解析出的参数
 */
struct app_config {
    char server_ip[64];    /* 服务器 IP 地址 */
    int port;              /* 服务器端口号 */
    int interval_ms;       /* 采集间隔(毫秒) */
};

/*
 * 去除字符串首尾空白字符
 * text: 输入字符串
 * 返回: 指向去除空白后字符串的指针
 *
 * 处理的空白字符: 空格、制表符、回车、换行
 * 直接修改原字符串, 在结尾处添加 '\0'
 */
static char *trim(char *text)
{
    /* 跳过开头的空白字符 */
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') {
        text++;
    }

    /* 去除结尾的空白字符 */
    char *end = text + strlen(text);
    while (end > text &&
           (end[-1] == ' ' || end[-1] == '\t' ||
            end[-1] == '\r' || end[-1] == '\n')) {
        *--end = '\0';
    }
    return text;
}

/*
 * 解析整数字符串
 * text:   要解析的字符串
 * minimum: 最小值
 * maximum: 最大值
 * result: 输出参数, 存储解析结果
 * 返回:   0=成功, -1=失败
 *
 * 检查:
 * 1. 是否有有效数字
 * 2. 是否有多余字符
 * 3. 是否在范围内
 */
static int parse_integer(const char *text, int minimum, int maximum, int *result)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);
    // 检查是否有效数字
    /* 检查解析结果 */
    if (end == text || *end != '\0' || value < minimum || value > maximum) {
        return -1;
    }
    *result = (int)value;
    return 0;
}

/*
 * 加载配置文件
 * path:   配置文件路径
 * config: 输出参数, 存储解析后的配置
 * 返回:   0=成功, -1=失败
 *
 * 配置文件格式:
 * - 每行一个配置项: key=value
 * - '#' 开头的行为注释
 * - 空行会被跳过
 * - 支持的配置项:
 *   - server_ip: 服务器 IP 地址
 *   - port: 端口号(1-65535)
 *   - interval_ms: 采集间隔(10-3600000毫秒)
 */
static int load_config(const char *path, struct app_config *config)
{
    /* 打开配置文件 */
    FILE *file = fopen(path, "r");   //以只读方式打开
    if (file == NULL) {
        perror("fopen config");
        return -1;
    }

    /* 默认配置值 */
    struct app_config next = {
        .server_ip = "127.0.0.1",
        .port = 8000,
        .interval_ms = 1000,
    };
    char line[256];
    unsigned int line_number = 0;

    /* 逐行读取配置文件 */
    while (fgets(line, sizeof(line), file) != NULL) {
        line_number++;

        /* 去除首尾空白 */
        char *content = trim(line);

        /* 跳过空行和注释行 */
        if (*content == '\0' || *content == '#') {
            continue;
        }

        /* 查找 '=' 分隔符，这块类似于将port=8000分割为port\08000 */
        char *separator = strchr(content, '=');
        if (separator == NULL) {
            fprintf(stderr, "config line %u has no '='\n", line_number);
            fclose(file);
            return -1;
        }

        /* 分割 key 和 value */
        *separator = '\0';
        char *key = trim(content);   //类似于上面key为port，value为8000
        char *value = trim(separator + 1);

        /* 解析配置项 */
        if (strcmp(key, "server_ip") == 0) {
            /* 服务器 IP 地址 */
            if (*value == '\0' || strlen(value) >= sizeof(next.server_ip)) {
                fprintf(stderr, "invalid server_ip at line %u\n", line_number);
                fclose(file);
                return -1;
            }
            snprintf(next.server_ip, sizeof(next.server_ip), "%s", value);
        } else if (strcmp(key, "port") == 0) {
            /* 端口号 */
            if (parse_integer(value, 1, 65535, &next.port) == -1) {
                fprintf(stderr, "invalid port at line %u\n", line_number);
                fclose(file);
                return -1;
            }
        } else if (strcmp(key, "interval_ms") == 0) {
            /* 采集间隔 */
            if (parse_integer(value, 10, 3600000, &next.interval_ms) == -1) {
                fprintf(stderr, "invalid interval_ms at line %u\n", line_number);
                fclose(file);
                return -1;
            }
        } else {
            /* 未知配置项 */
            fprintf(stderr, "unknown config key '%s' at line %u\n",
                    key, line_number);
        }
    }

    /* 检查文件读取错误 */
    if (ferror(file)) {
        perror("fgets config");
        fclose(file);
        return -1;
    }
    fclose(file);
    //这里先将新配置完整放在next里面，然后再将next赋值给config，这样可以避免在解析过程中修改原配置，保证原配置的完整性
    /* 应用新配置 */
    *config = next;
    printf("[config] server_ip=%s, port=%d, interval_ms=%d\n",
           config->server_ip, config->port, config->interval_ms);
    return 0;
}

/*
 * 分割文件路径为目录和文件名
 * path:          完整文件路径
 * directory:     输出目录路径缓冲区
 * directory_size: 目录缓冲区大小
 * filename:      输出文件名缓冲区
 * filename_size: 文件名缓冲区大小
 * 返回:          0=成功, -1=失败
 *
 * 示例:
 * - "/etc/app.conf" → directory="/etc", filename="app.conf"
 * - "app.conf" → directory=".", filename="app.conf"
 */
static int split_path(const char *path, char *directory, size_t directory_size,
                      char *filename, size_t filename_size)
{
    /* 查找最后一个 '/' */
    const char *slash = strrchr(path, '/');

    if (slash == NULL) {
        /* 没有 '/', 当前目录 */
        if (snprintf(directory, directory_size, ".") >= (int)directory_size ||
            snprintf(filename, filename_size, "%s", path) >= (int)filename_size) {
            return -1;
        }
        return 0;
    }

    /* 计算目录路径长度 path指向的是文件头 */
    size_t directory_length = slash == path ? 1U : (size_t)(slash - path);

    /* 检查缓冲区大小 */
    if (directory_length >= directory_size || strlen(slash + 1) >= filename_size) {
        return -1;
    }

    /* 复制目录路径 */
    memcpy(directory, path, directory_length);
    directory[directory_length] = '\0';

    /* 复制文件名 */
    snprintf(filename, filename_size, "%s", slash + 1);

    /* 检查文件名是否为空 */
    return filename[0] == '\0' ? -1 : 0;
}

/*
 * 解析事件计数参数
 * text: 要解析的字符串
 * 返回: 解析后的整数, 失败返回-1
 */
static int parse_event_count(const char *text)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 0 || value > 100000) {
        return -1;
    }
    return (int)value;
}

int main(int argc, char *argv[])
{
    /* 检查命令行参数 */
    if (argc < 2) {
        fprintf(stderr, "usage: %s <config_file> [reload_count, 0=forever]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    /* 解析 reload_limit 参数
     * 0: 永久监听
     * >0: 监听指定次数后退出
     */
    int reload_limit = argc >= 3 ? parse_event_count(argv[2]) : 0;
    if (reload_limit < 0) {
        fprintf(stderr, "invalid reload count\n");
        return EXIT_FAILURE;
    }

    /* 首次加载配置 */
    struct app_config config;
    if (load_config(argv[1], &config) == -1) {
        return EXIT_FAILURE;
    }

    /* 分割路径: 目录 + 文件名
     * inotify 监听目录, 然后过滤出目标文件的事件
     */
    char directory[PATH_MAX];
    char filename[NAME_MAX + 1];
    if (split_path(argv[1], directory, sizeof(directory),
                   filename, sizeof(filename)) == -1) {
        fprintf(stderr, "invalid or too long config path\n");
        return EXIT_FAILURE;
    }

    /* 创建 inotify 实例
     * IN_CLOEXEC: exec 时自动关闭
     */
    int inotify_fd = inotify_init1(IN_CLOEXEC);
    if (inotify_fd == -1) {
        perror("inotify_init1");
        return EXIT_FAILURE;
    }

    /* 添加目录监听
     * IN_CLOSE_WRITE: 文件关闭(写入后)
     * IN_MOVED_TO:    文件移动到目录
     * IN_CREATE:      文件创建
     *
     * 监听目录而不是单个文件, 因为:
     * 1. 编辑器可能先删除再创建(而不是直接修改)
     * 2. 原子写入可能用临时文件替换
     */
    int watch = inotify_add_watch(inotify_fd, directory,
                                  IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE);
    if (watch == -1) {
        perror("inotify_add_watch");
        close(inotify_fd);
        return EXIT_FAILURE;
    }

    printf("[watch] directory=%s, file=%s\n", directory, filename);
    int reloads = 0;

    /* inotify 事件缓冲区
     * 使用 union 确保对齐
     */
    union {
        char bytes[EVENT_BUFFER_SIZE];
        struct inotify_event alignment;
    } buffer;

    //reloads为已经重新加载的次数，reload_limit为限制的重新加载次数，0表示无限制
    /* 主循环: 等待文件变化事件 */
    while (reload_limit == 0 || reloads < reload_limit) {
        /* 读取 inotify 事件
         * 阻塞等待, 直到有事件发生
         * 一次读取可能包含多个事件
         */
        ssize_t length = read(inotify_fd, buffer.bytes, sizeof(buffer.bytes));
        if (length == -1) {
            if (errno == EINTR) continue;    /* 被信号打断, 继续等待 */
            perror("read inotify");
            close(inotify_fd);
            return EXIT_FAILURE;
        }

        /* 遍历所有事件
         * inotify_event 结构体后跟着文件名
         * 文件名长度存储在 event->len 中
         */
        for (char *cursor = buffer.bytes;
             cursor < buffer.bytes + length;) {
            struct inotify_event *event = (struct inotify_event *)cursor;

            /* 检查是否是我们关心的文件
             * event->len > 0: 有文件名
             * strcmp: 文件名匹配
             * mask: 事件类型匹配
             */
            if (event->len > 0 && strcmp(event->name, filename) == 0 &&
                (event->mask & (IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE))) {
                printf("[watch] file changed, mask=0x%x\n", event->mask);

                /* 重新加载配置 */
                if (load_config(argv[1], &config) == 0) {
                    reloads++;
                }
            }

            /* 移动到下一个事件
             * 事件大小 = 结构体大小 + 文件名长度
             */
            cursor += sizeof(struct inotify_event) + event->len;
        }
    }

    /* 清理资源 */
    inotify_rm_watch(inotify_fd, watch);
    close(inotify_fd);
    printf("[watch] completed %d reload(s)\n", reloads);
    return EXIT_SUCCESS;
}
