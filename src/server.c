#include "common.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <sys/stat.h>
#include <fcntl.h>

/* HTTP/2 Server using nghttp2 */
#ifdef ENABLE_HTTP2
#include <nghttp2/nghttp2.h>

/* Helper macro for creating nghttp2_nv entries */
#define MAKE_NV2(NAME, VALUE) \
    { (uint8_t*)(NAME), (uint8_t*)(VALUE), sizeof(NAME)-1, sizeof(VALUE)-1, 0 }

#define MAKE_NV_CS(NAME, VALUE) \
    { (uint8_t*)(NAME), (uint8_t*)(VALUE), sizeof(NAME)-1, strlen(VALUE), 0 }

#endif /* ENABLE_HTTP2 */
#define BUFFER_SIZE 8192
#define MAX_RESOURCES 10
#define SERVER_BACKLOG 128

static int server_running = 1;

static int is_http2_preface(int client_fd) {
    char preface[24];
    int received = recv(client_fd, preface, sizeof(preface), MSG_PEEK);
    if (received < (int)sizeof(preface)) {
        return 0;
    }
    return memcmp(preface, "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", sizeof(preface)) == 0;
}

/* Resource storage */
typedef struct {
    char path[256];
    char content_type[64];
    char *data;
    size_t size;
} ServerResource;

static ServerResource resources[MAX_RESOURCES];
static int resource_count = 0;

void signal_handler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        printf("\nShutting down server...\n");
        server_running = 0;
    }
}

/* Initialize server resources with sample data */
void init_resources(void) {
    const char *text_content = 
        "This is a sample text file for HTTP simulation testing.\n"
        "It contains multiple lines of text to simulate\n"
        "a realistic file transfer scenario for performance testing.\n"
        "HTTP/1.1 and HTTP/2 protocols can be compared using this data.\n";
    
    resource_count = 5;
    
    /* Resource 1: test1.txt */
    strcpy(resources[0].path, "/test1.txt");
    strcpy(resources[0].content_type, "text/plain");
    resources[0].size = strlen(text_content);
    resources[0].data = malloc(resources[0].size + 1);
    strcpy(resources[0].data, text_content);
    
    /* Resource 2: test1.jpg (simulated) */
    strcpy(resources[1].path, "/test1.jpg");
    strcpy(resources[1].content_type, "image/jpeg");
    resources[1].size = 10240; /* 10KB simulated */
    resources[1].data = malloc(resources[1].size);
    memset(resources[1].data, 0xFF, resources[1].size); /* Fill with dummy JPEG data */
    
    /* Resource 3: style.css */
    strcpy(resources[2].path, "/style.css");
    strcpy(resources[2].content_type, "text/css");
    const char *css_content = 
        "body { font-family: Arial, sans-serif; margin: 0; padding: 20px; }\n"
        "h1 { color: #333; }\n"
        ".container { max-width: 1200px; margin: 0 auto; }\n";
    resources[2].size = strlen(css_content);
    resources[2].data = malloc(resources[2].size + 1);
    strcpy(resources[2].data, css_content);
    
    /* Resource 4: script.js */
    strcpy(resources[3].path, "/script.js");
    strcpy(resources[3].content_type, "application/javascript");
    const char *js_content = 
        "function init() {\n"
        "    console.log('Application initialized');\n"
        "    return true;\n"
        "}\n"
        "document.addEventListener('DOMContentLoaded', init);\n";
    resources[3].size = strlen(js_content);
    resources[3].data = malloc(resources[3].size + 1);
    strcpy(resources[3].data, js_content);
    
    /* Resource 5: index.html */
    strcpy(resources[4].path, "/index.html");
    strcpy(resources[4].content_type, "text/html");
    const char *html_content = 
        "<!DOCTYPE html>\n"
        "<html>\n"
        "<head><title>Test Page</title></head>\n"
        "<body><h1>HTTP Simulation Test</h1></body>\n"
        "</html>\n";
    resources[4].size = strlen(html_content);
    resources[4].data = malloc(resources[4].size + 1);
    strcpy(resources[4].data, html_content);
}

/* Find resource by path */
ServerResource* find_resource(const char *path) {
    for (int i = 0; i < resource_count; i++) {
        if (strcmp(resources[i].path, path) == 0) {
            return &resources[i];
        }
    }
    return NULL;
}

/* Send HTTP/1.1 response */
void send_http1_response(int client_fd, int status_code, const char *content_type,
                         const char *data, size_t data_len) {
    char response[4096];
    const char *status_text;
    
    switch (status_code) {
        case 200: status_text = "OK"; break;
        case 404: status_text = "Not Found"; break;
        case 500: status_text = "Internal Server Error"; break;
        default: status_text = "Unknown"; break;
    }
    
    int header_len = snprintf(response, sizeof(response),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: keep-alive\r\n"
        "\r\n",
        status_code, status_text, content_type, data_len);
    
    send(client_fd, response, header_len, 0);
    if (data && data_len > 0) {
        send(client_fd, data, data_len, 0);
    }
}

/* Handle HTTP/1.1 client connection */
void handle_http1_client(int client_fd) {
    char buffer[BUFFER_SIZE];
    char method[16], path[256], version[16];
    int buffer_len = 0;
    
    while (server_running) {
        /* Receive data (append to existing buffer if any) */
        int received = recv(client_fd, buffer + buffer_len, sizeof(buffer) - buffer_len - 1, 0);
        if (received <= 0) {
            break; /* Connection closed or error */
        }
        buffer_len += received;
        buffer[buffer_len] = '\0';
        
        /* Process all complete HTTP requests in buffer */
        char *ptr = buffer;
        while (ptr < buffer + buffer_len) {
            char *request_start = ptr;
            
            /* Look for end of request (double CRLF) */
            char *request_end = strstr(ptr, "\r\n\r\n");
            if (!request_end) {
                /* Incomplete request, need more data */
                break;
            }
            
            /* Parse request line */
            if (sscanf(ptr, "%15s %255s %15s", method, path, version) != 3) {
                /* Invalid request, skip */
                ptr = request_end + 4;
                continue;
            }
            
            printf("HTTP/1.1 Request: %s %s\n", method, path);
            
            /* Find requested resource */
            ServerResource *resource = find_resource(path);
            
            if (resource) {
                send_http1_response(client_fd, 200, resource->content_type,
                                   resource->data, resource->size);
                printf("  -> 200 OK, %zu bytes\n", resource->size);
            } else {
                const char *not_found = "Resource not found";
                send_http1_response(client_fd, 404, "text/plain",
                                   not_found, strlen(not_found));
                printf("  -> 404 Not Found\n");
            }
            
            /* Move to next request */
            ptr = request_end + 4;
            
            /* Check for Connection: close in this request */
            char *conn_header = strstr(request_start, "Connection: close");
            if (conn_header && conn_header < request_end) {
                return; /* Close connection */
            }
        }
        
        /* Shift remaining incomplete data to beginning of buffer */
        int remaining = buffer + buffer_len - ptr;
        if (remaining > 0 && ptr != buffer) {
            memmove(buffer, ptr, remaining);
            buffer_len = remaining;
            buffer[buffer_len] = '\0';
        } else if (remaining == 0) {
            buffer_len = 0;
        }
    }
}

/* HTTP/2 Server using nghttp2 */
#ifdef ENABLE_HTTP2
#include <nghttp2/nghttp2.h>

typedef struct {
    int client_fd;
    nghttp2_session *session;
} Http2Context;

/* Per-stream request data */
typedef struct {
    const char *data;
    size_t len;
    size_t sent;
} ResponseData;

typedef struct {
    int32_t stream_id;
    char path[256];
    int path_set;
    ResponseData *response_data;
} StreamRequestData;

static ssize_t http2_send_callback(nghttp2_session *session,
                                    const uint8_t *data, size_t length,
                                    int flags, void *user_data) {
    Http2Context *ctx = (Http2Context*)user_data;
    ssize_t sent = send(ctx->client_fd, data, length, 0);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return NGHTTP2_ERR_WOULDBLOCK;
        }
        return NGHTTP2_ERR_CALLBACK_FAILURE;
    }
    return sent;
}

static ssize_t http2_data_source_read_callback(nghttp2_session *session,
                                               int32_t stream_id,
                                               uint8_t *buf,
                                               size_t length,
                                               uint32_t *data_flags,
                                               nghttp2_data_source *source,
                                               void *user_data) {
    ResponseData *resp_data = (ResponseData*)source->ptr;
    if (!resp_data || resp_data->sent >= resp_data->len) {
        *data_flags = NGHTTP2_DATA_FLAG_EOF;
        return 0;
    }

    size_t remaining = resp_data->len - resp_data->sent;
    size_t to_copy = remaining < length ? remaining : length;
    memcpy(buf, resp_data->data + resp_data->sent, to_copy);
    resp_data->sent += to_copy;

    if (resp_data->sent >= resp_data->len) {
        *data_flags = NGHTTP2_DATA_FLAG_EOF;
    }

    return (ssize_t)to_copy;
}

static int http2_error_callback(nghttp2_session *session,
                                const char *msg,
                                size_t len,
                                void *user_data) {
    printf("HTTP/2 error: %.*s\n", (int)len, msg);
    return 0;
}

static int http2_on_invalid_frame_recv_callback(nghttp2_session *session,
                                                const nghttp2_frame *frame,
                                                int lib_error_code,
                                                void *user_data) {
    printf("HTTP/2 invalid frame: type=%d, stream_id=%d, error=%s\n",
           frame->hd.type, frame->hd.stream_id, nghttp2_strerror(lib_error_code));
    return 0;
}

static int http2_on_header_callback(nghttp2_session *session,
                                     const nghttp2_frame *frame,
                                     const uint8_t *name, size_t namelen,
                                     const uint8_t *value, size_t valuelen,
                                     void *user_data) {
    (void)user_data;
    printf("HTTP/2: on_header called: %.*s: %.*s\n", (int)namelen, name, (int)valuelen, value);
    if (frame->hd.type == NGHTTP2_HEADERS &&
        frame->headers.cat == NGHTTP2_HCAT_REQUEST) {
        /* Parse :path header */
        if (namelen == 5 && memcmp(name, ":path", 5) == 0) {
            StreamRequestData *stream_data = nghttp2_session_get_stream_user_data(session, frame->hd.stream_id);
            if (stream_data) {
                size_t path_len = valuelen < 255 ? valuelen : 255;
                memcpy(stream_data->path, value, path_len);
                stream_data->path[path_len] = '\0';
                stream_data->path_set = 1;
            }
        }
    }
    return 0;
}

static int http2_on_begin_headers_callback(nghttp2_session *session,
                                              const nghttp2_frame *frame,
                                              void *user_data) {
    (void)user_data;
    printf("HTTP/2: on_begin_headers called, cat=%d\n", frame->headers.cat);
    if (frame->headers.cat == NGHTTP2_HCAT_REQUEST) {
        /* Allocate stream data for this request */
        StreamRequestData *stream_data = calloc(1, sizeof(StreamRequestData));
        stream_data->stream_id = frame->hd.stream_id;
        stream_data->path_set = 0;
        nghttp2_session_set_stream_user_data(session, frame->hd.stream_id, stream_data);
    }
    return 0;
}

static int http2_on_frame_recv_callback(nghttp2_session *session,
                                         const nghttp2_frame *frame,
                                         void *user_data) {
    (void)user_data;
    
    printf("HTTP/2: on_frame_recv called, type=%d, stream_id=%d\n", 
           frame->hd.type, frame->hd.stream_id);
    
    /* Handle HEADERS frame (request) */
    if (frame->hd.type == NGHTTP2_HEADERS &&
        frame->headers.cat == NGHTTP2_HCAT_REQUEST) {
        
        int32_t stream_id = frame->hd.stream_id;
        
        /* Get path from stream data */
        StreamRequestData *stream_data = nghttp2_session_get_stream_user_data(session, stream_id);
        const char *path = "/test1.txt"; /* Default fallback */
        if (stream_data && stream_data->path_set) {
            path = stream_data->path;
        }
        
        printf("HTTP/2 Request on stream %d: %s\n", stream_id, path);
        
        ServerResource *resource = find_resource(path);
        
        /* Prepare response headers */
        const char *status = resource ? "200" : "404";
        const char *content_type = resource ? resource->content_type : "text/plain";
        nghttp2_nv hdrs[] = {
            MAKE_NV_CS(":status", status),
            MAKE_NV_CS("content-type", content_type)
        };
        nghttp2_data_provider data_provider;
        ResponseData *resp_data = calloc(1, sizeof(ResponseData));
        
        if (resource) {
            resp_data->data = resource->data;
            resp_data->len = resource->size;
            data_provider.source.ptr = resp_data;
            data_provider.read_callback = http2_data_source_read_callback;
            if (stream_data) {
                stream_data->response_data = resp_data;
            }
            nghttp2_submit_response(session, stream_id, hdrs, 2, &data_provider);
            printf("  -> 200 OK, %zu bytes\n", resource->size);
        } else {
            const char *not_found = "Not Found";
            resp_data->data = not_found;
            resp_data->len = strlen(not_found);
            data_provider.source.ptr = resp_data;
            data_provider.read_callback = http2_data_source_read_callback;
            if (stream_data) {
                stream_data->response_data = resp_data;
            }
            nghttp2_submit_response(session, stream_id, hdrs, 2, &data_provider);
            printf("  -> 404 Not Found\n");
        }
    }
    
    return 0;
}

static int http2_on_stream_close_callback(nghttp2_session *session,
                                          int32_t stream_id,
                                          uint32_t error_code,
                                          void *user_data) {
    StreamRequestData *stream_data = nghttp2_session_get_stream_user_data(session, stream_id);
    if (stream_data) {
        free(stream_data->response_data);
        free(stream_data);
        nghttp2_session_set_stream_user_data(session, stream_id, NULL);
    }
    return 0;
}

void handle_http2_client(int client_fd) {
    Http2Context ctx;
    ctx.client_fd = client_fd;
    
    printf("HTTP/2 handler started for client_fd=%d\n", client_fd);
    
    nghttp2_session_callbacks *callbacks;
    nghttp2_session_callbacks_new(&callbacks);
    nghttp2_session_callbacks_set_send_callback(callbacks, http2_send_callback);
    nghttp2_session_callbacks_set_on_frame_recv_callback(callbacks, http2_on_frame_recv_callback);
    nghttp2_session_callbacks_set_on_header_callback(callbacks, http2_on_header_callback);
    nghttp2_session_callbacks_set_on_begin_headers_callback(callbacks, http2_on_begin_headers_callback);
    nghttp2_session_callbacks_set_on_stream_close_callback(callbacks, http2_on_stream_close_callback);
    nghttp2_session_callbacks_set_error_callback(callbacks, http2_error_callback);
    nghttp2_session_callbacks_set_on_invalid_frame_recv_callback(callbacks, http2_on_invalid_frame_recv_callback);
    
    nghttp2_session_server_new(&ctx.session, callbacks, &ctx);
    nghttp2_session_callbacks_del(callbacks);

    int rv = nghttp2_submit_settings(ctx.session, NGHTTP2_FLAG_NONE, NULL, 0);
    if (rv != 0) {
        printf("HTTP/2: nghttp2_submit_settings error: %s\n", nghttp2_strerror(rv));
        nghttp2_session_del(ctx.session);
        return;
    }
    
    /* nghttp2 will automatically send SETTINGS when client preface is received */
    
    char buffer[4096];
    int idle_count = 0;
    while (server_running && idle_count < 30) {
        if (nghttp2_session_want_write(ctx.session)) {
            int rv = nghttp2_session_send(ctx.session);
            if (rv != 0) {
                printf("HTTP/2: nghttp2_session_send error: %s\n", nghttp2_strerror(rv));
                break;
            }
        }

        fd_set read_fds, write_fds;
        FD_ZERO(&read_fds);
        FD_ZERO(&write_fds);

        FD_SET(client_fd, &read_fds);
        if (nghttp2_session_want_write(ctx.session)) {
            FD_SET(client_fd, &write_fds);
        }

        struct timeval timeout;
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        int ready = select(client_fd + 1, &read_fds, &write_fds, NULL, &timeout);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("HTTP/2 select failed");
            break;
        }

        if (ready == 0) {
            idle_count++;
            continue;
        }

        idle_count = 0;

        if (FD_ISSET(client_fd, &read_fds)) {
            int received = recv(client_fd, buffer, sizeof(buffer), 0);
            printf("HTTP/2: recv returned %d\n", received);
            if (received <= 0) {
                break;
            }
            
            ssize_t rv = nghttp2_session_mem_recv(ctx.session, (uint8_t*)buffer, received);
            printf("HTTP/2: nghttp2_session_mem_recv consumed %zd bytes\n", rv);
            if (rv < 0) {
                printf("HTTP/2: nghttp2_session_mem_recv error: %s\n", nghttp2_strerror(rv));
                break;
            }

            rv = nghttp2_session_send(ctx.session);
            if (rv != 0) {
                printf("HTTP/2: nghttp2_session_send error: %s\n", nghttp2_strerror(rv));
                break;
            }
        }

        if (FD_ISSET(client_fd, &write_fds)) {
            int rv = nghttp2_session_send(ctx.session);
            if (rv != 0) {
                printf("HTTP/2: nghttp2_session_send error: %s\n", nghttp2_strerror(rv));
                break;
            }
        }
    }
    
    printf("HTTP/2 handler exiting\n");
    nghttp2_session_del(ctx.session);
}
#endif /* ENABLE_HTTP2 */

int main(int argc, char *argv[]) {
    int port = DEFAULT_SERVER_PORT;
    int enable_http2 __attribute__((unused)) = 0;
    
    /* Parse arguments */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            port = atoi(argv[i + 1]);
        } else if (strcmp(argv[i], "--http2") == 0) {
            enable_http2 = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("HTTP/1.1与HTTP/2并发传输性能仿真平台 - 服务器\n");
            printf("用法: %s [选项]\n", argv[0]);
            printf("选项:\n");
            printf("  -p <port>    监听端口 (默认: %d)\n", DEFAULT_SERVER_PORT);
            printf("  --http2      启用HTTP/2支持\n");
            printf("  -h, --help   显示帮助\n");
            return 0;
        }
    }
    
    /* Setup signal handlers */
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    signal(SIGPIPE, SIG_IGN);
    
    /* Initialize resources */
    init_resources();
    printf("已加载 %d 个资源文件\n", resource_count);
    
    /* Create server socket */
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Socket creation failed");
        return 1;
    }
    
    /* Allow socket reuse */
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    /* Bind address */
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);
    
    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        close(server_fd);
        return 1;
    }
    
    /* Listen */
    if (listen(server_fd, SERVER_BACKLOG) < 0) {
        perror("Listen failed");
        close(server_fd);
        return 1;
    }
    
    printf("\n========================================\n");
    printf("HTTP/1.1与HTTP/2性能仿真服务器已启动\n");
    printf("监听端口: %d\n", port);
    printf("可用资源:\n");
    for (int i = 0; i < resource_count; i++) {
        printf("  %s (%zu bytes)\n", resources[i].path, resources[i].size);
    }
    printf("========================================\n");
    printf("按 Ctrl+C 停止服务器\n\n");
    
    /* Accept connections */
    while (server_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        /* Use select to check if server socket is readable, with timeout to check server_running */
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);
        
        struct timeval timeout;
        timeout.tv_sec = 1;  /* 1 second timeout */
        timeout.tv_usec = 0;
        
        int ready = select(server_fd + 1, &read_fds, NULL, NULL, &timeout);
        if (ready < 0) {
            if (errno == EINTR) continue;  /* Interrupted by signal */
            perror("Select failed");
            break;
        }
        if (ready == 0) continue;  /* Timeout, loop to check server_running */
        
        if (!FD_ISSET(server_fd, &read_fds)) continue;
        
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (server_running) {
                perror("Accept failed");
            }
            continue;
        }
        
        /* Set client socket timeout */
        struct timeval tv;
        tv.tv_sec = 30;
        tv.tv_usec = 0;
        setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(client_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        
        printf("客户端连接: %s:%d\n",
               inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
        
#ifdef ENABLE_HTTP2
        /* Handle client based on detected protocol */
        if (is_http2_preface(client_fd)) {
            handle_http2_client(client_fd);
        } else {
            handle_http1_client(client_fd);
        }
#else
        handle_http1_client(client_fd);
#endif
        
        close(client_fd);
        printf("客户端断开连接\n");
    }
    
    /* Cleanup */
    close(server_fd);
    for (int i = 0; i < resource_count; i++) {
        free(resources[i].data);
    }
    
    printf("服务器已停止\n");
    return 0;
}
