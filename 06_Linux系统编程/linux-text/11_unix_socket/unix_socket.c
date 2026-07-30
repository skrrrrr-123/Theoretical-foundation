/*
 * unix_socket.c - Unix Domain Socket 本机进程间通信
 *
 * 学习要点:
 * 1. socket         创建 Unix 域套接字 (AF_UNIX)
 * 2. bind           绑定到文件路径
 * 3. listen         开始监听
 * 4. accept         接受客户端连接
 * 5. connect        客户端连接服务端
 * 6. send/recv      收发数据
 * 7. unlink         删除 socket 文件
 *
 * Unix Domain Socket vs TCP Socket:
 *   TCP:  通过 IP + 端口通信, 经过网络协议栈, 可跨机器
 *   Unix: 通过文件路径通信, 不经过网络协议栈, 仅限本机
 *
 * 优势:
 * - 不经过网卡和 IP 协议栈, 性能更高
 * - 不占用端口号, 避免端口冲突
 * - 使用文件权限控制访问, 更安全
 * - 适合同一设备内的进程间通信
 *
 * 典型应用:
 * - 业务进程访问板端后台服务
 * - 控制守护进程(如 systemd)
 * - 数据库客户端连接(如 MySQL 的 /var/run/mysqld/mysqld.sock)
 * - Docker daemon 通信
 *
 * 通信流程:
 *   服务端: socket → bind → listen → accept → recv/send → close → unlink
 *   客户端: socket → connect → send/recv → close
 */

#define _GNU_SOURCE      /* 启用 GNU 扩展函数 */

#include <errno.h>       /* errno, EINTR, ENOENT */
#include <stddef.h>      /* offsetof */
#include <stdio.h>       /* printf, fprintf, perror */
#include <stdlib.h>      /* EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>      /* strcmp, strlen, memset, memcpy */
#include <sys/socket.h>  /* socket, bind, listen, accept, connect, send, recv */
#include <sys/stat.h>    /* chmod */
#include <sys/un.h>      /* struct sockaddr_un */
#include <unistd.h>      /* close, unlink */

#define DEFAULT_SOCKET_PATH "/tmp/linux_text_demo.sock"    /* 默认 socket 文件路径 */
#define BUFFER_SIZE 512    /* 收发缓冲区大小 */

/* Unix 域套接字地址结构体
 * struct sockaddr_un {
 *     sa_family_t sun_family;    // AF_UNIX
 *     char sun_path[108];        // socket 文件路径
 * };
 *
 * 注意: sun_path 不是字符串, 不以 '\0' 结尾
 * 所以需要手动计算长度
 */

/*
 * 将文件路径转换为内核能识别的地址格式
 * 填充 Unix 域套接字地址结构体
 * address:      输出参数, 存储地址信息
 * path:         socket 文件路径
 * length:       输出参数, 存储地址结构体实际长度
 * 返回:         0=成功, -1=失败
 */

static int fill_address(struct sockaddr_un *address, const char *path,
                        socklen_t *length)
{
    size_t path_length = strlen(path);

    /* 检查路径长度
     * 不能超过 sun_path 的大小(108 字节)
     */
    if (path_length == 0 || path_length >= sizeof(address->sun_path)) {
        fprintf(stderr, "socket path is empty or too long\n");
        return -1;
    }

    /* 清零并填充地址结构体 */
    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;    /* Unix 域套接字 */
    memcpy(address->sun_path, path, path_length + 1);

    /* 计算地址结构体实际长度
     * offsetof(struct sockaddr_un, sun_path): 结构体头部大小
     * + path_length: 路径长度
     * + 1: 结尾符 '\0'
     */
    *length = (socklen_t)(offsetof(struct sockaddr_un, sun_path) +
                          path_length + 1);
    return 0;
}

/*
 * 发送全部数据(循环发送, 确保全部发完)
 * fd:      socket 文件描述符
 * message: 要发送的字符串
 * 返回:    0=成功, -1=失败
 *
 * send() 不一定一次发完全部数据(可能被信号中断等)
 * 所以需要循环发送, 直到全部发完
 *
 * MSG_NOSIGNAL: 对端关闭时不要发 SIGPIPE 信号, 避免程序崩溃
 */
static int send_all(int fd, const char *message)
{
    size_t remaining = strlen(message);    /* 剩余待发送字节数 */
    const char *cursor = message;          /* 发送指针 */

    while (remaining > 0) {
        /* send: 发送数据
         * MSG_NOSIGNAL: 避免 SIGPIPE 信号
         * 返回: 实际发送的字节数, -1=错误
         */
        ssize_t sent = send(fd, cursor, remaining, MSG_NOSIGNAL);
        if (sent > 0) {
            /* 成功发送部分数据, 移动指针 */
            cursor += sent;
            remaining -= (size_t)sent;
        } else if (sent == -1 && errno == EINTR) {
            /* 被信号打断, 重试 */
            continue;
        } else {
            /* 其他错误 */
            perror("send");
            return -1;
        }
    }
    return 0;
}

/*
 * Unix Domain Socket 服务端主函数
 * path: socket 文件路径
 *
 * 流程:
 *   1. socket    创建 Unix 域套接字 (AF_UNIX)
 *   2. unlink    删除可能残留的 socket 文件
 *   3. bind      绑定到文件路径
 *   4. chmod     设置文件权限
 *   5. listen    开始监听
 *   6. accept    接受客户端连接
 *   7. recv      接收请求
 *   8. send      发送响应
 *   9. close     关闭连接
 *  10. unlink    删除 socket 文件
 */
static int server_main(const char *path)
{
    int result = EXIT_FAILURE;
    int server_fd = -1;
    int client_fd = -1;
    struct sockaddr_un address;
    socklen_t address_length;

    /* 填充地址结构体 */
    if (fill_address(&address, path, &address_length) == -1) {
        return EXIT_FAILURE;
    }

    /* 创建 Unix 域套接字
     * AF_UNIX: Unix 域协议族
     * SOCK_STREAM: 流式套接字(类似 TCP, 有序、可靠)
     * SOCK_CLOEXEC: exec 时自动关闭
     */
    server_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (server_fd == -1) {
        perror("socket");
        goto cleanup;
    }

    /* 删除上一次异常退出可能留下的 socket 文件
     * 如果文件不存在(ENOENT), 忽略错误
     */
    if (unlink(path) == -1 && errno != ENOENT) {
        perror("unlink stale socket");
        goto cleanup;
    }

    /* bind: 把 socket 绑定到文件路径
     * 与 TCP 不同, Unix 域套接字绑定到文件路径而不是 IP:端口
     * 会创建一个 socket 文件(如 /tmp/demo.sock)
     */
    if (bind(server_fd, (struct sockaddr *)&address, address_length) == -1) {
        perror("bind");
        goto cleanup;
    }

    /* chmod: 设置 socket 文件权限
     * 0660: 所有者和组可读写, 其他用户无权限
     * 控制哪些进程可以连接这个 socket
     */
    if (chmod(path, 0660) == -1) {
        perror("chmod socket");
        goto cleanup;
    }

    /* listen: 开始监听, 等待客户端连接
     * 4: 连接队列最大长度(等待 accept 的连接数)
     */
    if (listen(server_fd, 4) == -1) {
        perror("listen");
        goto cleanup;
    }

    printf("[server] listening on %s\n", path);
    fflush(stdout);

    /* accept4: 接受一个客户端连接
     * NULL: 不关心客户端地址(本地通信, 无需获取)
     * SOCK_CLOEXEC: exec 时自动关闭
     */
    client_fd = accept4(server_fd, NULL, NULL, SOCK_CLOEXEC);
    if (client_fd == -1) {
        perror("accept4");
        goto cleanup;
    }

    /* 接收客户端请求 */
    char request[BUFFER_SIZE];
    ssize_t received = recv(client_fd, request, sizeof(request) - 1, 0);
    if (received == -1) {
        perror("recv");
        goto cleanup;
    }
    request[received] = '\0';
    printf("[server] request: %s\n", request);

    /* 构造响应: "status=ok; request=xxx" */
    char response[BUFFER_SIZE];
    int response_length = snprintf(response, sizeof(response),
                                   "status=ok; request=%.400s", request);
    if (response_length < 0 || (size_t)response_length >= sizeof(response) ||
        send_all(client_fd, response) == -1) {
        goto cleanup;
    }

    result = EXIT_SUCCESS;

cleanup:
    /* 关闭文件描述符 */
    if (client_fd >= 0) close(client_fd);
    if (server_fd >= 0) close(server_fd);

    /* 删除 socket 文件
     * socket 文件是持久化的, 即使进程退出也存在
     * 必须手动删除, 否则下次启动会绑定失败
     */
    if (unlink(path) == -1 && errno != ENOENT) {
        perror("unlink socket");
        result = EXIT_FAILURE;
    }
    return result;
}

/*
 * Unix Domain Socket 客户端主函数
 * path:    socket 文件路径
 * message: 要发送的消息
 *
 * 流程:
 *   1. socket    创建 Unix 域套接字
 *   2. connect   连接服务端(指定 socket 文件路径)
 *   3. send      发送请求
 *   4. recv      接收响应
 *   5. close     关闭连接
 */
static int client_main(const char *path, const char *message)
{
    struct sockaddr_un address;
    socklen_t address_length;

    /* 填充地址结构体 */
    if (fill_address(&address, path, &address_length) == -1) {
        return EXIT_FAILURE;
    }

    /* 创建 Unix 域套接字 */
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* connect: 连接服务端
     * 与 TCP 类似, 但指定的是 socket 文件路径而不是 IP:端口
     * 内核会找到绑定该路径的服务端 socket
     */
    if (connect(fd, (struct sockaddr *)&address, address_length) == -1) {
        perror("connect");
        close(fd);
        return EXIT_FAILURE;
    }

    /* 发送请求 */
    if (send_all(fd, message) == -1) {
        close(fd);
        return EXIT_FAILURE;
    }

    /* 接收响应 */
    char response[BUFFER_SIZE];
    ssize_t received = recv(fd, response, sizeof(response) - 1, 0);
    if (received == -1) {
        perror("recv");
        close(fd);
        return EXIT_FAILURE;
    }
    response[received] = '\0';
    printf("[client] response: %s\n", response);

    close(fd);
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    /* server 子命令: 启动服务端 */
    if (argc >= 2 && strcmp(argv[1], "server") == 0) {
        const char *path = argc >= 3 ? argv[2] : DEFAULT_SOCKET_PATH;
        return server_main(path);
    }

    /* client 子命令: 启动客户端 */
    if (argc >= 2 && strcmp(argv[1], "client") == 0) {
        const char *path = argc >= 3 ? argv[2] : DEFAULT_SOCKET_PATH;
        const char *message = argc >= 4 ? argv[3] : "get status";
        return client_main(path, message);
    }

    /* 帮助信息 */
    fprintf(stderr,
            "usage:\n"
            "  %s server [socket_path]\n"
            "  %s client [socket_path] [message]\n",
            argv[0], argv[0]);
    return EXIT_FAILURE;
}
