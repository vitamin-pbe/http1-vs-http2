#include "metrics.h"
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

/* 性能测量初始化 */
void metrics_init(PerformanceMetrics *metrics, int num_requests) {
    metrics->total_start_time = 0;
    metrics->total_end_time = 0;
    metrics->total_duration_us = 0;
    metrics->total_requests = num_requests;
    metrics->completed_requests = 0;
    metrics->failed_requests = 0;
    metrics->hol_block_count = 0;
    metrics->total_hol_block_duration_us = 0;
    
    metrics->requests = (Request*)calloc(num_requests, sizeof(Request));
    for (int i = 0; i < num_requests; i++) {
        metrics->requests[i].id = i;
        metrics->requests[i].state = STATE_PENDING;
        metrics->requests[i].is_hol_blocked = false;
        metrics->requests[i].hol_block_duration = 0;
        metrics->requests[i].stream_id = -1;
    }
}

/* 开始整体计时 */
void metrics_start(PerformanceMetrics *metrics) {
    metrics->total_start_time = get_time_us();
}

/* 结束整体计时 */
void metrics_end(PerformanceMetrics *metrics) {
    metrics->total_end_time = get_time_us();
    metrics->total_duration_us = metrics->total_end_time - metrics->total_start_time;
}

/* 记录请求状态变更 */
void metrics_record_state_change(Request *req, RequestState new_state, uint64_t timestamp) {
    uint64_t current_time = timestamp > 0 ? timestamp : get_time_us();
    
    switch (new_state) {
        case STATE_PENDING:
            req->timeline.created_time = current_time;
            break;
        case STATE_WAITING:
            req->timeline.send_time = current_time;
            break;
        case STATE_TRANSFERRING:
            req->timeline.first_byte_time = current_time;
            if (req->timeline.send_time > 0) {
                req->timeline.waiting_duration = current_time - req->timeline.send_time;
            }
            break;
        case STATE_COMPLETED:
            req->timeline.complete_time = current_time;
            break;
        case STATE_FAILED:
            break;
    }
    
    req->state = new_state;
}

/* 检测并记录队头阻塞 */
void metrics_detect_hol_blocking(Request *req, uint64_t current_time, bool is_blocked) {
    if (is_blocked && !req->is_hol_blocked) {
        /* 队头阻塞开始 */
        req->is_hol_blocked = true;
        req->hol_block_start = current_time;
    } else if (!is_blocked && req->is_hol_blocked) {
        /* 队头阻塞结束 */
        req->is_hol_blocked = false;
        uint64_t block_duration = current_time - req->hol_block_start;
        req->hol_block_duration += block_duration;
    }
}

/* 标记请求完成 */
void metrics_mark_completed(PerformanceMetrics *metrics, int request_id, uint64_t timestamp) {
    if (request_id < 0 || request_id >= metrics->total_requests) {
        return;
    }
    
    Request *req = &metrics->requests[request_id];
    if (req->state == STATE_COMPLETED) {
        return;
    }
    if (req->state == STATE_FAILED && metrics->failed_requests > 0) {
        metrics->failed_requests--;
    }
    metrics_record_state_change(req, STATE_COMPLETED, timestamp);
    metrics->completed_requests++;
    
    /* 如果之前有队头阻塞，结束计时 */
    if (req->is_hol_blocked) {
        uint64_t block_duration = timestamp - req->hol_block_start;
        req->hol_block_duration += block_duration;
        req->is_hol_blocked = false;
    }
    
    /* 更新队头阻塞统计 */
    if (req->hol_block_duration > 0) {
        metrics->hol_block_count++;
        metrics->total_hol_block_duration_us += req->hol_block_duration;
    }
}

/* 标记请求失败 */
void metrics_mark_failed(PerformanceMetrics *metrics, int request_id, uint64_t timestamp) {
    if (request_id < 0 || request_id >= metrics->total_requests) {
        return;
    }
    
    Request *req = &metrics->requests[request_id];
    if (req->state == STATE_FAILED) {
        return;
    }
    if (req->state == STATE_COMPLETED && metrics->completed_requests > 0) {
        metrics->completed_requests--;
    }
    metrics_record_state_change(req, STATE_FAILED, timestamp);
    metrics->failed_requests++;
}

/* 计算统计信息 */
void metrics_calculate_stats(PerformanceMetrics *metrics) {
    /* 计算总耗时 */
    if (metrics->total_end_time == 0) {
        metrics->total_end_time = get_time_us();
    }
    metrics->total_duration_us = metrics->total_end_time - metrics->total_start_time;

    metrics->completed_requests = 0;
    metrics->failed_requests = 0;
    metrics->hol_block_count = 0;
    metrics->total_hol_block_duration_us = 0;

    for (int i = 0; i < metrics->total_requests; i++) {
        Request *req = &metrics->requests[i];
        if (req->state == STATE_COMPLETED) {
            metrics->completed_requests++;
        } else if (req->state == STATE_FAILED) {
            metrics->failed_requests++;
        }

        if (req->hol_block_duration > 0) {
            metrics->hol_block_count++;
            metrics->total_hol_block_duration_us += req->hol_block_duration;
        }
    }
}

/* 导出指标到JSON文件 */
bool metrics_export_json(const PerformanceMetrics *metrics, const SimConfig *config, const char *filename) {
    /* 创建输出目录（如果不存在） */
    struct stat st = {0};
    if (stat("output", &st) == -1) {
        mkdir("output", 0755);
    }
    
    /* 创建JSON对象 */
    json_object *root = json_object_new_object();
    
    /* 添加配置信息 */
    json_object *config_obj = json_object_new_object();
    json_object_object_add(config_obj, "mode", json_object_new_string(mode_to_string(config->mode)));
    json_object_object_add(config_obj, "concurrent_requests", json_object_new_int(config->concurrent_requests));
    json_object_object_add(config_obj, "network_delay_ms", json_object_new_int(config->network_delay_ms));
    json_object_object_add(config_obj, "packet_loss_rate", json_object_new_double(config->packet_loss_rate));
    json_object_object_add(config_obj, "timeout_seconds", json_object_new_int(config->timeout_seconds));
    json_object_object_add(root, "configuration", config_obj);
    
    /* 添加汇总统计 */
    json_object *summary = json_object_new_object();
    json_object_object_add(summary, "total_duration_ms", 
                          json_object_new_double(us_to_ms(metrics->total_duration_us)));
    json_object_object_add(summary, "total_requests", json_object_new_int(metrics->total_requests));
    json_object_object_add(summary, "completed_requests", json_object_new_int(metrics->completed_requests));
    json_object_object_add(summary, "failed_requests", json_object_new_int(metrics->failed_requests));
    json_object_object_add(summary, "hol_block_count", json_object_new_int(metrics->hol_block_count));
    json_object_object_add(summary, "total_hol_block_duration_ms", 
                          json_object_new_double(us_to_ms(metrics->total_hol_block_duration_us)));
    json_object_object_add(root, "summary", summary);
    
    /* 添加每个请求的详细信息 */
    json_object *requests_array = json_object_new_array();
    for (int i = 0; i < metrics->total_requests; i++) {
        const Request *req = &metrics->requests[i];
        json_object *req_obj = json_object_new_object();
        
        json_object_object_add(req_obj, "id", json_object_new_int(req->id));
        json_object_object_add(req_obj, "url", json_object_new_string(req->url));
        
        /* 状态转字符串 */
        const char *state_str;
        switch (req->state) {
            case STATE_PENDING: state_str = "pending"; break;
            case STATE_WAITING: state_str = "waiting"; break;
            case STATE_TRANSFERRING: state_str = "transferring"; break;
            case STATE_COMPLETED: state_str = "completed"; break;
            case STATE_FAILED: state_str = "failed"; break;
            default: state_str = "unknown";
        }
        json_object_object_add(req_obj, "state", json_object_new_string(state_str));
        
        /* 时间线 - 避免溢出，如果时间为0则直接输出0 */
        json_object *timeline = json_object_new_object();
        json_object_object_add(timeline, "created_ms", 
                              json_object_new_double(req->timeline.created_time > 0 ? us_to_ms(req->timeline.created_time - metrics->total_start_time) : 0));
        json_object_object_add(timeline, "send_ms", 
                              json_object_new_double(req->timeline.send_time > 0 ? us_to_ms(req->timeline.send_time - metrics->total_start_time) : 0));
        json_object_object_add(timeline, "first_byte_ms", 
                              json_object_new_double(req->timeline.first_byte_time > 0 ? us_to_ms(req->timeline.first_byte_time - metrics->total_start_time) : 0));
        json_object_object_add(timeline, "complete_ms", 
                              json_object_new_double(req->timeline.complete_time > 0 ? us_to_ms(req->timeline.complete_time - metrics->total_start_time) : 0));
        json_object_object_add(timeline, "waiting_duration_ms", 
                              json_object_new_double(us_to_ms(req->timeline.waiting_duration)));
        json_object_object_add(req_obj, "timeline", timeline);
        
        /* 队头阻塞信息 */
        json_object_object_add(req_obj, "hol_blocked", json_object_new_boolean(req->hol_block_duration > 0));
        json_object_object_add(req_obj, "hol_block_duration_ms", 
                              json_object_new_double(us_to_ms(req->hol_block_duration)));
        
        json_object_array_add(requests_array, req_obj);
    }
    json_object_object_add(root, "requests", requests_array);
    
    /* 写入文件 */
    FILE *fp = fopen(filename, "w");
    if (!fp) {
        fprintf(stderr, "错误: 无法创建输出文件 %s\n", filename);
        json_object_put(root);
        return false;
    }
    
    fprintf(fp, "%s\n", json_object_to_json_string_ext(root, JSON_C_TO_STRING_PRETTY));
    fclose(fp);
    
    json_object_put(root);
    printf("结果已导出到: %s\n", filename);
    return true;
}

void metrics_print_summary(const PerformanceMetrics *metrics) {
    printf("\n========== 性能测试结果汇总 ==========\n");
    printf("总耗时: %.2f ms\n", us_to_ms(metrics->total_duration_us));
    printf("总请求数: %d\n", metrics->total_requests);
    printf("成功完成: %d\n", metrics->completed_requests);
    printf("失败请求: %d\n", metrics->failed_requests);
    
    if (metrics->hol_block_count > 0) {
        printf("\n队头阻塞(HOL Blocking)统计:\n");
        printf("  发生次数: %d\n", metrics->hol_block_count);
        printf("  总阻塞时长: %.2f ms\n", us_to_ms(metrics->total_hol_block_duration_us));
        printf("  平均阻塞时长: %.2f ms\n", 
               us_to_ms(metrics->total_hol_block_duration_us / metrics->hol_block_count));
    }
    
    printf("\n各请求详细时间:\n");
    printf("%-5s %-12s %-12s %-12s %-12s %-12s\n", 
           "ID", "Send(ms)", "Wait(ms)", "Transfer(ms)", "Total(ms)", "HOL(ms)");
    printf("-------------------------------------------------------------\n");
    
    for (int i = 0; i < metrics->total_requests; i++) {
        const Request *req = &metrics->requests[i];
        if (req->state == STATE_COMPLETED) {
            double send_time = us_to_ms(req->timeline.send_time - metrics->total_start_time);
            double wait_time = us_to_ms(req->timeline.waiting_duration);
            double transfer_time = us_to_ms(req->timeline.complete_time - req->timeline.first_byte_time);
            double total_time = us_to_ms(req->timeline.complete_time - req->timeline.send_time);
            double hol_time = us_to_ms(req->hol_block_duration);
            
            printf("%-5d %-12.2f %-12.2f %-12.2f %-12.2f %-12.2f\n",
                   req->id, send_time, wait_time, transfer_time, total_time, hol_time);
        } else if (req->state == STATE_FAILED) {
            printf("%-5d %-40s\n", req->id, "FAILED");
        }
    }
    printf("========================================\n");
}

void metrics_cleanup(PerformanceMetrics *metrics) {
    if (metrics->requests) {
        free(metrics->requests);
        metrics->requests = NULL;
    }
}
