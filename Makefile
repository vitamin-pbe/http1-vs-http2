# HTTP/1.1与HTTP/2并发传输性能仿真平台 - Makefile

# Compiler settings
CC = gcc
CFLAGS = -Wall -Wextra -O2 -g -I./include -std=c99 -DENABLE_HTTP2
LDFLAGS = -lnghttp2 -ljson-c -lpthread -lm

# Directories
SRCDIR = src
INCDIR = include
OBJDIR = obj
BINDIR = bin

# Source files
SOURCES = $(wildcard $(SRCDIR)/*.c)
OBJECTS = $(patsubst $(SRCDIR)/%.c,$(OBJDIR)/%.o,$(SOURCES))

# Targets
CLIENT_TARGET = $(BINDIR)/client
SERVER_TARGET = $(BINDIR)/server

# Default target
all: directories $(CLIENT_TARGET) $(SERVER_TARGET)

# Create directories
directories:
	@mkdir -p $(OBJDIR) $(BINDIR) output

# Client executable (main.c + http1_client.c + http2_client.c + other modules)
CLIENT_OBJECTS = $(OBJDIR)/main.o \
                 $(OBJDIR)/config.o \
                 $(OBJDIR)/network_sim.o \
                 $(OBJDIR)/metrics.o \
                 $(OBJDIR)/http1_client.o \
                 $(OBJDIR)/http2_client.o

$(CLIENT_TARGET): $(CLIENT_OBJECTS)
	$(CC) $(CLIENT_OBJECTS) -o $@ $(LDFLAGS)
	@echo "客户端编译完成: $@"

# Server executable
$(SERVER_TARGET): $(OBJDIR)/server.o
	$(CC) $< -o $@ $(LDFLAGS)
	@echo "服务器编译完成: $@"

# Object files
$(OBJDIR)/%.o: $(SRCDIR)/%.c
	$(CC) $(CFLAGS) -c $< -o $@

# Clean
clean:
	rm -rf $(OBJDIR) $(BINDIR)
	rm -f output/*.json
	@echo "清理完成"

# Rebuild
rebuild: clean all

# Run server
run-server: $(SERVER_TARGET)
	./$(SERVER_TARGET)

# Run client tests
run-serial: $(CLIENT_TARGET)
	./$(CLIENT_TARGET) -m serial -n 5 -d 100 -v

run-pipelining: $(CLIENT_TARGET)
	./$(CLIENT_TARGET) -m pipelining -n 5 -d 100 -v

run-multiplex: $(CLIENT_TARGET)
	./$(CLIENT_TARGET) -m multiplex -n 10 -d 100 -v

# Test with different network conditions
test-lan: $(CLIENT_TARGET)
	@echo "=== 测试局域网条件 (低延迟) ==="
	./$(CLIENT_TARGET) -m serial -n 5 -d 10 -o output/serial_lan.json
	./$(CLIENT_TARGET) -m pipelining -n 5 -d 10 -o output/pipelining_lan.json
	./$(CLIENT_TARGET) -m multiplex -n 10 -d 10 -o output/multiplex_lan.json

test-wan: $(CLIENT_TARGET)
	@echo "=== 测试广域网条件 (高延迟) ==="
	./$(CLIENT_TARGET) -m serial -n 5 -d 200 -o output/serial_wan.json
	./$(CLIENT_TARGET) -m pipelining -n 5 -d 200 -o output/pipelining_wan.json
	./$(CLIENT_TARGET) -m multiplex -n 10 -d 200 -o output/multiplex_wan.json

test-lossy: $(CLIENT_TARGET)
	@echo "=== 测试丢包网络条件 ==="
	./$(CLIENT_TARGET) -m serial -n 5 -d 100 -l 0.01 -o output/serial_lossy.json
	./$(CLIENT_TARGET) -m pipelining -n 5 -d 100 -l 0.01 -o output/pipelining_lossy.json
	./$(CLIENT_TARGET) -m multiplex -n 10 -d 100 -l 0.01 -o output/multiplex_lossy.json

# Help
help:
	@echo "HTTP/1.1与HTTP/2并发传输性能仿真平台"
	@echo ""
	@echo "编译目标:"
	@echo "  make all          - 编译客户端和服务器"
	@echo "  make clean        - 清理编译产物"
	@echo "  make rebuild      - 重新编译"
	@echo ""
	@echo "运行目标:"
	@echo "  make run-server   - 启动服务器"
	@echo "  make run-serial   - 运行串行模式测试"
	@echo "  make run-pipelining - 运行管道化模式测试"
	@echo "  make run-multiplex  - 运行多路复用模式测试"
	@echo ""
	@echo "批量测试:"
	@echo "  make test-lan     - 测试局域网条件"
	@echo "  make test-wan     - 测试广域网条件"
	@echo "  make test-lossy   - 测试丢包网络条件"

.PHONY: all directories clean rebuild run-server run-serial run-pipelining run-multiplex test-lan test-wan test-lossy help
