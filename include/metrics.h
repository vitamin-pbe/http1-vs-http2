#ifndef METRICS_H
#define METRICS_H

#include "common.h"
#include <json-c/json.h>

/* 性能测量初始化 */
void metrics_init(PerformanceMetrics *metrics, int num_requests);

/* 开始整体计时 */
void metrics_start(PerformanceMetrics *metrics);

/* 结束整体计时 */
void metrics_end(PerformanceMetrics *metrics);

/* 记录请求状态变更 */
void metrics_record_state_change(Request *req, RequestState new_state, uint64_t timestamp);

/* 检测并记录HTTP/1.1管道化的队头阻塞 */
void metrics_detect_hol_blocking(Request *req, uint64_t current_time, bool is_blocked);

/* 标记请求完成 */
void metrics_mark_completed(PerformanceMetrics *metrics, int request_id, uint64_t timestamp);

/* 标记请求失败 */
void metrics_mark_failed(PerformanceMetrics *metrics, int request_id, uint64_t timestamp);

/* 计算统计信息 */
void metrics_calculate_stats(PerformanceMetrics *metrics);

/* 导出指标到JSON文件 */
bool metrics_export_json(const PerformanceMetrics *metrics, const SimConfig *config, const char *filename);

/* 打印汇总信息到控制台 */
void metrics_print_summary(const PerformanceMetrics *metrics);

/* 释放指标资源 */
void metrics_cleanup(PerformanceMetrics *metrics);

#endif /* METRICS_H */
