#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include "common.h"
#include "config.h"
#include "network_sim.h"
#include "metrics.h"

/* HTTP Client Context */
typedef struct {
    SimConfig *config;
    NetworkSimulator *network_sim;
    PerformanceMetrics *metrics;
    ResourceList *resources;
    
    /* Connection state */
    int socket_fd;
    bool connected;
    
    /* For pipelining mode */
    int next_request_id;
    int pending_responses;
    
    /* For HTTP/2 */
    void *http2_session;  /* nghttp2_session pointer (opaque) */
    
    /* Receive buffer for pipelining mode - stores unread data from socket */
    char recv_buffer[8192];
    size_t recv_buffer_len;
} HttpClient;

/* Client Operations */

/* Initialize HTTP client */
int http_client_init(HttpClient *client, SimConfig *config, 
                     NetworkSimulator *sim, PerformanceMetrics *metrics);

/* Cleanup HTTP client */
void http_client_cleanup(HttpClient *client);

/* Connect to server */
int http_client_connect(HttpClient *client, const char *host, int port);

/* Disconnect from server */
void http_client_disconnect(HttpClient *client);

/* HTTP/1.1 Serial Mode: Send requests one by one with separate connections */
int http1_serial_send_requests(HttpClient *client, ResourceList *resources);

/* HTTP/1.1 Pipelining Mode: Send all requests on single connection */
int http1_pipelining_send_requests(HttpClient *client, ResourceList *resources);

/* HTTP/2 Multiplex Mode: Send all requests on single connection with multiple streams */
int http2_multiplex_send_requests(HttpClient *client, ResourceList *resources);

/* Send a single HTTP/1.1 request */
int http1_send_request(HttpClient *client, const char *path, int request_id, int apply_delay);

/* Receive HTTP/1.1 response */
int http1_receive_response(HttpClient *client, int request_id);

#endif /* HTTP_CLIENT_H */
