<<<<<<< HEAD
# HTTP/1.1与HTTP/2并发传输性能仿真平台

## 项目简介
基于C/C++实现的HTTP/1.1与HTTP/2并发传输性能对比仿真平台，支持离散事件驱动的网络模拟。

## 功能特性
- HTTP/1.1 串行请求模式（每请求独立连接）
- HTTP/1.1 简化管道化模式（单连接顺序发送，按序接收）
- HTTP/2 多路复用模式（单连接并行收发，使用nghttp2库）
- 可配置网络参数（延迟、丢包率）
- 高精度性能测量（微秒级计时）
- 队头阻塞检测与量化
- 实验数据导出（JSON格式）

## 编译环境要求
- GCC 7.0+ 或 Clang
- nghttp2库 (`sudo apt-get install libnghttp2-dev`)
- OpenSSL库 (`sudo apt-get install libssl-dev`)
- POSIX兼容系统（Linux/macOS）或 Windows with WSL

## 编译方法
```bash
make clean
make
```

## 运行方法

### 启动服务器
```bash
./bin/server
```

### 运行客户端测试
```bash
# HTTP/1.1 串行模式
./bin/client -m serial -n 5 -d 100 -l 0

# HTTP/1.1 管道化模式
./bin/client -m pipelining -n 5 -d 100 -l 0

# HTTP/2 多路复用模式
./bin/client -m multiplex -n 10 -d 100 -l 0
```

### 参数说明
- `-m, --mode`: 协议模式 (serial/pipelining/multiplex)
- `-n, --requests`: 并发请求数 (1-10)
- `-d, --delay`: 网络延迟 (ms)
- `-l, --loss`: 丢包率 (0-100)
- `-t, --timeout`: 超时时间 (秒，默认10)
- `-o, --output`: 输出文件路径

## 输出数据格式
仿真结果导出为JSON格式，包含：
- 每个请求的详细时间戳（发起、等待、传输、完成）
- 队头阻塞事件记录
- 总耗时统计
- 网络参数配置

## 项目结构
```
http_simulator/
├── include/         # 头文件
│   ├── common.h     # 公共定义
│   ├── config.h     # 配置管理
│   ├── network_sim.h # 网络仿真
│   ├── metrics.h    # 性能测量
│   └── http_client.h # HTTP客户端
├── src/             # 源代码
│   ├── main.c       # 主程序入口
│   ├── http1_client.c # HTTP/1.1客户端
│   ├── http2_client.c # HTTP/2客户端
│   ├── server.c     # 服务器
│   ├── network_sim.c # 网络仿真核心
│   ├── metrics.c    # 性能测量
│   └── config.c     # 配置管理
├── resources/       # 测试资源文件
│   ├── test.txt
│   └── test.jpg
├── output/          # 输出目录
└── Makefile         # 编译脚本
```
=======
# http1-vs-http2
一个可视化协议性能比较的仿真平台
>>>>>>> 17fe4272297d70ffbfeb71ac0ed01d37be0c5c72
