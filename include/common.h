#ifndef COMMON_H
#define COMMON_H
#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>
#include <errno.h>
#include <assert.h>
#include <stdbool.h>
#include <bits/time.h>

/* 协议模式 */
typedef enum {
    MODE_HTTP1_SERIAL,      /* HTTP/1.1 串行模式：每个请求使用独立连接 */
    MODE_HTTP1_PIPELINING,  /* HTTP/1.1 管道化模式：单连接，响应按序接收 */
    MODE_HTTP2_MULTIPLEX    /* HTTP/2 多路复用模式：单连接，并行流 */
} ProtocolMode;

/* 请求状态 */
typedef enum {
    STATE_PENDING,      /* 请求已创建，尚未发送 */
    STATE_WAITING,      /* 已发送，等待响应（可能发生队头阻塞） */
    STATE_TRANSFERRING, /* 正在接收响应数据 */
    STATE_COMPLETED,    /* 响应接收完成 */
    STATE_FAILED        /* 请求失败或超时 */
} RequestState;

/* 资源类型 */
typedef enum {
    RESOURCE_TEXT,
    RESOURCE_JPEG,
    RESOURCE_CSS,
    RESOURCE_JS,
    RESOURCE_HTML
} ResourceType;

/* 资源定义 */
typedef struct {
    char path[256];
    ResourceType type;
    size_t size;        /* 文件大小（字节） */
    char content_type[64];
} Resource;

/* 请求时间线（微秒级精度） */
typedef struct {
    uint64_t created_time;       /* 请求创建时间 */
    uint64_t send_time;          /* 首字节发送时间 */
    uint64_t first_byte_time;    /* 首字节响应接收时间 */
    uint64_t complete_time;      /* 末字节接收时间 */
    uint64_t waiting_duration;   /* 等待时长（可能的队头阻塞时间） */
} RequestTimeline;

/* 请求结构体 */
typedef struct {
    int id;
    char url[512];
    Resource resource;
    RequestState state;
    RequestTimeline timeline;
    
    /* 队头阻塞检测相关 */
    bool is_hol_blocked;
    uint64_t hol_block_start;    /* 队头阻塞开始时间 */
    uint64_t hol_block_duration; /* 队头阻塞总时长 */
    
    /* HTTP/2 专用 */
    int32_t stream_id;
} Request;

/* 仿真配置 */
typedef struct {
    ProtocolMode mode;
    int concurrent_requests;     /* 并发请求数：1-10 */
    int network_delay_ms;        /* 模拟网络延迟（毫秒） */
    float packet_loss_rate;      /* 丢包率：0.0-1.0 */
    int timeout_seconds;         /* 超时时间（秒），默认10秒 */
    char server_host[256];
    int server_port;
    char output_file[512];
    bool verbose;
} SimConfig;

/* 性能指标 */
typedef struct {
    uint64_t total_start_time;
    uint64_t total_end_time;
    uint64_t total_duration_us;
    
    int total_requests;
    int completed_requests;
    int failed_requests;
    
    /* 队头阻塞统计 */
    int hol_block_count;
    uint64_t total_hol_block_duration_us;
    
    /* 每个请求的指标数组 */
    Request *requests;
} PerformanceMetrics;

/* 工具宏 */
#define MICROSECONDS_PER_SECOND 1000000ULL
#define MILLISECONDS_PER_SECOND 1000ULL
#define MAX_CONCURRENT_REQUESTS 10
#define DEFAULT_TIMEOUT 10
#define DEFAULT_SERVER_PORT 8080
#define DEFAULT_DELAY_MS 100

/* 错误处理 */
#define CHECK_ERROR(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "错误: %s (errno: %d, %s)\n", msg, errno, strerror(errno)); \
        exit(EXIT_FAILURE); \
    } \
} while(0)

/* 获取当前时间（微秒） */
static inline uint64_t get_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * MICROSECONDS_PER_SECOND + (uint64_t)ts.tv_nsec / 1000;
}

/* 微秒转毫秒 */
static inline double us_to_ms(uint64_t us) {
    return (double)us / 1000.0;
}

/* 协议模式转字符串 */
static inline const char* mode_to_string(ProtocolMode mode) {
    switch (mode) {
        case MODE_HTTP1_SERIAL: return "HTTP/1.1 串行";
        case MODE_HTTP1_PIPELINING: return "HTTP/1.1 管道化";
        case MODE_HTTP2_MULTIPLEX: return "HTTP/2 多路复用";
        default: return "未知";
    }
}

#endif /* COMMON_H */
