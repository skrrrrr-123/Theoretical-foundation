/*
 * serial_port.c - termios 串口配置和带超时收发
 *
 * 学习要点:
 * 1. open         打开串口设备文件
 * 2. termios      串口配置(波特率、数据位、停止位、校验位)
 * 3. tcgetattr    获取当前串口配置
 * 4. tcsetattr    设置串口配置
 * 5. cfsetispeed  设置输入波特率
 * 6. cfsetospeed  设置输出波特率
 * 7. cfmakeraw    设置为原始模式(无处理)
 * 8. poll         I/O 多路复用, 实现超时机制
 *
 * 串口通信基础:
 *   串口(UART)是嵌入式系统中最常用的通信接口
 *   一根线发送(TX), 一根线接收(RX), 共地(GND)
 *   波特率: 每秒传输的比特数(如 9600, 115200)
 *   数据格式: 起始位 + 数据位(5-8) + 校验位(0/1) + 停止位(1/2)
 *
 * 典型应用:
 * - UART 传感器: 温湿度、加速度、GPS
 * - GNSS 模块: NMEA 协议
 * - 4G 模组: AT 指令
 * - RS-485/Modbus RTU: 工业设备通信
 *
 * 串口通信流程:
 *   1. open()      打开串口设备(如 /dev/ttyS1)
 *   2. tcgetattr() 获取当前配置
 *   3. cfmakeraw() 设置为原始模式
 *   4. cfsetispeed/cfsetospeed 设置波特率
 *   5. tcsetattr() 应用配置
 *   6. read/write  收发数据
 *   7. close()     关闭串口
 */

#define _GNU_SOURCE      /* 启用 GNU 扩展函数 */

#include <errno.h>       /* errno, EINTR, EAGAIN */
#include <fcntl.h>       /* open, O_RDWR, O_NOCTTY */
#include <poll.h>        /* poll, POLLIN, POLLOUT */
#include <stdio.h>       /* printf, fprintf, perror */
#include <stdlib.h>      /* strtol, EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>      /* strcmp, strlen */
#include <termios.h>     /* tcgetattr, tcsetattr, cfsetispeed, cfsetospeed */
#include <unistd.h>      /* read, write, close */

#define READ_BUFFER_SIZE 512    /* 读取缓冲区大小 */
#define IO_TIMEOUT_MS 1000      /* I/O 超时时间(毫秒) */

/*
 * 波特率数值转 termios 常量
 * baud: 波特率数值(如 9600, 115200)
 * 返回: termios 波特率常量(如 B9600, B115200), 不支持返回 0
 *
 * termios 库使用预定义常量表示波特率, 不是直接用数值
 * 所以需要把用户输入的数值转换为对应的常量
 */
static speed_t baud_to_constant(long baud)
{
    switch (baud) {
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
#ifdef B230400
        case 230400: return B230400;    /* 某些系统支持 230400 */
#endif
        default: return 0;    /* 不支持的波特率 */
    }
}

/*
 * 配置串口参数
 * fd:    串口文件描述符
 * speed: 波特率常量(如 B115200)
 * 返回:  0=成功, -1=失败
 *
 * 配置内容:
 * 1. cfmakeraw(): 设置为原始模式(无特殊处理)
 * 2. cfsetispeed(): 设置输入波特率
 * 3. cfsetospeed(): 设置输出波特率
 * 4. 8N1: 8数据位, 无校验, 1停止位
 * 5. CLOCAL: 忽略调制解调器状态线
 * 6. CREAD:  接收使能
 */
static int configure_serial(int fd, speed_t speed)
{
    struct termios tty;

    /* tcgetattr: 获取当前串口配置
     * 如果失败, 说明 fd 不是有效的串口设备
     */
    if (tcgetattr(fd, &tty) == -1) {
        perror("tcgetattr");
        return -1;
    }

    /* cfmakeraw: 设置为原始模式
     * 原始模式下, 输入输出不做任何特殊处理
     * - 不回显输入字符
     * - 不处理特殊字符(如 Ctrl+C)
     * - 不进行换行转换
     */
    cfmakeraw(&tty);    //正确的做法就是先设置为原始模式，然后再设置波特率和数据位等参数，在这之前先获取串口配置

    /* cfsetispeed/cfsetospeed: 设置输入/输出波特率
     * 通常输入输出波特率相同
     */
    if (cfsetispeed(&tty, speed) == -1 ||
        cfsetospeed(&tty, speed) == -1) {
        perror("cfsetispeed/cfsetospeed");
        return -1;
    }

    /* 8N1 配置:
     * CS8:     8 数据位
     * PARENB:  无校验(清除校验位)
     * CSTOPB:  1 停止位(清除表示 1 位)
     * CLOCAL:  忽略调制解调器控制线
     * CREAD:   接收使能
     * CRTSCTS: 无硬件流控(清除)
     */
    tty.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
    tty.c_cflag |= CS8 | CLOCAL | CREAD;

    /* VMIN=0, VTIME=0: 非阻塞读取
     * read() 没有数据立即返回 0
     * 配合 poll() 实现超时机制
     */
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;

    /* tcflush: 清空输入输出缓冲区
     * TCIOFLUSH: 同时清空输入和输出
     * 避免读取到之前残留的数据
     */
    if (tcflush(fd, TCIOFLUSH) == -1) {
        perror("tcflush");
        return -1;
    }

    /* tcsetattr: 应用串口配置
     * TCSANOW: 立即生效(不等待输出完成)
     */
    if (tcsetattr(fd, TCSANOW, &tty) == -1) {
        perror("tcsetattr");
        return -1;
    }
    return 0;
}

/*
 * 带超时的写入函数
 * fd:         串口文件描述符
 * data:       要发送的数据
 * length:     数据长度
 * timeout_ms: 超时时间(毫秒)
 * 返回:       0=成功, -1=失败(超时或错误)
 *
 * 使用 poll() 实现超时机制:
 * 1. poll() 等待 fd 可写
 * 2. 超时返回 0, 报错退出
 * 3. 可写时调用 write() 发送数据
 * 4. 循环直到所有数据发送完成
 */
static int write_with_timeout(int fd, const void *data,
                              size_t length, int timeout_ms)
{
    const unsigned char *cursor = data;    /* 发送指针, 指向待发送位置 */

    while (length > 0) {
        /* poll: 等待 fd 可写
         * POLLOUT: 关心可写事件
         * 返回值: 0=超时, 1=可写, -1=错误
         */
        struct pollfd poll_fd = { .fd = fd, .events = POLLOUT };
        int ready = poll(&poll_fd, 1, timeout_ms);

        if (ready == 0) {
            /* 超时: 在指定时间内没有可写事件 */
            fprintf(stderr, "serial write timeout\n");
            return -1;
        }
        if (ready == -1) {
            /* 错误: 被信号打断时重试, 其他错误退出 */
            if (errno == EINTR) continue;
            perror("poll write");
            return -1;
        }

        /* write: 发送数据
         * 返回实际发送的字节数
         * 可能小于请求的长度(部分发送)
         */
        ssize_t written = write(fd, cursor, length);
        if (written > 0) {
            /* 成功发送部分数据, 移动指针, 减少剩余长度 */
            cursor += written;
            length -= (size_t)written;
        } else if (written == -1 && errno != EINTR && errno != EAGAIN) {
            /* 真正的错误(排除 EINTR 和 EAGAIN) */
            perror("write serial");
            return -1;
        }
    }
    return 0;
}

/*
 * 带超时的读取函数
 * fd:         串口文件描述符
 * buffer:     接收缓冲区
 * capacity:   缓冲区大小
 * timeout_ms: 超时时间(毫秒)
 * 返回:       >0=接收到的字节数, 0=超时, -1=错误
 *
 * 使用 poll() 实现超时机制:
 * 1. poll() 等待 fd 可读
 * 2. 超时返回 0
 * 3. 可读时调用 read() 读取数据
 * 4. 处理 EINTR(被信号打断)
 */
static ssize_t read_with_timeout(int fd, void *buffer,
                                 size_t capacity, int timeout_ms)
{
    struct pollfd poll_fd = { .fd = fd, .events = POLLIN };  //关心可读事件
    int ready;

    /* poll: 等待 fd 可读
     * 循环处理 EINTR(被信号打断)
     */
    do {
        ready = poll(&poll_fd, 1, timeout_ms);
    } while (ready == -1 && errno == EINTR);

    if (ready == 0) {
        /* 超时: 在指定时间内没有数据到达 */
        return 0;
    }
    if (ready == -1) {
        /* 错误 */
        perror("poll read");
        return -1;
    }

    /* 检查 poll 返回的事件
     * POLLERR: 错误条件
     * POLLHUP: 挂起(对端关闭)
     * POLLNVAL: 无效请求(fd 未打开)
     */
    if (poll_fd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
        fprintf(stderr, "serial poll error, revents=0x%x\n", poll_fd.revents);
        return -1;
    }

    /* read: 读取数据
     * 循环处理 EINTR(被信号打断)
     */
    ssize_t received;
    do {
        received = read(fd, buffer, capacity);
    } while (received == -1 && errno == EINTR);

    if (received == -1) {
        perror("read serial");
    }
    return received;
}

int main(int argc, char *argv[])
{
    /* 检查命令行参数 */
    if (argc < 3) {
        fprintf(stderr,
                "usage: %s <device> <baud> [message]\n"
                "example: %s /dev/ttyS1 115200 'AT'\n",
                argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    /* 解析波特率参数 */
    char *end = NULL;
    long baud = strtol(argv[2], &end, 10);
    speed_t speed = baud_to_constant(baud);
    if (end == argv[2] || *end != '\0' || speed == 0) {
        fprintf(stderr, "unsupported baud rate: %s\n", argv[2]);
        return EXIT_FAILURE;
    }

    /* 打开串口设备
     * O_RDWR:   读写模式
     * O_NOCTTY: 不成为控制终端(避免串口控制程序)
     * O_CLOEXEC: exec 时自动关闭
     * O_NONBLOCK: 非阻塞模式(配合 poll 使用)
     */
    int fd = open(argv[1], O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK);
    if (fd == -1) {
        perror("open serial");
        return EXIT_FAILURE;
    }

    /* 配置串口参数 */
    if (configure_serial(fd, speed) == -1) {
        close(fd);
        return EXIT_FAILURE;
    }

    /* 如果提供了消息参数, 发送数据，IO_TIMEOUT_MS为1000ms */
    if (argc >= 4) {
        /* write_with_timeout: 带超时的写入 */
        if (write_with_timeout(fd, argv[3], strlen(argv[3]), IO_TIMEOUT_MS) == -1) {
            close(fd);
            return EXIT_FAILURE;
        }

        /* tcdrain: 等待所有输出数据发送完成
         * 确保数据已经物理发送到串口, 不只是放入缓冲区
         */
        if (tcdrain(fd) == -1) {
            perror("tcdrain");
            close(fd);
            return EXIT_FAILURE;
        }
        printf("[serial] sent %zu bytes\n", strlen(argv[3]));
    }

    /* 接收响应数据 */
    unsigned char buffer[READ_BUFFER_SIZE];
    ssize_t received = read_with_timeout(fd, buffer, sizeof(buffer), IO_TIMEOUT_MS);

    if (received > 0) {
        /* 打印接收到的数据(十六进制) */
        printf("[serial] received %zd bytes:", received);
        for (ssize_t i = 0; i < received; i++) {
            printf(" %02X", buffer[i]);
        }
        printf("\n");
    } else if (received == 0) {
        /* 超时: 没有收到响应 */
        printf("[serial] no response within %d ms\n", IO_TIMEOUT_MS);
    }

    close(fd);
    return received < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
