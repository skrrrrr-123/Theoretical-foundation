# Makefile - 嵌入式Linux项目的构建文件
#
# 学习要点:
# 1. 变量定义 (CC, CFLAGS, TARGET)
# 2. 规则: 目标: 依赖
# 3. 自动变量 ($@, $<, $^)
# 4. 伪目标 (.PHONY)   告诉make这些all，run, clean, install不是文件，每次都要执行

# 编译器 - 嵌入式开发中常用 arm-linux-gnueabihf-gcc 等交叉编译器
CC      = gcc
CFLAGS  = -Wall -Wextra -g    # 编译选项: 开启警告, 生成调试信息
TARGET  = hello                # 最终生成的可执行文件名
SRC     = hello.c              # 源文件

# 默认目标: 输入 make 即可执行
all: $(TARGET)

# 链接规则: 从源文件生成可执行文件
# $@ = 目标文件名 (hello)
# $< = 第一个依赖文件 (hello.c)
$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

# 运行程序
run: $(TARGET)
	./$(TARGET)

# 清理编译产物
clean:
	rm -f $(TARGET)

# 安装到系统目录 (嵌入式中常用)
install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/

# 伪目标: 不生成实际文件的目标
.PHONY: all run clean install
