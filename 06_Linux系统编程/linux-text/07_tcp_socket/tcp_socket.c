/*
 * tcp_socket.c - 单连接 TCP 服务端和客户端
 *
 * 学习要点:
 * 1. socket       创建套接字
 * 2. bind         绑定 IP 和端口
 * 3. listen       开始监听
 * 4. accept       接受客户端连接
 * 5. connect      客户端连接服务端
 * 6. send/recv    收发数据
 * 7. shutdown     半关闭连接
 *
 * 典型应用: 板端接收上位机命令、上传结构化结果、远程维护。
 * 示例中的服务端处理一次连接后退出，方便观察完整生命周期。
 *
 * TCP 通信流程:
 *   服务端: socket → bind → listen → accept → recv/send → close
 *   客户端: socket → connect → send/recv → close
 */

#define _GNU_SOURCE      /* 启用 GNU 扩展函数 */

#include <arpa/inet.h>       /* inet_pton, inet_ntop, htonl, htons */
#include <errno.h>           /* errno, EINTR */
#include <netinet/in.h>      /* struct sockaddr_in, INADDR_ANY */
#include <stdint.h>          /* uint16_t */
#include <stdio.h>           /* printf, fprintf, snprintf */
#include <stdlib.h>          /* strtol, EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>          /* strcmp, strlen, strerror */
#include <sys/socket.h>      /* socket, bind, listen, accept, connect, send, recv */
#include <sys/time.h>        /* struct timeval */
#include <unistd.h>          /* close, shutdown */

#define DEFAULT_PORT 18888    /* 默认端口号 */
#define BUFFER_SIZE 1024      /* 收发缓冲区大小 */

/*
 * 解析端口号字符串
 * text: 端口字符串, 如 "8080"
 * 返回: 端口号(1~65535), 失败返回-1
 */
static int parse_port(const char *text)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);    //将接收到的text字符串转换为long类型的整数，基数为10

    if (end == text || *end != '\0' || value < 1 || value > 65535) {
        return -1;
    }
    return (int)value;  //将long类型的整数转换为int类型并返回
}

/*
 * 设置 socket 接收超时时间
 * fd:      socket 文件描述符
 * seconds: 超时秒数
 *
 * setsockopt: 设置 socket 选项
 *   SOL_SOCKET:  socket 层的选项
 *   SO_RCVTIMEO: 接收超时时间
 *
 * 设置后, recv 超过指定时间没有数据就返回 -1, errno = EAGAIN
 */
static int set_socket_timeout(int fd, int seconds)
{
    struct timeval timeout = { .tv_sec = seconds, .tv_usec = 0 };  //设置超时时间
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) == -1) {
        perror("setsockopt SO_RCVTIMEO");
        return -1;
    }
    return 0;
}  

/*
 * 发送全部数据(循环发送, 确保全部发完)
 * fd:     socket 文件描述符
 * data:   要发送的数据指针
 * length: 数据长度
 * 返回:   0=成功, -1=失败
 *
 * send() 不一定一次发完全部数据(可能被信号中断等)
 * 所以需要循环发送, 直到全部发完
 *
 * MSG_NOSIGNAL: 对端关闭时不要发 SIGPIPE 信号, 避免程序崩溃
 */·
static int send_all(int fd, const void *data, size_t length)
{
    const unsigned char *cursor = data;

    while (length > 0) {
        ssize_t sent = send(fd, cursor, length, MSG_NOSIGNAL);  //返回的是实际发送的字节数
        if (sent > 0) {
            cursor += sent;          /* 指针前进到未发送的位置 */
            length -= (size_t)sent;  /* 减去已发送的字节 */
            continue;
        }
        if (sent == -1 && errno == EINTR) {
            continue;    /* 被信号打断, 重试 */
        }
        perror("send");
        return -1;
    }
    return 0;
}

/*
 * 接收数据直到对端关闭连接(EOF)
 * fd:       socket 文件描述符
 * buffer:   接收缓冲区
 * capacity: 缓冲区大小
 * 返回:     接收到的字节数, -1=失败
 *
 * recv() 返回值:
 *   > 0: 接收到的数据字节数
 *   = 0: 对端关闭连接(EOF)
 *   - 1: 错误
 */
static ssize_t receive_until_eof(int fd, char *buffer, size_t capacity)
{
    size_t used = 0;

    /* 留 1 字节给 '\0', 确保可以当字符串使用 */
    while (used + 1 < capacity) {
        ssize_t received = recv(fd, buffer + used, capacity - used - 1, 0); //这里buffer+used是接收数据的起始位置，capacity-used-1是剩余空间大小
        if (received > 0) {
            used += (size_t)received;    /* 累加已接收字节 */
            continue;
        }
        if (received == 0) {
            break;    /* 对端关闭连接, 正常退出 */
        }
        if (errno == EINTR) {
            continue;    /* 被信号打断, 重试 */
        }
        perror("recv");
        return -1;
    }

    buffer[used] = '\0';    /* 加字符串结尾符 */
    return (ssize_t)used;
}

/*
 * TCP 服务端主函数
 * port: 监听的端口号
 *
 * 流程:
 *   1. socket    创建套接字
 *   2. setsockopt 设置端口复用
 *   3. bind      绑定 IP 和端口
 *   4. listen    开始监听
 *   5. accept    接受客户端连接
 *   6. recv      接收数据
 *   7. send      发送响应
 *   8. close     关闭连接
 */
static int server_main(int port)
{
    int result = EXIT_FAILURE;
    int server_fd = -1;
    int client_fd = -1;
    int reuse = 1;
    char buffer[BUFFER_SIZE];

    /* 创建 TCP 套接字
     * AF_INET: IPv4
     * SOCK_STREAM: TCP(面向连接的可靠传输)
     * SOCK_CLOEXEC: exec 时自动关闭
     * 0: 自动选择协议(TCP)
     */
    server_fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);   //"创建一个 IPv4 TCP socket，子进程 exec 时自动关闭，协议让内核自动选。"创建的空的连接对象
    if (server_fd == -1) {
        perror("socket");
        goto cleanup;
    }

    /* SO_REUSEADDR: 允许端口复用
     * 解决 "Address already in use" 问题
     * 服务端重启时, 之前的端口可能还在 TIME_WAIT 状态
     * 设置这个选项可以立即重新绑定
     */
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse, sizeof(reuse)) == -1) {
        perror("setsockopt SO_REUSEADDR");
        goto cleanup;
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
        .sin_family = AF_INET,                 //IPv4
        .sin_port = htons((uint16_t)port),     //端口号转网络字节序
        .sin_addr.s_addr = htonl(INADDR_ANY),  //监听所有网卡，所有的ip
    };

    /* bind: 把 socket 绑定到指定的 IP 和端口 */
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        goto cleanup;
    }

    /* listen: 开始监听, 等待客户端连接
     * 4: 连接队列最大长度(等待 accept 的连接数)
     */
    if (listen(server_fd, 4) == -1) {
        perror("listen");
        goto cleanup;
    }

    printf("[server] listening on 0.0.0.0:%d\n", port);

    /* accept4: 接受一个客户端连接
     * 阻塞等待, 直到有客户端连接进来
     * 返回新的 fd, 专门用于和这个客户端通信
     * server_fd 继续监听新的连接
     *
     * peer: 存储客户端的 IP 和端口信息
     */
    //将监听到的客户端信息放入peer里面对吧，然后返回客户端文件描述符
    struct sockaddr_in peer;
    socklen_t peer_length = sizeof(peer);
    client_fd = accept4(server_fd, (struct sockaddr *)&peer,
                        &peer_length, SOCK_CLOEXEC);
    if (client_fd == -1) {
        perror("accept4");
        goto cleanup;
    }

    /* 设置客户端连接的接收超时 */
    set_socket_timeout(client_fd, 5);

    /* 打印客户端信息
     * inet_ntop: 网络字节序 IP 转字符串
     * ntohs: 网络字节序端口转主机字节序
     */
    char peer_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &peer.sin_addr, peer_ip, sizeof(peer_ip));
    printf("[server] client=%s:%u\n", peer_ip, ntohs(peer.sin_port));

    /* 接收客户端发来的数据(直到客户端关闭写方向) */
    ssize_t received = receive_until_eof(client_fd, buffer, sizeof(buffer));
    if (received < 0) {
        goto cleanup;
    }
    printf("[server] received %zd bytes: %s\n", received, buffer);

    /* 构造响应: "ACK: " + 客户端发来的消息
     * %.900s: 限制消息长度, 防止缓冲区溢出
     */
    char response[BUFFER_SIZE];
    int response_length = snprintf(response, sizeof(response),
                                   "ACK: %.900s", buffer);
    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
        fprintf(stderr, "response is too long\n");
        goto cleanup;
    }

    /* 发送响应给客户端 */
    if (send_all(client_fd, response, (size_t)response_length) == -1) {
        goto cleanup;
    }

    result = EXIT_SUCCESS;

cleanup:
    if (client_fd >= 0) close(client_fd);
    if (server_fd >= 0) close(server_fd);
    return result;
}

/*
 * TCP 客户端主函数
 * server_ip: 服务端 IP 地址, 如 "127.0.0.1"
 * port:      服务端端口号
 * message:   要发送的消息
 *
 * 流程:
 *   1. socket    创建套接字
 *   2. connect   连接服务端
 *   3. send      发送数据
 *   4. shutdown  关闭写方向(告诉服务端数据发完了)
 *   5. recv      接收响应
 *   6. close     关闭连接
 */
static int client_main(const char *server_ip, int port, const char *message)
{
    int result = EXIT_FAILURE;

    /* 创建 TCP 套接字 */
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* 设置接收超时 */
    set_socket_timeout(fd, 5);

    /* 构造服务端地址 */
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons((uint16_t)port),
    };

    /* inet_pton: 字符串 IP 转网络字节序
     * "127.0.0.1" → 0x7F000001
     */
    if (inet_pton(AF_INET, server_ip, &address.sin_addr) != 1) {
        fprintf(stderr, "invalid IPv4 address: %s\n", server_ip);
        goto cleanup;
    }

    /* connect: 连接服务端
     * 三次握手完成后返回 0
     */
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("connect");
        goto cleanup;
    }

    /* 发送数据给服务端 */
    if (send_all(fd, message, strlen(message)) == -1) {
        goto cleanup;
    }

    /* shutdown(fd, SHUT_WR): 半关闭连接
     * 关闭写方向(告诉服务端: 我的数据发完了)
     * 但读方向仍然打开, 还能接收服务端的响应
     *
     * 不 shutdown 的话, 服务端不知道客户端数据发完了
     * 会一直 recv 等待, 直到超时
     */
    if (shutdown(fd, SHUT_WR) == -1) {
        perror("shutdown");
        goto cleanup;
    }

    /* 接收服务端的响应 */
    char response[BUFFER_SIZE];
    ssize_t received = receive_until_eof(fd, response, sizeof(response));
    if (received < 0) {
        goto cleanup;
    }
    printf("[client] response %zd bytes: %s\n", received, response);

    result = EXIT_SUCCESS;

cleanup:
    close(fd);
    return result;
}

int main(int argc, char *argv[])
{
    /* server 子命令: 启动服务端 */
    if (argc >= 2 && strcmp(argv[1], "server") == 0) {
        int port = argc >= 3 ? parse_port(argv[2]) : DEFAULT_PORT;
        if (port < 0) {
            fprintf(stderr, "invalid port\n");
            return EXIT_FAILURE;
        }
        return server_main(port);
    }

    /* client 子命令: 启动客户端 */
    if (argc >= 3 && strcmp(argv[1], "client") == 0) {
        int port = argc >= 4 ? parse_port(argv[3]) : DEFAULT_PORT;
        const char *message = argc >= 5 ? argv[4] : "hello from embedded client";
        if (port < 0) {
            fprintf(stderr, "invalid port\n");
            return EXIT_FAILURE;
        }
        return client_main(argv[2], port, message);
    }

    fprintf(stderr,
            "usage:\n"
            "  %s server [port]\n"
            "  %s client <server_ipv4> [port] [message]\n",
            argv[0], argv[0]);
    return EXIT_FAILURE;
}
