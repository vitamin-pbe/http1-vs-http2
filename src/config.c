#include "config.h"
#include <getopt.h>

void config_init(SimConfig *config) {
    config->mode = MODE_HTTP1_SERIAL;
    config->concurrent_requests = 5;
    config->network_delay_ms = DEFAULT_DELAY_MS;
    config->packet_loss_rate = 0.0f;
    config->timeout_seconds = DEFAULT_TIMEOUT;
    strncpy(config->server_host, DEFAULT_SERVER_HOST, sizeof(config->server_host) - 1);
    config->server_port = DEFAULT_SERVER_PORT;
    strncpy(config->output_file, DEFAULT_OUTPUT_FILE, sizeof(config->output_file) - 1);
    config->verbose = false;
}

void config_print_usage(const char *program) {
    printf("HTTP/1.1与HTTP/2并发传输性能仿真平台\n");
    printf("用法: %s [选项]\n\n", program);
    printf("选项:\n");
    printf("  -m, --mode <mode>        协议模式: serial|pipelining|multiplex (默认: serial)\n");
    printf("  -n, --requests <num>     并发请求数 1-10 (默认: 5)\n");
    printf("  -d, --delay <ms>         网络延迟 毫秒 (默认: 100)\n");
    printf("  -l, --loss <rate>        丢包率 0.0-1.0 (默认: 0.0)\n");
    printf("  -t, --timeout <sec>      超时时间 秒 (默认: 10)\n");
    printf("  -h, --host <host>        服务器地址 (默认: 127.0.0.1)\n");
    printf("  -p, --port <port>        服务器端口 (默认: 8080)\n");
    printf("  -o, --output <file>      输出文件路径 (默认: output/result.json)\n");
    printf("  -v, --verbose            详细输出\n");
    printf("  --help                   显示帮助\n");
    printf("\n示例:\n");
    printf("  %s -m serial -n 5 -d 100\n", program);
    printf("  %s -m pipelining -n 5 -d 100 -l 0.01\n", program);
    printf("  %s -m multiplex -n 10 -d 50\n", program);
}

bool config_parse_args(SimConfig *config, int argc, char *argv[]) {
    static struct option long_options[] = {
        {"mode", required_argument, 0, 'm'},
        {"requests", required_argument, 0, 'n'},
        {"delay", required_argument, 0, 'd'},
        {"loss", required_argument, 0, 'l'},
        {"timeout", required_argument, 0, 't'},
        {"host", required_argument, 0, 'h'},
        {"port", required_argument, 0, 'p'},
        {"output", required_argument, 0, 'o'},
        {"verbose", no_argument, 0, 'v'},
        {"help", no_argument, 0, 0},
        {0, 0, 0, 0}
    };

    int c;
    int option_index = 0;
    
    while ((c = getopt_long(argc, argv, "m:n:d:l:t:h:p:o:v", long_options, &option_index)) != -1) {
        switch (c) {
            case 0:
                if (strcmp(long_options[option_index].name, "help") == 0) {
                    config_print_usage(argv[0]);
                    return false;
                }
                break;
            case 'm':
                if (strcmp(optarg, "serial") == 0) {
                    config->mode = MODE_HTTP1_SERIAL;
                } else if (strcmp(optarg, "pipelining") == 0) {
                    config->mode = MODE_HTTP1_PIPELINING;
                } else if (strcmp(optarg, "multiplex") == 0) {
                    config->mode = MODE_HTTP2_MULTIPLEX;
                } else {
                    fprintf(stderr, "错误: 无效的模式 '%s'\n", optarg);
                    return false;
                }
                break;
            case 'n':
                config->concurrent_requests = atoi(optarg);
                if (config->concurrent_requests < 1 || config->concurrent_requests > MAX_CONCURRENT_REQUESTS) {
                    fprintf(stderr, "错误: 请求数必须在 1-%d 之间\n", MAX_CONCURRENT_REQUESTS);
                    return false;
                }
                break;
            case 'd':
                config->network_delay_ms = atoi(optarg);
                if (config->network_delay_ms < 0) {
                    fprintf(stderr, "错误: 延迟不能为负数\n");
                    return false;
                }
                break;
            case 'l':
                config->packet_loss_rate = atof(optarg);
                if (config->packet_loss_rate < 0.0f || config->packet_loss_rate > 1.0f) {
                    fprintf(stderr, "错误: 丢包率必须在 0.0-1.0 之间\n");
                    return false;
                }
                break;
            case 't':
                config->timeout_seconds = atoi(optarg);
                if (config->timeout_seconds <= 0) {
                    fprintf(stderr, "错误: 超时时间必须大于0\n");
                    return false;
                }
                break;
            case 'h':
                strncpy(config->server_host, optarg, sizeof(config->server_host) - 1);
                break;
            case 'p':
                config->server_port = atoi(optarg);
                if (config->server_port <= 0 || config->server_port > 65535) {
                    fprintf(stderr, "错误: 端口号无效\n");
                    return false;
                }
                break;
            case 'o':
                strncpy(config->output_file, optarg, sizeof(config->output_file) - 1);
                break;
            case 'v':
                config->verbose = true;
                break;
            case '?':
                config_print_usage(argv[0]);
                return false;
        }
    }
    
    return true;
}

void config_print(const SimConfig *config) {
    printf("\n========== 仿真配置 ==========\n");
    printf("协议模式: %s\n", mode_to_string(config->mode));
    printf("并发请求数: %d\n", config->concurrent_requests);
    printf("网络延迟: %d ms\n", config->network_delay_ms);
    printf("丢包率: %.2f%%\n", config->packet_loss_rate * 100);
    printf("超时时间: %d s\n", config->timeout_seconds);
    printf("服务器: %s:%d\n", config->server_host, config->server_port);
    printf("输出文件: %s\n", config->output_file);
    printf("==============================\n\n");
}

void resource_list_init(ResourceList *list) {
    list->count = 5;
    
    /* 资源1：小型文本文件 */
    strcpy(list->resources[0].path, "/test1.txt");
    list->resources[0].type = RESOURCE_TEXT;
    list->resources[0].size = 1024;  /* 1KB */
    strcpy(list->resources[0].content_type, "text/plain");
    
    /* 资源2：小型JPEG图片 */
    strcpy(list->resources[1].path, "/test1.jpg");
    list->resources[1].type = RESOURCE_JPEG;
    list->resources[1].size = 10240; /* 10KB */
    strcpy(list->resources[1].content_type, "image/jpeg");
    
    /* 资源3：CSS文件 */
    strcpy(list->resources[2].path, "/style.css");
    list->resources[2].type = RESOURCE_CSS;
    list->resources[2].size = 5120;  /* 5KB */
    strcpy(list->resources[2].content_type, "text/css");
    
    /* 资源4：JS文件 */
    strcpy(list->resources[3].path, "/script.js");
    list->resources[3].type = RESOURCE_JS;
    list->resources[3].size = 8192;  /* 8KB */
    strcpy(list->resources[3].content_type, "application/javascript");
    
    /* 资源5：HTML文件 */
    strcpy(list->resources[4].path, "/index.html");
    list->resources[4].type = RESOURCE_HTML;
    list->resources[4].size = 4096;  /* 4KB */
    strcpy(list->resources[4].content_type, "text/html");
}

const Resource* resource_list_get(const ResourceList *list, int index) {
    if (index < 0 || index >= list->count) {
        return NULL;
    }
    return &list->resources[index];
}

int resource_list_count(const ResourceList *list) {
    return list->count;
}
