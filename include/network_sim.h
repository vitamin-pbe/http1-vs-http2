#ifndef NETWORK_SIM_H
#define NETWORK_SIM_H

#include "common.h"

/* Network Packet Structure for Simulation */
typedef struct NetworkPacket {
    uint64_t send_time;          /* When packet should be sent (virtual time) */
    uint64_t arrive_time;        /* When packet arrives (after delay) */
    size_t size;                 /* Packet size in bytes */
    bool is_lost;                /* Whether packet is lost */
    void *data;                  /* Packet data */
    struct NetworkPacket *next;  /* For linked list */
} NetworkPacket;

/* Network Simulator State */
typedef struct {
    int delay_ms;                /* Base delay in milliseconds */
    float loss_rate;             /* Packet loss rate 0.0-1.0 */
    uint64_t current_time_us;    /* Current virtual time */
    uint64_t start_time_us;      /* Simulation start time */
    
    /* Statistics */
    int packets_sent;
    int packets_arrived;
    int packets_lost;
    
    /* Packet queue (simplified) */
    NetworkPacket *packet_queue;
} NetworkSimulator;

/* Initialize network simulator */
void network_sim_init(NetworkSimulator *sim, int delay_ms, float loss_rate);

/* Reset simulator state */
void network_sim_reset(NetworkSimulator *sim);

/* Simulate sending a packet, returns arrival time */
uint64_t network_sim_send_packet(NetworkSimulator *sim, size_t size);

/* Check if a packet should be lost */
bool network_sim_should_drop(NetworkSimulator *sim);

/* Get current virtual time */
uint64_t network_sim_get_time(const NetworkSimulator *sim);

/* Advance simulation time */
void network_sim_advance_time(NetworkSimulator *sim, uint64_t microseconds);

/* Calculate transmission time for a message */
uint64_t network_sim_calc_transmit_time(NetworkSimulator *sim, size_t bytes, int bandwidth_mbps);

/* Print simulation statistics */
void network_sim_print_stats(const NetworkSimulator *sim);

#endif /* NETWORK_SIM_H */
