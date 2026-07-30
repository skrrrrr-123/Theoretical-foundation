/*
 * udp_heartbeat.c - UDP 心跳服务端和客户端
 *
 * 学习要点:
 * 1. socket       创建 UDP 套接字 (SOCK_DGRAM)
 * 2. bind         绑定 IP 和端口
 * 3. sendto       发送数据到指定地址
 * 4. recvfrom     接收数据并获取发送者地址
 * 5. 心跳机制     周期性发送探测包, 检测对端是否在线
 * 6. 超时重试     UDP 不可靠, 需要自己实现超时和重试
 *
 * UDP vs TCP:
 *   TCP: 面向连接, 可靠传输, 有序, 有流量控制
 *   UDP: 无连接, 不可靠, 无序, 无流量控制, 但速度快
 *
 * 典型应用:
 * - 设备发现: 局域网广播探测在线设备
 * - 状态上报: 周期性上报设备状态
 * - 心跳检测: 检测设备/服务是否在线
 * - 实时通信: 视频、语音、游戏(允许少量丢包)
 *
 * 心跳机制原理:
 *   客户端周期性发送心跳包 → 服务端收到后回复 ACK
 *   如果超时未收到 ACK → 认为服务端离线或网络异常
 *   服务端如果长时间未收到心跳 → 认为客户端离线
 */

#define _POSIX_C_SOURCE 200809L    /* 启用 POSIX 标准函数, 如 nanosleep */

#include <arpa/inet.h>       /* inet_pton, inet_ntop, htonl, htons */
#include <errno.h>           /* errno, EINTR, EAGAIN */
#include <netinet/in.h>      /* struct sockaddr_in, INADDR_ANY */
#include <stdio.h>           /* printf, fprintf, snprintf */
#include <stdlib.h>          /* strtol, EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>          /* strcmp, strlen */
#include <sys/socket.h>      /* socket, sendto, recvfrom, setsockopt */
#include <sys/time.h>        /* struct timeval */
#include <time.h>            /* nanosleep, struct timespec */
#include <unistd.h>          /* close */

#define DEFAULT_PORT 19999    /* 默认监听端口号 */
#define DEFAULT_COUNT 3       /* 默认心跳次数 */
#define MAX_RETRIES 3         /* 每次心跳最大重试次数 */
#define BUFFER_SIZE 256       /* 收发缓冲区大小 */

/*
 * 解析数字字符串
 * text:   要解析的字符串
 * minimum: 最小值
 * maximum: 最大值
 * 返回:   解析后的整数, 失败返回-1
 *
 * 用途: 解析命令行参数中的端口号、心跳次数等
 */
static int parse_number(const char *text, int minimum, int maximum)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);    /* 字符串转长整数, 10进制 */

    /* 检查:
     * end == text: 没有解析出任何数字
     * *end != '\0': 字符串后面有多余字符(如 "12abc")
     * value < minimum: 小于最小值
     * value > maximum: 大于最大值
     */
    if (end == text || *end != '\0' || value < minimum || value > maximum) {
        return -1;
    }
    return (int)value;   // 返回解析后的整数，10进制的
}

/*
 * 毫秒级睡眠函数
 * milliseconds: 要睡眠的毫秒数
 *
 * nanosleep() 比 usleep() 更精确, 且是 POSIX 标准
 * 如果被信号中断(errno==EINTR), 会继续睡完剩余时间
 */
static void sleep_ms(long milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,                    /* 秒部分 */
        .tv_nsec = (milliseconds % 1000) * 1000000L,      /* 纳秒部分 */
    };

    /* nanosleep 被信号中断时, delay 会更新为剩余时间, 继续睡 */
    while (nanosleep(&delay, &delay) == -1 && errno == EINTR) {
        /* 被信号打断时, 继续睡完剩余时间 */
    }
}

/*
 * UDP 服务端主函数
 * port:          监听的端口号
 * expected_count: 期望接收的心跳次数
 *
 * 流程:
 *   1. socket    创建 UDP 套接字 (SOCK_DGRAM)
 *   2. bind      绑定 IP 和端口
 *   3. recvfrom  接收心跳包(阻塞等待)
 *   4. sendto    回复 ACK
 *   5. close     关闭 socket
 *
 * UDP 服务端不需要 listen() 和 accept():
 *   TCP: socket → bind → listen → accept → recv/send
 *   UDP: socket → bind → recvfrom/sendto
 */
static int server_main(int port, int expected_count)
{
    /* 创建 UDP 套接字
     * AF_INET: IPv4
     * SOCK_DGRAM: UDP 数据报(无连接)
     * SOCK_CLOEXEC: exec 时自动关闭
     * 0: 自动选择协议(UDP)
     * 都是通过socket创建，创建tcp或者udp连接
     */
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* 绑定地址结构体
     * sin_family:      IPv4
     * sin_port:        端口号(网络字节序, 大端)
     * sin_addr.s_addr: IP 地址(INADDR_ANY=监听所有网卡)
     *
     * htons: host to network short, 16位整数转网络字节序
     * htonl: host to network long,  32位整数转网络字节序
     * 网络字节序是大端, x86 是小端, 必须转换
     */
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons((uint16_t)port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    /* bind: 把 socket 绑定到指定的 IP 和端口
     * 服务端必须 bind, 否则客户端不知道往哪里发/连
     * UDP 和 TCP 都需要 bind, 但 UDP 不需要 listen() 和 accept()
     */
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        close(fd);
        return EXIT_FAILURE;
    }

    printf("[server] waiting for %d heartbeat(s) on UDP %d\n",
           expected_count, port);

    /* 循环接收心跳包 */
    for (int i = 0; i < expected_count; i++) {
        char buffer[BUFFER_SIZE];
        struct sockaddr_in peer;           /* 存储发送者的地址信息 */
        socklen_t peer_length = sizeof(peer);
        ssize_t received;

        /* recvfrom: 接收 UDP 数据报
         * 阻塞等待, 直到有数据到达
         * peer: 输出参数, 存储发送者的 IP 和端口
         *
         * 循环处理 EINTR(被信号打断)
         */
        do {
            received = recvfrom(fd, buffer, sizeof(buffer) - 1, 0,
                                (struct sockaddr *)&peer, &peer_length);
        } while (received == -1 && errno == EINTR);

        if (received == -1) {
            perror("recvfrom");
            close(fd);
            return EXIT_FAILURE;
        }

        /* 添加字符串结尾符, 确保可以当字符串使用 */
        buffer[received] = '\0';

        /* 打印发送者信息
         * inet_ntop: 网络字节序 IP 转字符串
         * ntohs: 网络字节序端口转主机字节序
         */
        char peer_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &peer.sin_addr, peer_ip, sizeof(peer_ip));
        printf("[server] %s:%u -> %s\n",
               peer_ip, ntohs(peer.sin_port), buffer);

        /* 构造 ACK 响应: "ACK " + 原始消息 */
        char response[BUFFER_SIZE];
        int response_length = snprintf(response, sizeof(response),
                                       "ACK %s", buffer);
        if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
            fprintf(stderr, "response too long\n");
            close(fd);
            return EXIT_FAILURE;
        }

        /* sendto: 发送 UDP 数据报到指定地址
         * peer: 目标地址(发送者的地址, 用于回复)
         * peer_length: 地址结构体长度
         *
         * UDP 是无连接的, 每次发送都要指定目标地址
         */
        if (sendto(fd, response, (size_t)response_length, 0,
                   (struct sockaddr *)&peer, peer_length) == -1) {
            perror("sendto");
            close(fd);
            return EXIT_FAILURE;
        }
    }

    close(fd);
    return EXIT_SUCCESS;
}

/*
 * UDP 客户端主函数
 * server_ip: 服务端 IP 地址, 如 "127.0.0.1"
 * port:      服务端端口号
 * count:     要发送的心跳次数
 *
 * 流程:
 *   1. socket      创建 UDP 套接字
 *   2. setsockopt  设置接收超时
 *   3. sendto      发送心跳包
 *   4. recvfrom    等待 ACK(超时重试)
 *   5. close       关闭 socket
 *
 * UDP 客户端不需要 connect():
 *   TCP: socket → connect → send/recv
 *   UDP: socket → sendto/recvfrom
 */
static int client_main(const char *server_ip, int port, int count)
{
    /* 创建 UDP 套接字 */
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* 设置接收超时时间: 1秒
     * 如果 1 秒内没有收到 ACK, recvfrom 返回 -1, errno = EAGAIN
     *
     * UDP 没有连接, 如果服务端不回复, 客户端会一直阻塞
     * 所以必须设置超时时间
     */
    struct timeval timeout = { .tv_sec = 1, .tv_usec = 0 };
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) == -1) {
        perror("setsockopt SO_RCVTIMEO");
        close(fd);
        return EXIT_FAILURE;
    }

    /* 构造服务端地址
     * sin_family: IPv4
     * sin_port:   端口号(网络字节序)
     */
    struct sockaddr_in server = {
        .sin_family = AF_INET,
        .sin_port = htons((uint16_t)port),
    };

    /* inet_pton: 字符串 IP 转网络字节序
     * "127.0.0.1" → 0x7F000001
     */
    if (inet_pton(AF_INET, server_ip, &server.sin_addr) != 1) {
        fprintf(stderr, "invalid IPv4 address: %s\n", server_ip);
        close(fd);
        return EXIT_FAILURE;
    }

    /* 循环发送心跳包 */
    for (int sequence = 1; sequence <= count; sequence++) {
        /* 构造心跳消息: "heartbeat sequence=N" */
        char message[64];
        int length = snprintf(message, sizeof(message),
                              "heartbeat sequence=%d", sequence);
        int acknowledged = 0;    /* 是否收到 ACK */

        /* 重试机制: 最多重试 MAX_RETRIES 次
         * UDP 不可靠, 可能丢包, 所以需要重试
         */
        for (int retry = 1; retry <= MAX_RETRIES && !acknowledged; retry++) {
            /* sendto: 发送心跳包到服务端
             * UDP 无连接, 每次都要指定目标地址
             */
            if (sendto(fd, message, (size_t)length, 0,
                       (struct sockaddr *)&server, sizeof(server)) == -1) {
                perror("sendto");
                close(fd);
                return EXIT_FAILURE;
            }
            printf("[client] sent sequence=%d, attempt=%d\n", sequence, retry);

            /* recvfrom: 等待 ACK 响应
             * NULL: 不关心发送者地址(只接收来自服务端的回复)
             *
             * 超时处理:
             *   received >= 0: 收到数据
             *   errno == EAGAIN: 超时, 需要重试
             *   errno == EINTR: 被信号打断, 继续等待
             */
            char response[BUFFER_SIZE];
            ssize_t received = recvfrom(fd, response, sizeof(response) - 1,
                                        0, NULL, NULL);
            if (received >= 0) {
                /* 收到 ACK */
                response[received] = '\0';
                printf("[client] received: %s\n", response);
                acknowledged = 1;
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                /* 超时: 服务端没有回复, 需要重试 */
                fprintf(stderr, "[client] timeout, retrying\n");
            } else if (errno != EINTR) {
                /* 其他错误(排除 EINTR) */
                perror("recvfrom");
                close(fd);
                return EXIT_FAILURE;
            }
        }

        /* 所有重试都失败, 服务端可能离线 */
        if (!acknowledged) {
            fprintf(stderr, "[client] sequence=%d failed after retries\n", sequence);
            close(fd);
            return EXIT_FAILURE;
        }

        /* 等待 200ms 再发送下一次心跳
         * 避免频繁发送, 减少网络负载
         */
        sleep_ms(200);
    }

    close(fd);
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    /* server 子命令: 启动服务端
     * 用法: ./udp_heartbeat server [port] [count]
     */
    if (argc >= 2 && strcmp(argv[1], "server") == 0) {
        int port = argc >= 3 ? parse_number(argv[2], 1, 65535) : DEFAULT_PORT;
        int count = argc >= 4 ? parse_number(argv[3], 1, 100000) : DEFAULT_COUNT;
        if (port < 0 || count < 0) {
            fprintf(stderr, "invalid server arguments\n");
            return EXIT_FAILURE;
        }
        return server_main(port, count);
    }

    /* client 子命令: 启动客户端
     * 用法: ./udp_heartbeat client <server_ipv4> [port] [count]
     */
    if (argc >= 3 && strcmp(argv[1], "client") == 0) {
        int port = argc >= 4 ? parse_number(argv[3], 1, 65535) : DEFAULT_PORT;
        int count = argc >= 5 ? parse_number(argv[4], 1, 100000) : DEFAULT_COUNT;
        if (port < 0 || count < 0) {
            fprintf(stderr, "invalid client arguments\n");
            return EXIT_FAILURE;
        }
        return client_main(argv[2], port, count);
    }

    /* 帮助信息 */
    fprintf(stderr,
            "usage:\n"
            "  %s server [port] [count]\n"
            "  %s client <server_ipv4> [port] [count]\n",
            argv[0], argv[0]);
    return EXIT_FAILURE;
}
