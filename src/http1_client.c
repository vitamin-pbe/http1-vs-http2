#include "http_client.h"
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>

int http_client_init(HttpClient *client, SimConfig *config, 
                     NetworkSimulator *sim, PerformanceMetrics *metrics) {
    client->config = config;
    client->network_sim = sim;
    client->metrics = metrics;
    client->socket_fd = -1;
    client->connected = false;
    client->next_request_id = 0;
    client->pending_responses = 0;
    client->http2_session = NULL;
    return 0;
}

void http_client_cleanup(HttpClient *client) {
    if (client->connected) {
        http_client_disconnect(client);
    }
}

int http_client_connect(HttpClient *client, const char *host, int port) {
    struct sockaddr_in server_addr;
    struct hostent *server;
    
    /* Create socket */
    client->socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (client->socket_fd < 0) {
        perror("Socket creation failed");
        return -1;
    }
    
    /* Set socket timeout */
    struct timeval tv;
    tv.tv_sec = client->config->timeout_seconds;
    tv.tv_usec = 0;
    setsockopt(client->socket_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(client->socket_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    
    /* Resolve hostname */
    server = gethostbyname(host);
    if (server == NULL) {
        fprintf(stderr, "ERROR: Host not found: %s\n", host);
        close(client->socket_fd);
        client->socket_fd = -1;
        return -1;
    }
    
    /* Setup server address */
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    memcpy(&server_addr.sin_addr.s_addr, server->h_addr, server->h_length);
    server_addr.sin_port = htons(port);
    
    /* Connect to server */
    if (connect(client->socket_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection failed");
        close(client->socket_fd);
        client->socket_fd = -1;
        return -1;
    }
    
    client->connected = true;
    
    if (client->config->verbose) {
        printf("Connected to %s:%d\n", host, port);
    }
    
    return 0;
}

void http_client_disconnect(HttpClient *client) {
    if (client->socket_fd >= 0) {
        close(client->socket_fd);
        client->socket_fd = -1;
    }
    client->connected = false;
    
    if (client->config->verbose) {
        printf("Disconnected from server\n");
    }
}

int http1_send_request(HttpClient *client, const char *path, int request_id, int apply_delay) {
    char request[1024];
    int request_len;
    
    /* Build HTTP/1.1 request */
    request_len = snprintf(request, sizeof(request),
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "User-Agent: HttpSim/1.0\r\n"
        "Accept: */*\r\n"
        "Connection: keep-alive\r\n"
        "\r\n",
        path, client->config->server_host);
    
    /* Record send time */
    uint64_t send_time = get_time_us();
    metrics_record_state_change(&client->metrics->requests[request_id], STATE_WAITING, send_time);
    snprintf(client->metrics->requests[request_id].url, sizeof(client->metrics->requests[request_id].url),
             "http://%s:%d%s", client->config->server_host, client->config->server_port, path);
    
    /* Simulate network delay for sending request (only in serial mode) */
    if (apply_delay && client->network_sim->delay_ms > 0) {
        usleep(client->network_sim->delay_ms * 1000);
    }

    if (network_sim_send_packet(client->network_sim, request_len) == 0) {
        metrics_mark_failed(client->metrics, request_id, get_time_us());
        return -1;
    }
    
    /* Actually send the request */
    int sent = send(client->socket_fd, request, request_len, 0);
    if (sent < 0) {
        perror("Send failed");
        metrics_mark_failed(client->metrics, request_id, get_time_us());
        return -1;
    }
    
    if (client->config->verbose) {
        printf("Request %d sent: %s\n", request_id, path);
    }
    
    return 0;
}

/* Static buffer for pipelined response data - persists across function calls */
static char pipeline_buffer[16384];
static int pipeline_buf_len = 0;

int http1_receive_response(HttpClient *client, int request_id) {
    char temp_buffer[8192];
    uint64_t first_byte_time = 0;
    uint64_t complete_time = 0;
    int content_length = 0;
    
    /* First, check if we already have a complete response in pipeline_buffer */
    if (pipeline_buf_len > 0) {
        char *header_end = strstr(pipeline_buffer, "\r\n\r\n");
        if (header_end) {
            int header_len = header_end - pipeline_buffer + 4;
            
            /* Parse Content-Length */
            char *cl = strstr(pipeline_buffer, "Content-Length: ");
            if (cl && cl < header_end) {
                sscanf(cl, "Content-Length: %d", &content_length);
            }
            
            /* Check if we have full response */
            if (pipeline_buf_len >= header_len + content_length) {
                /* We have a complete response in buffer */
                first_byte_time = get_time_us();
                complete_time = first_byte_time;
                
                /* Remove this response from buffer */
                int response_len = header_len + content_length;
                int remaining = pipeline_buf_len - response_len;
                if (remaining > 0) {
                    memmove(pipeline_buffer, pipeline_buffer + response_len, remaining);
                    pipeline_buf_len = remaining;
                } else {
                    pipeline_buf_len = 0;
                }
                
                metrics_record_state_change(&client->metrics->requests[request_id], STATE_TRANSFERRING, first_byte_time);
                metrics_mark_completed(client->metrics, request_id, complete_time);
                
                if (client->network_sim->delay_ms > 0) {
                    usleep(client->network_sim->delay_ms * 1000);
                }
                return 0;
            }
        }
    }
    
    /* Need to receive more data from socket */
    while (1) {
        /* Make sure we have space in pipeline_buffer */
        if (pipeline_buf_len >= (int)sizeof(pipeline_buffer) - 1) {
            break; /* Buffer full */
        }
        
        int to_read = sizeof(pipeline_buffer) - pipeline_buf_len - 1;
        if (to_read > (int)sizeof(temp_buffer)) {
            to_read = sizeof(temp_buffer);
        }
        
        int received = recv(client->socket_fd, temp_buffer, to_read, 0);
        
        if (received < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                /* Timeout */
                break;
            }
            perror("Receive failed");
            return -1;
        }
        
        if (received == 0) {
            /* Connection closed */
            break;
        }

        if (network_sim_send_packet(client->network_sim, (size_t)received) == 0) {
            continue;
        }
        
        /* Append to pipeline buffer */
        memcpy(pipeline_buffer + pipeline_buf_len, temp_buffer, received);
        pipeline_buf_len += received;
        pipeline_buffer[pipeline_buf_len] = '\0';
        
        /* Record first byte time on first actual socket read for this request */
        if (first_byte_time == 0) {
            first_byte_time = get_time_us();
        }
        
        /* Check if we now have a complete response */
        char *header_end = strstr(pipeline_buffer, "\r\n\r\n");
        if (header_end) {
            int header_len = header_end - pipeline_buffer + 4;
            
            if (content_length == 0) {
                char *cl = strstr(pipeline_buffer, "Content-Length: ");
                if (cl && cl < header_end) {
                    sscanf(cl, "Content-Length: %d", &content_length);
                }
            }
            
            if (pipeline_buf_len >= header_len + content_length) {
                /* Complete response received */
                complete_time = get_time_us();
                
                /* Remove this response from buffer */
                int response_len = header_len + content_length;
                int remaining = pipeline_buf_len - response_len;
                if (remaining > 0) {
                    memmove(pipeline_buffer, pipeline_buffer + response_len, remaining);
                    pipeline_buf_len = remaining;
                } else {
                    pipeline_buf_len = 0;
                }
                
                metrics_record_state_change(&client->metrics->requests[request_id], STATE_TRANSFERRING, first_byte_time);
                metrics_mark_completed(client->metrics, request_id, complete_time);
                
                if (client->network_sim->delay_ms > 0) {
                    usleep(client->network_sim->delay_ms * 1000);
                }
                return 0;
            }
        }
    }
    
    /* If we get here, we timed out or connection closed without complete response */
    if (client->metrics->requests[request_id].state != STATE_FAILED) {
        metrics_mark_failed(client->metrics, request_id, get_time_us());
    }
    
    return 0;
}

int http1_serial_send_requests(HttpClient *client, ResourceList *resources) {
    int num_requests = client->config->concurrent_requests;
    int resource_count = resource_list_count(resources);
    
    if (client->config->verbose) {
        printf("\n=== HTTP/1.1 Serial Mode: %d requests ===\n", num_requests);
    }
    
    for (int i = 0; i < num_requests; i++) {
        const Resource *res = resource_list_get(resources, i % resource_count);
        if (!res) continue;
        
        /* Connect for each request (new connection per request) */
        if (http_client_connect(client, client->config->server_host, 
                                client->config->server_port) < 0) {
            metrics_mark_failed(client->metrics, i, get_time_us());
            continue;
        }
        
        /* Send request with delay (serial mode) */
        if (http1_send_request(client, res->path, i, 1) < 0) {
            http_client_disconnect(client);
            continue;
        }
        
        /* Receive response */
        http1_receive_response(client, i);
        
        /* Disconnect */
        http_client_disconnect(client);
    }
    
    return 0;
}

int http1_pipelining_send_requests(HttpClient *client, ResourceList *resources) {
    int num_requests = client->config->concurrent_requests;
    int resource_count = resource_list_count(resources);
    pipeline_buf_len = 0;
    
    if (client->config->verbose) {
        printf("\n=== HTTP/1.1 Pipelining Mode: %d requests ===\n", num_requests);
    }
    
    /* Single connection for all requests */
    if (http_client_connect(client, client->config->server_host, 
                            client->config->server_port) < 0) {
        fprintf(stderr, "Failed to connect to server\n");
        return -1;
    }
    
    /* Send all requests first (pipelining - no per-request delay, requests sent back-to-back) */
    for (int i = 0; i < num_requests; i++) {
        const Resource *res = resource_list_get(resources, i % resource_count);
        if (!res) continue;
        
        /* Apply delay only on first request, subsequent requests sent without delay */
        int apply_delay = (i == 0) ? 1 : 0;
        if (http1_send_request(client, res->path, i, apply_delay) == 0) {
            client->pending_responses++;
        }
    }
    
    /* Now receive responses in order (HOL blocking occurs here) */
    uint64_t prev_complete_time = 0;
    for (int i = 0; i < num_requests; i++) {
        /* Receive response - this may block waiting for previous responses (HOL blocking) */
        if (http1_receive_response(client, i) == 0) {
            uint64_t complete_time = client->metrics->requests[i].timeline.complete_time;
            
            /* Check if this request had to wait for previous (HOL blocking) */
            if (i > 0 && prev_complete_time > 0) {
                uint64_t first_byte_time = client->metrics->requests[i].timeline.first_byte_time;
                if (first_byte_time > prev_complete_time) {
                    /* This request started after previous completed - record waiting time as HOL blocking */
                    uint64_t hol_duration = first_byte_time - prev_complete_time;
                    if (hol_duration > 1000) { /* Only count if > 1ms */
                        client->metrics->requests[i].is_hol_blocked = true;
                        client->metrics->requests[i].hol_block_duration = hol_duration;
                        client->metrics->hol_block_count++;
                        client->metrics->total_hol_block_duration_us += hol_duration;
                    }
                }
            }
            
            prev_complete_time = complete_time;
        }
        
        client->pending_responses--;
    }
    
    for (int i = 0; i < num_requests; i++) {
        if (client->metrics->requests[i].state != STATE_COMPLETED &&
            client->metrics->requests[i].state != STATE_FAILED) {
            metrics_mark_failed(client->metrics, i, get_time_us());
        }
    }

    http_client_disconnect(client);
    return 0;
}
