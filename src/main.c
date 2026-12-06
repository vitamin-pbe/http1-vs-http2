#include "common.h"
#include "config.h"
#include "network_sim.h"
#include "metrics.h"
#include "http_client.h"

int main(int argc, char *argv[]) {
    SimConfig config;
    NetworkSimulator network_sim;
    PerformanceMetrics metrics;
    HttpClient client;
    ResourceList resources;
    
    /* Initialize configuration with defaults */
    config_init(&config);
    
    /* Parse command line arguments */
    if (!config_parse_args(&config, argc, argv)) {
        return 1;
    }
    
    /* Print configuration */
    config_print(&config);
    
    /* Initialize resources */
    resource_list_init(&resources);
    
    /* Initialize network simulator */
    network_sim_init(&network_sim, config.network_delay_ms, config.packet_loss_rate);
    
    /* Initialize performance metrics */
    metrics_init(&metrics, config.concurrent_requests);
    
    /* Initialize HTTP client */
    if (http_client_init(&client, &config, &network_sim, &metrics) < 0) {
        fprintf(stderr, "Failed to initialize HTTP client\n");
        metrics_cleanup(&metrics);
        return 1;
    }
    
    /* Start timing */
    metrics_start(&metrics);
    printf("开始仿真测试...\n\n");
    
    /* Run simulation based on mode */
    int result = 0;
    switch (config.mode) {
        case MODE_HTTP1_SERIAL:
            result = http1_serial_send_requests(&client, &resources);
            break;
            
        case MODE_HTTP1_PIPELINING:
            result = http1_pipelining_send_requests(&client, &resources);
            break;
            
        case MODE_HTTP2_MULTIPLEX:
            result = http2_multiplex_send_requests(&client, &resources);
            break;
            
        default:
            fprintf(stderr, "Unknown mode\n");
            result = -1;
    }
    
    /* End timing */
    metrics_end(&metrics);
    
    /* Calculate statistics */
    metrics_calculate_stats(&metrics);
    
    /* Print network simulation stats */
    network_sim_print_stats(&network_sim);
    
    /* Print performance summary */
    metrics_print_summary(&metrics);
    
    /* Export results to JSON */
    if (strlen(config.output_file) > 0) {
        metrics_export_json(&metrics, &config, config.output_file);
    }
    
    /* Cleanup */
    http_client_cleanup(&client);
    network_sim_reset(&network_sim);
    metrics_cleanup(&metrics);
    
    printf("\n仿真测试完成!\n");
    return result < 0 ? 1 : 0;
}
