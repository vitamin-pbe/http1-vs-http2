#include "network_sim.h"
#include <math.h>

/* 随机数种子初始化 */
static int random_initialized = 0;

static void init_random(void) {
    if (!random_initialized) {
        srand((unsigned int)time(NULL));
        random_initialized = 1;
    }
}

/* 初始化网络仿真器 */
void network_sim_init(NetworkSimulator *sim, int delay_ms, float loss_rate) {
    sim->delay_ms = delay_ms;
    sim->loss_rate = loss_rate;
    sim->current_time_us = 0;
    sim->start_time_us = get_time_us();
    sim->packets_sent = 0;
    sim->packets_arrived = 0;
    sim->packets_lost = 0;
    sim->packet_queue = NULL;
    
    init_random();
}

/* 重置仿真器状态 */
void network_sim_reset(NetworkSimulator *sim) {
    sim->current_time_us = 0;
    sim->packets_sent = 0;
    sim->packets_arrived = 0;
    sim->packets_lost = 0;
    
    /* 释放剩余的数据包 */
    NetworkPacket *current = sim->packet_queue;
    while (current != NULL) {
        NetworkPacket *next = current->next;
        free(current->data);
        free(current);
        current = next;
    }
    sim->packet_queue = NULL;
}

/* 判断数据包是否应该丢失 */
bool network_sim_should_drop(NetworkSimulator *sim) {
    if (sim->loss_rate <= 0.0f) {
        return false;
    }
    
    float random_val = (float)rand() / (float)RAND_MAX;
    return random_val < sim->loss_rate;
}

/* 模拟发送数据包，返回到达时间 */
uint64_t network_sim_send_packet(NetworkSimulator *sim __attribute__((unused)), size_t size __attribute__((unused))) {
    sim->packets_sent++;
    
    /* 判断数据包是否丢失 */
    if (network_sim_should_drop(sim)) {
        sim->packets_lost++;
        return 0; /* 返回0表示数据包已丢失 */
    }
    
    /* 计算到达时间：当前时间 + 延迟 */
    uint64_t delay_us = (uint64_t)sim->delay_ms * 1000;
    uint64_t arrive_time = sim->current_time_us + delay_us;
    
    sim->packets_arrived++;
    return arrive_time;
}

/* 获取当前虚拟时间 */
uint64_t network_sim_get_time(const NetworkSimulator *sim) {
    return sim->current_time_us;
}

/* 推进仿真时间 */
void network_sim_advance_time(NetworkSimulator *sim, uint64_t microseconds) {
    sim->current_time_us += microseconds;
}

/* 计算消息传输时间 */
uint64_t network_sim_calc_transmit_time(NetworkSimulator *sim __attribute__((unused)), size_t bytes, int bandwidth_mbps) {
    /* 根据给定带宽计算传输时间 */
    /* bytes * 8 = 比特数，除以Mbps = 微秒数 */
    if (bandwidth_mbps <= 0) {
        return 0;
    }
    
    uint64_t bits = bytes * 8;
    uint64_t time_us = (bits * 1000000ULL) / (uint64_t)bandwidth_mbps / 1000000ULL;
    return time_us;
}

/* 打印仿真统计信息 */
void network_sim_print_stats(const NetworkSimulator *sim) {
    printf("\n========== 网络仿真统计 ==========\n");
    printf("发送数据包: %d\n", sim->packets_sent);
    printf("成功到达: %d\n", sim->packets_arrived);
    printf("丢失数据包: %d\n", sim->packets_lost);
    if (sim->packets_sent > 0) {
        printf("实际丢包率: %.2f%%\n", 
               (float)sim->packets_lost / sim->packets_sent * 100);
    }
    printf("==================================\n");
}
