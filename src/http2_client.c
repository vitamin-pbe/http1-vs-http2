#include "http_client.h"
#include <unistd.h>
#include <sys/socket.h>
#include <nghttp2/nghttp2.h>

/* Helper macro for creating nghttp2_nv entries */
#define MAKE_NV2(NAME, VALUE) \
    { (uint8_t*)(NAME), (uint8_t*)(VALUE), sizeof(NAME)-1, sizeof(VALUE)-1, 0 }

#define MAKE_NV_CS(NAME, VALUE) \
    { (uint8_t*)(NAME), (uint8_t*)(VALUE), sizeof(NAME)-1, strlen(VALUE), 0 }

/* HTTP/2 Stream Data Structure */
typedef struct {
    int32_t stream_id;
    int request_id;
    HttpClient *client;
    char *response_data;
    size_t response_size;
    size_t response_capacity;
    bool completed;
} StreamData;

static StreamData* create_stream_data(int32_t stream_id, int request_id, HttpClient *client) {
    StreamData *data = (StreamData*)calloc(1, sizeof(StreamData));
    data->stream_id = stream_id;
    data->request_id = request_id;
    data->client = client;
    data->response_capacity = 4096;
    data->response_data = (char*)malloc(data->response_capacity);
    data->completed = false;
    return data;
}

static void free_stream_data(StreamData *data) {
    if (data) {
        free(data->response_data);
        free(data);
    }
}

/* nghttp2 callbacks */
static ssize_t send_callback(nghttp2_session *session __attribute__((unused)),
                             const uint8_t *data, size_t length,
                             int flags __attribute__((unused)), void *user_data) {
    HttpClient *client = (HttpClient*)user_data;
    
    /* Simulate network delay for sending data */
    if (client->network_sim->delay_ms > 0) {
        usleep(client->network_sim->delay_ms * 1000);
    }

    if (network_sim_send_packet(client->network_sim, length) == 0) {
        if (client->network_sim->delay_ms > 0) {
            usleep(client->network_sim->delay_ms * 1000);
        }
    }
    
    /* Actually send data */
    int sent = send(client->socket_fd, data, length, 0);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return NGHTTP2_ERR_WOULDBLOCK;
        }
        return NGHTTP2_ERR_CALLBACK_FAILURE;
    }
    return sent;
}

static int on_frame_recv_callback(nghttp2_session *session,
                                   const nghttp2_frame *frame,
                                   void *user_data) {
    HttpClient *client = (HttpClient*)user_data;
    
    switch (frame->hd.type) {
        case NGHTTP2_HEADERS: {
            if (frame->headers.cat == NGHTTP2_HCAT_RESPONSE) {
                StreamData *stream_data = nghttp2_session_get_stream_user_data(session, frame->hd.stream_id);
                if (stream_data && !stream_data->completed) {
                    /* Record first byte time */
                    uint64_t now = get_time_us();
                    metrics_record_state_change(&client->metrics->requests[stream_data->request_id], 
                                                STATE_TRANSFERRING, now);
                }
            }
            break;
        }
        case NGHTTP2_DATA: {
            /* Data frame received */
            break;
        }
    }
    return 0;
}

static int on_data_chunk_recv_callback(nghttp2_session *session,
                                       uint8_t flags __attribute__((unused)),
                                       int32_t stream_id,
                                       const uint8_t *data,
                                       size_t len,
                                       void *user_data __attribute__((unused))) {
    StreamData *stream_data = nghttp2_session_get_stream_user_data(session, stream_id);
    if (!stream_data) {
        return 0;
    }
    
    /* Grow buffer if needed */
    if (stream_data->response_size + len > stream_data->response_capacity) {
        stream_data->response_capacity = (stream_data->response_size + len) * 2;
        stream_data->response_data = realloc(stream_data->response_data, stream_data->response_capacity);
    }
    
    memcpy(stream_data->response_data + stream_data->response_size, data, len);
    stream_data->response_size += len;
    
    return 0;
}

static int on_stream_close_callback(nghttp2_session *session,
                                      int32_t stream_id,
                                      uint32_t error_code __attribute__((unused)),
                                      void *user_data) {
    HttpClient *client = (HttpClient*)user_data;
    StreamData *stream_data = nghttp2_session_get_stream_user_data(session, stream_id);
    
    if (stream_data && !stream_data->completed) {
        stream_data->completed = true;
        
        /* Record completion time */
        uint64_t now = get_time_us();
        metrics_mark_completed(client->metrics, stream_data->request_id, now);
        
        if (client->config->verbose) {
            printf("Stream %d (request %d) completed: received %zu bytes\n", 
                   stream_id, stream_data->request_id, stream_data->response_size);
        }
        
        /* Clean up stream data */
        free_stream_data(stream_data);
        nghttp2_session_set_stream_user_data(session, stream_id, NULL);
    }
    
    return 0;
}

static int http2_client_error_callback(nghttp2_session *session __attribute__((unused)),
                                       const char *msg,
                                       size_t len,
                                       void *user_data __attribute__((unused))) {
    printf("HTTP/2 client error: %.*s\n", (int)len, msg);
    return 0;
}

static void setup_nghttp2_callbacks(nghttp2_session_callbacks *callbacks) {
    nghttp2_session_callbacks_set_send_callback(callbacks, send_callback);
    nghttp2_session_callbacks_set_on_frame_recv_callback(callbacks, on_frame_recv_callback);
    nghttp2_session_callbacks_set_on_data_chunk_recv_callback(callbacks, on_data_chunk_recv_callback);
    nghttp2_session_callbacks_set_on_stream_close_callback(callbacks, on_stream_close_callback);
    nghttp2_session_callbacks_set_error_callback(callbacks, http2_client_error_callback);
}

int http2_multiplex_send_requests(HttpClient *client, ResourceList *resources) {
    int num_requests = client->config->concurrent_requests;
    int resource_count = resource_list_count(resources);
    nghttp2_session *session = NULL;
    nghttp2_session_callbacks *callbacks = NULL;
    
    if (client->config->verbose) {
        printf("\n=== HTTP/2 Multiplexing Mode: %d requests ===\n", num_requests);
    }
    
    /* Connect to server */
    if (http_client_connect(client, client->config->server_host, 
                            client->config->server_port) < 0) {
        fprintf(stderr, "Failed to connect to server\n");
        return -1;
    }
    
    /* Initialize nghttp2 session */
    int rv = nghttp2_session_callbacks_new(&callbacks);
    if (rv != 0) {
        fprintf(stderr, "nghttp2_session_callbacks_new failed: %s\n", nghttp2_strerror(rv));
        http_client_disconnect(client);
        return -1;
    }
    
    setup_nghttp2_callbacks(callbacks);
    
    rv = nghttp2_session_client_new(&session, callbacks, client);
    nghttp2_session_callbacks_del(callbacks);
    
    if (rv != 0) {
        fprintf(stderr, "nghttp2_session_client_new failed: %s\n", nghttp2_strerror(rv));
        http_client_disconnect(client);
        return -1;
    }
    
    client->http2_session = session;

    rv = nghttp2_submit_settings(session, NGHTTP2_FLAG_NONE, NULL, 0);
    if (rv != 0) {
        fprintf(stderr, "nghttp2_submit_settings failed: %s\n", nghttp2_strerror(rv));
        goto cleanup;
    }
    
    /* Send HTTP/2 connection preface and SETTINGS frame */
    rv = nghttp2_session_send(session);
    if (rv != 0) {
        fprintf(stderr, "nghttp2_session_send failed: %s\n", nghttp2_strerror(rv));
        goto cleanup;
    }
    
    /* Submit all requests as separate streams */
    for (int i = 0; i < num_requests; i++) {
        const Resource *res = resource_list_get(resources, i % resource_count);
        if (!res) continue;

        uint64_t send_time = get_time_us();
        metrics_record_state_change(&client->metrics->requests[i], STATE_WAITING, send_time);
        snprintf(client->metrics->requests[i].url, sizeof(client->metrics->requests[i].url),
                 "http://%s:%d%s", client->config->server_host, client->config->server_port, res->path);

        if (network_sim_send_packet(client->network_sim, res->size) == 0) {
            metrics_mark_failed(client->metrics, i, get_time_us());
            continue;
        }
        
        /* Prepare request headers */
        nghttp2_nv hdrs[] = {
            MAKE_NV2(":method", "GET"),
            MAKE_NV2(":scheme", "http"),
            MAKE_NV_CS(":authority", client->config->server_host),
            MAKE_NV_CS(":path", res->path),
            MAKE_NV2("accept", "*/*"),
            MAKE_NV2("user-agent", "HttpSim/2.0")
        };
        
        /* Create stream data with temporary stream ID */
        int32_t temp_stream_id = nghttp2_session_get_next_stream_id(session);
        StreamData *stream_data = create_stream_data(temp_stream_id, i, client);
        
        /* Submit request - returns actual stream ID (positive) on success, negative on error */
        int32_t stream_id = nghttp2_submit_request(session, NULL, hdrs, sizeof(hdrs)/sizeof(hdrs[0]), 
                                    NULL, stream_data);
        if (stream_id < 0) {
            fprintf(stderr, "nghttp2_submit_request failed: error=%d, msg=%s\n", stream_id, nghttp2_strerror(stream_id));
            free_stream_data(stream_data);
            metrics_mark_failed(client->metrics, i, get_time_us());
            continue;
        }
        
        /* Update stream data with actual stream ID from nghttp2 */
        stream_data->stream_id = stream_id;
        
        /* Store stream ID in request */
        client->metrics->requests[i].stream_id = stream_id;
        
        if (client->config->verbose) {
            printf("Request %d submitted on stream %d: %s\n", i, stream_id, res->path);
        }
    }
    
    /* Send all submitted requests */
    rv = nghttp2_session_send(session);
    if (rv != 0) {
        fprintf(stderr, "nghttp2_session_send failed: %s\n", nghttp2_strerror(rv));
        goto cleanup;
    }
    if (client->config->verbose) {
        printf("HTTP/2 submitted request frames flushed\n");
    }
    
    /* Event loop: receive responses */
    fd_set read_fds, write_fds;
    struct timeval timeout;
    uint64_t start_time = get_time_us();
    uint64_t timeout_us = (uint64_t)client->config->timeout_seconds * MICROSECONDS_PER_SECOND;
    
    while (1) {
        if (nghttp2_session_want_write(session)) {
            rv = nghttp2_session_send(session);
            if (rv != 0) {
                fprintf(stderr, "nghttp2_session_send failed: %s\n", nghttp2_strerror(rv));
                break;
            }
        }

        /* Check for timeout */
        uint64_t elapsed = get_time_us() - start_time;
        if (elapsed > timeout_us) {
            if (client->config->verbose) {
                printf("Timeout reached\n");
            }
            break;
        }
        
        /* Check if all requests completed */
        bool all_completed = true;
        for (int i = 0; i < num_requests; i++) {
            if (client->metrics->requests[i].state != STATE_COMPLETED &&
                client->metrics->requests[i].state != STATE_FAILED) {
                all_completed = false;
                break;
            }
        }
        if (all_completed) {
            break;
        }
        
        /* Set up select for both read and write */
        FD_ZERO(&read_fds);
        FD_ZERO(&write_fds);
        
        FD_SET(client->socket_fd, &read_fds);
        if (nghttp2_session_want_write(session)) {
            FD_SET(client->socket_fd, &write_fds);
        }
        
        timeout.tv_sec = 0;
        timeout.tv_usec = 100000; /* 100ms timeout for select */
        
        int nfds = select(client->socket_fd + 1, &read_fds, &write_fds, NULL, &timeout);
        
        if (nfds < 0) {
            perror("select failed");
            break;
        }

        if (nfds == 0) {
            continue;
        }
        
        /* Send pending data if socket is writable */
        if (FD_ISSET(client->socket_fd, &write_fds)) {
            rv = nghttp2_session_send(session);
            if (rv != 0) {
                fprintf(stderr, "nghttp2_session_send failed: %s\n", nghttp2_strerror(rv));
                break;
            }
        }
        
        if (nghttp2_session_want_write(session)) {
            rv = nghttp2_session_send(session);
            if (rv != 0) {
                fprintf(stderr, "nghttp2_session_send failed: %s\n", nghttp2_strerror(rv));
                break;
            }
        }
        
        /* Receive data if socket is readable */
        if (FD_ISSET(client->socket_fd, &read_fds)) {
            char buffer[4096];
            int received = recv(client->socket_fd, buffer, sizeof(buffer), 0);
            
            if (received < 0) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    perror("recv failed");
                    break;
                }
            } else if (received == 0) {
                /* Connection closed */
                break;
            } else {
                /* Simulate network delay for received data */
                if (client->network_sim->delay_ms > 0) {
                    usleep(client->network_sim->delay_ms * 1000);
                }

                if (network_sim_send_packet(client->network_sim, (size_t)received) == 0) {
                    if (client->network_sim->delay_ms > 0) {
                        usleep(client->network_sim->delay_ms * 1000);
                    }
                }
                
                /* Feed data to nghttp2 */
                rv = nghttp2_session_mem_recv(session, (uint8_t*)buffer, received);
                if (rv < 0) {
                    fprintf(stderr, "nghttp2_session_mem_recv failed: %s\n", nghttp2_strerror(rv));
                    break;
                }
            }
        }
    }
    
cleanup:
    for (int i = 0; i < num_requests; i++) {
        if (client->metrics->requests[i].state != STATE_COMPLETED &&
            client->metrics->requests[i].state != STATE_FAILED) {
            metrics_mark_failed(client->metrics, i, get_time_us());
        }
    }

    nghttp2_session_del(session);
    client->http2_session = NULL;
    http_client_disconnect(client);
    
    return 0;
}
