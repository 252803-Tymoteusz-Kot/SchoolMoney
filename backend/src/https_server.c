/**
 * @file https_server.c
 * @brief Core of the SchoolMoney multi-threaded HTTPS server (io_uring + OpenSSL).
 *
 * This translation unit implements the from-scratch HTTPS server that fronts the
 * SchoolMoney backend. It combines Linux io_uring for fully
 * asynchronous socket I/O with OpenSSL for TLS 1.3, driving the TLS state machine
 * over a pair of in-memory BIOs: a read BIO fed with ciphertext received from the
 * socket, and a write BIO drained into ciphertext to be sent back.
 *
 * Threading model:
 *  - One or more @ref worker_thread instances, each pinned to a CPU core, own a
 *    private io_uring, a listening socket (SO_REUSEPORT), an SSL_CTX and a set of
 *    per-connection @ref client_session objects. Each worker runs a completion loop
 *    that advances every connection through the @ref ring_task_type state machine
 *    (accept -> TLS handshake -> receive request -> dispatch -> send response /
 *    stream static file -> close).
 *  - A single @ref monitoring_thread bootstraps the first worker and elastically
 *    spawns additional workers as the connected-user count grows.
 *  - A single @ref cli_thread provides an interactive "status"/"quit" console.
 *  - A single @ref http_redirect_thread listens on the plain-HTTP port and answers
 *    every request with a 308 redirect to the HTTPS URL.
 *
 * HTTP requests are matched against endpoints registered with
 * https_ipv4_server_add_endpoint(); unmatched paths fall back to serving static
 * files from the frontend build directory (with an SPA index.html fallback).
 *
 * @see https_server.h for the public API (https_ipv4_server_start,
 *      https_ipv4_server_add_endpoint).
 */
#define _GNU_SOURCE

#include <arpa/inet.h>
#include <liburing.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <fcntl.h>
#include <time.h>
#include <stdio.h>
#include <errno.h>
#include <malloc.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/bio.h>

#include "https_server.h"

/** @brief Default TLS listening port, used when SCHOOLMONEY_SERVER_PORT is unset or invalid. */
static constexpr in_port_t HTTPS_DEFAULT_PORT = 443;
/** @brief Size in bytes of the CLI command input buffer. */
static constexpr u_int8_t CLI_BUFF_SIZE = 254;
/** @brief Capacity (4 MiB) of each per-session network and application buffer; bounds the largest request/response chunk. */
static constexpr size_t C_BUFF_SIZE = 4 * 1024 * 1024;

/**
 * @brief Reads the current Resident Set Size (RSS) in kilobytes from /proc/self/statm.
 *
 * Unlike getrusage's ru_maxrss (which only reports the lifetime peak and never decreases),
 * this function queries the actual physical pages currently resident in memory.
 */
static long get_current_rss_kb(void) {
        FILE *f = fopen("/proc/self/statm", "r");
        if (!f) return 0;
        long total_pages = 0, rss_pages = 0;
        if (fscanf(f, "%ld %ld", &total_pages, &rss_pages) == 2) {
                fclose(f);
                long page_size = sysconf(_SC_PAGESIZE);
                return (rss_pages * page_size) / 1024;
        }
        fclose(f);
        return 0;
}

/**
 * @brief A single registered HTTP route: a path pattern and its handler callback.
 */
struct endpoint {
        /** Path pattern to match; supports '{param}' segments and '*' wildcards. */
        char path[256];
        /** Handler invoked on a match: fills @p res from @p req and returns 0 on success. */
        int (*handle)(const struct http_request *req, struct http_response *res);
};

/** @brief Global table of routes registered via https_ipv4_server_add_endpoint(). */
static struct endpoint srv_endpoints[64];
/** @brief Number of populated entries in @ref srv_endpoints. */
static size_t endpoints_count = 0;

/**
 * @brief Lifecycle state of a managed server thread.
 */
enum thread_state : u_int8_t {
        /** Thread wrapper allocated but no OS thread created yet. */
        THREAD_NOT_INITIALIZED,
        /** pthread_create() issued; thread has not yet entered its run loop. */
        THREAD_STARTING,
        /** Thread has entered and is executing its main loop. */
        THREAD_RUNNING,
        /** Thread has been asked to wind down. */
        THREAD_STOPPING
};

/**
 * @brief Common bookkeeping embedded in every server-thread wrapper struct.
 */
struct thread_description {
        /** Current lifecycle state, updated atomically by the owning thread. */
        _Atomic(enum thread_state) state;
        /** POSIX thread id, valid once the thread has been created. */
        pthread_t t_id;
        /** Index of the CPU core this thread is pinned to. */
        _Atomic(uint8_t) core_aff_num;
};

/**
 * @brief State for the interactive command-line (status/quit) thread.
 */
struct cli_thread {   
        /** Thread lifecycle bookkeeping. */
        struct thread_description tdd;
        /** Back-pointer to the owning server. */
        struct https_server *srv;
};

/**
 * @brief State for the thread that bootstraps and elastically scales worker threads.
 */
struct monitoring_thread {   
        /** Thread lifecycle bookkeeping. */
        struct thread_description tdd;
        /** Back-pointer to the owning server. */
        struct https_server *srv;
        /** Number of CPU cores currently in use by workers. */
        uint16_t cores_used;
        /** Number of online CPU cores available for worker affinity. */
        uint16_t cores_avail;
};

/**
 * @brief State for the plain-HTTP listener that 308-redirects clients to HTTPS.
 */
struct http_redirect_thread {
        /** Thread lifecycle bookkeeping. */
        struct thread_description tdd;
        /** Shared server running flag; the accept loop exits when it becomes false. */
        _Atomic(bool) *srv_running;
        /** Address/port to listen on for plain HTTP. */
        struct sockaddr_in isa;
        /** HTTPS port used when building the redirect Location URL. */
        in_port_t https_port;
};

/**
 * @brief Per-core worker: owns an io_uring, listening socket, SSL_CTX and connection table.
 */
struct worker_thread {
        /** Thread lifecycle bookkeeping (state, id, core affinity). */
        struct thread_description tdd;
        /** Shared server running flag; the completion loop exits when it becomes false. */
        _Atomic(bool) *srv_running;
        /** Pointer to the shared server listen address to bind to. */
        struct sockaddr_in *srv_isa;
        /** Listening socket file descriptor owned by this worker. */
        int32_t l_sck;
        /** io_uring registered fixed-file table of client socket slots (-1 means free). */
        int32_t *c_scks;
        /** Number of slots in @ref c_scks and the io_uring queue depth. */
        u_int32_t c_managed;
        /** This worker's private io_uring instance. */
        struct io_uring ring;
        /** TLS 1.3 server context (certificate/key) shared by this worker's sessions. */
        SSL_CTX *ssl_ctx;
        /** Total ciphertext bytes received, for status reporting. */
        _Atomic(uint64_t) bytes_recvd;
        /** Total ciphertext bytes sent, for status reporting. */
        _Atomic(uint64_t) bytes_sent;
        /** Current number of connected clients on this worker. */
        _Atomic(uint32_t) connected_users;
};

/**
 * @brief Top-level server object owning the address, running flag and all thread wrappers.
 */
struct https_server {
        /** Global running flag; clearing it signals all threads to shut down. */
        _Atomic(bool) running;
        /** IPv4 address/port the HTTPS workers bind to. */
        struct sockaddr_in isa;
        /** The interactive CLI thread. */
        struct cli_thread *cli_thrd;
        /** The worker-scaling monitoring thread. */
        struct monitoring_thread *mon_thrd;
        /** The HTTP->HTTPS redirect thread. */
        struct http_redirect_thread *redir_thrd;
        /** Array of worker threads (length up to @ref worker_thrds_capacity). */
        struct worker_thread *worker_thrds;
        /** Maximum number of workers that may be spawned. */
        _Atomic(uint8_t) worker_thrds_capacity;
        /** Number of workers currently started. */
        _Atomic(uint32_t) worker_thrds_size;
};

/**
 * @brief Kind of io_uring operation a completion refers to; drives the per-connection state machine.
 */
enum ring_task_type : u_int8_t {
        /** Multishot accept of a new incoming connection. */
        TASK_CONN_ACCEPT,
        /** Receiving TLS handshake ciphertext from the client. */
        TASK_TLS_HANDSHAKE_RECV,
        /** Sending TLS handshake ciphertext to the client. */
        TASK_TLS_HANDSHAKE_SEND,
        /** Receiving encrypted application (HTTP request) data. */
        TASK_APP_RECV,
        /** Sending an encrypted in-memory application (HTTP response) buffer. */
        TASK_APP_SEND,
        /** Sending the next chunk of a streamed static file. */
        TASK_FILE_CHUNK_SEND,
        /** Closing the connection and releasing its session. */
        TASK_CONN_CLOSE
};

/**
 * @brief Per-connection state: TLS engine, memory BIOs, I/O buffers and static-file streaming progress.
 */
struct client_session {
        /** io_uring fixed-file index of this connection's socket. */
        int32_t fixed_sck_idx;
        /** Peer address, captured at accept time for logging. */
        struct sockaddr_in isa;
        
        /** OpenSSL connection object for this client. */
        SSL *ssl;
        /** Memory read BIO: ciphertext received from the socket is written here for SSL_read. */
        BIO *rbio;
        /** Memory write BIO: ciphertext produced by SSL_write is read from here to send. */
        BIO *wbio;
        /** True once the TLS handshake has completed. */
        bool handshake_done;
        
        /** Network buffer holding ciphertext for the current recv/send. */
        uint8_t net_buff[C_BUFF_SIZE];
        /** Application buffer holding the decrypted request / encoded response plaintext. */
        uint8_t app_buff[C_BUFF_SIZE];
        /** Number of valid bytes currently in @ref app_buff. */
        size_t app_buff_len;
        /** Total expected request size (headers + Content-Length body); 0 until known. */
        size_t req_expected_len;
        
        /** Number of valid bytes currently in @ref net_buff. */
        size_t net_buff_len;
        /** Offset of the next unsent byte within @ref net_buff. */
        size_t net_buff_offset;
        
        /** Open handle to the static file being streamed, or NULL. */
        FILE *static_file;
        /** Total size in bytes of @ref static_file. */
        size_t file_bytes_total;
        /** Number of file bytes already handed to the TLS engine. */
        size_t file_bytes_sent;
        
        /** Reserved: intended number of bytes to send. */
        size_t bytes_to_send;
};

/**
 * @brief io_uring completion user-data: ties an operation to its task type and session.
 */
struct request_context {
        /** Which stage of the connection state machine this operation belongs to. */
        enum ring_task_type type;
        /** The client session this operation acts on (NULL for the initial accept). */
        struct client_session *c_s;
};

int_fast8_t https_ipv4_server_add_endpoint(const char * const endpoint, int (*handle)(const struct http_request *req, struct http_response *res)) {
        strncpy(srv_endpoints[endpoints_count].path, endpoint, 255);
        srv_endpoints[endpoints_count].handle = handle;
        endpoints_count++;
        return 0;
}

/**
 * @brief Append a single human-readable line to the ./server.log request/response log.
 *
 * Opens (or creates) "server.log" in append mode, writes a timestamped entry, and
 * closes it. CR/LF characters in @p data are replaced with spaces so each event stays
 * on one line; empty payloads are logged as "(empty / keep-alive)".
 *
 * @param info  Short event tag, e.g. "REQUEST" or "RESPONSE".
 * @param isa   Peer address formatted as "ip:port"; may be NULL (logged as "unknown").
 * @param data  Payload/summary text to log; may be NULL or empty.
 * @param in    Direction flag: true logs "<--" (inbound), false logs "-->" (outbound).
 */
static void log_conn(const char *info, struct sockaddr_in *isa, const char *data, bool in) {
        FILE *f = fopen("server.log", "a");
        if (!f) return;
        
        time_t now = time(nullptr);
        struct tm *t = localtime(&now);
        const char *arrow = in ? "<--" : "-->";

        char safe_data[256] = {0};
        if (data && strlen(data) > 0) {
                strncpy(safe_data, data, sizeof(safe_data) - 1);
                for (int i = 0; safe_data[i]; i++) {
                        if (safe_data[i] == '\r' || safe_data[i] == '\n') safe_data[i] = ' ';
                }
        } else {
                strcpy(safe_data, "(empty / keep-alive)");
        }

        char ip[INET_ADDRSTRLEN] = "unknown";
        int port = 0;
        if (isa) {
                inet_ntop(AF_INET, &isa->sin_addr, ip, sizeof(ip));
                port = ntohs(isa->sin_port);
        }

        /* e.g.  2026-06-30 12:00:00  REQUEST  <-- 1.2.3.4:5678  GET /api/v1/me HTTP/1.1 ... */
        fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  %-8s %s %s:%-5d  %s\n",
                t->tm_year+1900, t->tm_mon+1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec,
                info, arrow, ip, port, safe_data);
        fclose(f);
}

/**
 * @brief Drain pending outbound TLS ciphertext from the write BIO into the session net buffer.
 *
 * Reads up to C_BUFF_SIZE bytes of ready-to-send ciphertext from @p c_s->wbio into
 * @p c_s->net_buff and resets the send offset. If nothing is pending, the buffer
 * length and offset are set to zero.
 *
 * @param c_s  Client session whose write BIO is drained into net_buff.
 */
static void load_bio_to_net_buff(struct client_session *c_s) {
        int pending = BIO_pending(c_s->wbio);
        if (pending > 0) {
                int to_read = pending > (int)C_BUFF_SIZE ? (int)C_BUFF_SIZE : pending;
                int rd = BIO_read(c_s->wbio, c_s->net_buff, to_read);
                c_s->net_buff_len = rd;
                c_s->net_buff_offset = 0;
        } else {
                c_s->net_buff_len = 0;
                c_s->net_buff_offset = 0;
        }
}

/**
 * @brief Queue an io_uring recv() reading socket ciphertext into the session net buffer.
 *
 * Obtains an SQE (submitting the ring first if the queue is momentarily full),
 * prepares a fixed-file recv of up to C_BUFF_SIZE bytes into net_buff, and attaches
 * @p ctx as the completion user data. Returns silently if no SQE can be obtained.
 *
 * @param wt   Worker thread owning the io_uring instance.
 * @param ctx  Request context (carries the client session and current task type).
 */
static void submit_recv(struct worker_thread *wt, struct request_context *ctx) {
        struct io_uring_sqe *sqe = io_uring_get_sqe(&wt->ring);
        if (!sqe) {
                io_uring_submit(&wt->ring);
                sqe = io_uring_get_sqe(&wt->ring);
                if (!sqe) return;
        }
        io_uring_prep_recv(sqe, ctx->c_s->fixed_sck_idx, ctx->c_s->net_buff, C_BUFF_SIZE, 0);
        sqe->flags |= IOSQE_FIXED_FILE;
        io_uring_sqe_set_data(sqe, ctx);
}

/**
 * @brief Queue an io_uring send() writing the pending net-buffer ciphertext to the socket.
 *
 * Obtains an SQE (submitting the ring first if the queue is momentarily full),
 * prepares a fixed-file send of the still-unsent slice (net_buff + offset up to
 * net_buff_len), and attaches @p ctx as completion user data. Returns silently if no
 * SQE is available.
 *
 * @param wt   Worker thread owning the io_uring instance.
 * @param ctx  Request context whose session net buffer/offset describe the bytes to send.
 */
static void submit_send(struct worker_thread *wt, struct request_context *ctx) {
        struct io_uring_sqe *sqe = io_uring_get_sqe(&wt->ring);
        if (!sqe) {
                io_uring_submit(&wt->ring);
                sqe = io_uring_get_sqe(&wt->ring);
                if (!sqe) return;
        }
        size_t to_send = ctx->c_s->net_buff_len - ctx->c_s->net_buff_offset;
        io_uring_prep_send(sqe, ctx->c_s->fixed_sck_idx, ctx->c_s->net_buff + ctx->c_s->net_buff_offset, to_send, 0);
        sqe->flags |= IOSQE_FIXED_FILE;
        io_uring_sqe_set_data(sqe, ctx);
}

/**
 * @brief Map an HTTP status code to its reason phrase.
 *
 * @param status_code  HTTP status code (e.g. 201, 400, 404, 500).
 * @return Static, non-owned reason-phrase string; defaults to "OK" for unlisted codes.
 */
static const char *http_status_reason(int status_code) {
        switch (status_code) {
                case 201: return "Created";
                case 400: return "Bad Request";
                case 404: return "Not Found";
                case 500: return "Internal Server Error";
                default: return "OK";
        }
}

/**
 * @brief Locate the value of a named header within a raw HTTP header block.
 *
 * Performs a case-insensitive, line-by-line search of the CRLF-delimited header text
 * and, on a match, skips the ':' and any leading spaces/tabs.
 *
 * @param headers  Raw HTTP request text (headers, CRLF-separated); may be NULL.
 * @param name     Header field name to find (without the trailing colon); may be NULL.
 * @return Pointer into @p headers at the start of the value (must not be freed by the
 *         caller), or NULL if the header is absent or an argument is NULL.
 */
static const char *find_header_value(const char *headers, const char *name) {
        if (!headers || !name) return nullptr;

        size_t name_len = strlen(name);
        const char *line = headers;
        while (*line) {
                const char *line_end = strstr(line, "\r\n");
                if (!line_end) line_end = line + strlen(line);

                if ((size_t)(line_end - line) > name_len && strncasecmp(line, name, name_len) == 0 && line[name_len] == ':') {
                        const char *v = line + name_len + 1;
                        while (*v == ' ' || *v == '\t') v++;
                        return v;
                }

                if (*line_end == '\0') break;
                line = line_end + 2;
        }

        return nullptr;
}

/**
 * @brief Parse the Content-Length header value from a raw HTTP request.
 *
 * @param req_raw  Raw HTTP request text including headers.
 * @return The parsed Content-Length as a byte count, or 0 if the header is missing or
 *         unparseable.
 */
static size_t parse_content_length(const char *req_raw) {
        const char *cl = find_header_value(req_raw, "Content-Length");
        if (!cl) return 0;

        char len_buf[32] = {0};
        const char *cl_end = strstr(cl, "\r\n");
        size_t n = cl_end ? (size_t)(cl_end - cl) : strlen(cl);
        if (n >= sizeof(len_buf)) n = sizeof(len_buf) - 1;
        memcpy(len_buf, cl, n);
        len_buf[n] = '\0';
        return (size_t)strtoull(len_buf, NULL, 10);
}

/**
 * @brief Score how well a registered endpoint pattern matches a request path.
 *
 * Matches literal characters, treats "{...}" as a single non-slash path-segment
 * placeholder, and treats '*' as a wildcard (a trailing '*' matches the remainder,
 * while '*suffix' requires the path to end with @p suffix). A higher score means a
 * more specific match, used to pick the best endpoint among several candidates.
 *
 * @param endpoint  NUL-terminated endpoint pattern (see @ref endpoint).
 * @param path      Request path (not necessarily NUL-terminated at @p path_len).
 * @param path_len  Length of @p path to consider (excludes any query string).
 * @return A positive match score, or 0 when the pattern does not match the path.
 */
static int get_endpoint_match_score(const char *endpoint, const char *path, size_t path_len) {
        size_t ei = 0;
        size_t pi = 0;
        int score = 0;

        while (endpoint[ei] != '\0' && pi < path_len) {
                if (endpoint[ei] == '*') {
                        const char *suffix = endpoint + ei + 1;
                        size_t suffix_len = strlen(suffix);
                        if (suffix_len == 0) {
                                return score + 1;
                        }
                        if (suffix_len > path_len - pi) return 0;
                        if (strncmp(path + path_len - suffix_len, suffix, suffix_len) != 0) return 0;
                        return score + 1 + (int)suffix_len;
                }

                if (endpoint[ei] == '{') {
                        const char *close = strchr(endpoint + ei, '}');
                        if (!close) return 0;
                        if (pi >= path_len || path[pi] == '/') return 0;
                        while (pi < path_len && path[pi] != '/') {
                                pi++;
                        }
                        score += 1;
                        ei = (size_t)(close - endpoint) + 1;
                        continue;
                }

                if (endpoint[ei] != path[pi]) {
                        return 0;
                }

                ei++;
                pi++;
                score++;
        }

        while (endpoint[ei] == '*') {
                score += 1;
                ei++;
        }

        if (endpoint[ei] != '\0' || pi != path_len) {
                return 0;
        }

        return score;
}

/**
 * @brief Queue an io_uring direct-close of the session socket and mark the task as a close.
 *
 * Obtains an SQE (submitting the ring first if needed), prepares a direct close of the
 * session's fixed-file socket index, sets @p ctx->type to TASK_CONN_CLOSE, and attaches
 * @p ctx so the completion loop can release the session. Returns silently if no SQE is
 * available.
 *
 * @param wt   Worker thread owning the io_uring instance.
 * @param ctx  Request context identifying the connection to close.
 */
static void submit_close(struct worker_thread *wt, struct request_context *ctx) {
        struct io_uring_sqe *sqe = io_uring_get_sqe(&wt->ring);
        if (!sqe) {
                io_uring_submit(&wt->ring);
                sqe = io_uring_get_sqe(&wt->ring);
                if (!sqe) return;
        }
        io_uring_prep_close_direct(sqe, ctx->c_s->fixed_sck_idx);
        ctx->type = TASK_CONN_CLOSE;
        io_uring_sqe_set_data(sqe, ctx);
}

static void process_pending_app_data(struct worker_thread *wt, struct request_context *ctx);

/**
 * @brief Advance the TLS handshake for a connection and queue the next I/O step.
 *
 * Calls SSL_do_handshake() and drives the memory-BIO handshake: if the write BIO has
 * bytes pending they are queued for sending (TASK_TLS_HANDSHAKE_SEND); once the
 * handshake completes it marks the session ready and processes any buffered application
 * data; if OpenSSL wants more data it queues a receive (TASK_TLS_HANDSHAKE_RECV); on a
 * fatal error it queues a connection close.
 *
 * @param wt   Worker thread owning the io_uring instance and SSL_CTX.
 * @param ctx  Request context for the connection whose handshake is advanced.
 */
static void process_handshake(struct worker_thread *wt, struct request_context *ctx) {
        struct client_session *client = ctx->c_s;
        int ret = SSL_do_handshake(client->ssl);
        
        int pending = BIO_pending(client->wbio);
        if (pending > 0) {
                load_bio_to_net_buff(client);
                ctx->type = TASK_TLS_HANDSHAKE_SEND;
                submit_send(wt, ctx);
                return;
        }

        if (ret == 1) {
                client->handshake_done = true;
                ctx->type = TASK_APP_RECV;
                process_pending_app_data(wt, ctx);
        } else {
                int err = SSL_get_error(client->ssl, ret);
                if (err == SSL_ERROR_WANT_READ) {
                        ctx->type = TASK_TLS_HANDSHAKE_RECV;
                        submit_recv(wt, ctx);
                } else {
                        submit_close(wt, ctx);
                }
        }
}

/**
 * @brief Decrypt buffered request bytes, dispatch the HTTP request, and queue the response.
 *
 * Drains plaintext from the TLS engine (SSL_read) into app_buff, enforces the
 * C_BUFF_SIZE limit (answering 413 on overflow), and waits for the full headers plus
 * the Content-Length-indicated body before dispatching. It parses the request line and
 * selected headers, selects the best-scoring endpoint (see @ref get_endpoint_match_score),
 * and then either sends the handler's in-memory response, streams a static file
 * (TASK_FILE_CHUNK_SEND), or falls back to serving frontend build files / the SPA
 * index.html, ultimately queuing a send or a close. Any heap buffers in the handler's
 * http_response (body, extra_headers) are freed here.
 *
 * @param wt   Worker thread owning the io_uring instance.
 * @param ctx  Request context carrying the client session and accumulated request data.
 */
static void process_pending_app_data(struct worker_thread *wt, struct request_context *ctx) {
        int read_b = 0;
        bool overflow = false;
        while ((read_b = SSL_read(ctx->c_s->ssl,
                                  ctx->c_s->app_buff + ctx->c_s->app_buff_len,
                                  C_BUFF_SIZE - 1 - ctx->c_s->app_buff_len)) > 0) {
                ctx->c_s->app_buff_len += (size_t)read_b;
                if (ctx->c_s->app_buff_len >= C_BUFF_SIZE - 1) {
                        overflow = true;
                        break;
                }
        }

        if (overflow) {
                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                        "HTTP/1.1 413 Payload Too Large\r\nContent-Type: text/plain\r\nContent-Length: 17\r\n\r\nPayload Too Large");
                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                load_bio_to_net_buff(ctx->c_s);
                ctx->type = TASK_APP_SEND;
                submit_send(wt, ctx);
                return;
        }

        if (ctx->c_s->app_buff_len > 0) {
                ctx->c_s->app_buff[ctx->c_s->app_buff_len] = 0;

                const char *req_raw = (char*)ctx->c_s->app_buff;
                const char *header_end = strstr(req_raw, "\r\n\r\n");
                if (!header_end) {
                        submit_recv(wt, ctx);
                        return;
                }

                if (ctx->c_s->req_expected_len == 0) {
                        size_t header_len = (size_t)((header_end + 4) - req_raw);
                        size_t content_length = parse_content_length(req_raw);
                        ctx->c_s->req_expected_len = header_len + content_length;
                }

                if (ctx->c_s->app_buff_len < ctx->c_s->req_expected_len) {
                        submit_recv(wt, ctx);
                        return;
                }

                log_conn("REQUEST", &ctx->c_s->isa, (char*)ctx->c_s->app_buff, true);

                char method[16] = {0}, path[256] = {0};
                sscanf((char*)ctx->c_s->app_buff, "%15s %255s", method, path);

                const char *body_ptr = "";
                size_t body_len = 0;
                char content_type[128] = {0};
                char cookie[8192] = {0};

                if (header_end) {
                        const char *ct = find_header_value(req_raw, "Content-Type");
                        if (ct) {
                                const char *ct_end = strstr(ct, "\r\n");
                                size_t ct_len = ct_end ? (size_t)(ct_end - ct) : strlen(ct);
                                if (ct_len >= sizeof(content_type)) ct_len = sizeof(content_type) - 1;
                                memcpy(content_type, ct, ct_len);
                                content_type[ct_len] = '\0';
                        }

                        const char *cookie_val = find_header_value(req_raw, "Cookie");
                        if (cookie_val) {
                                const char *cookie_end = strstr(cookie_val, "\r\n");
                                size_t cookie_len = cookie_end ? (size_t)(cookie_end - cookie_val) : strlen(cookie_val);
                                if (cookie_len >= sizeof(cookie)) cookie_len = sizeof(cookie) - 1;
                                memcpy(cookie, cookie_val, cookie_len);
                                cookie[cookie_len] = '\0';
                        }

                        body_ptr = header_end + 4;
                        size_t body_offset = (size_t)(body_ptr - req_raw);
                        body_len = ctx->c_s->app_buff_len > body_offset ? (size_t)(ctx->c_s->app_buff_len - body_offset) : 0;
                }

                const char *query_start = strchr(path, '?');
                size_t path_len = query_start ? (size_t)(query_start - path) : strlen(path);

                struct http_request hreq = {method, path, body_ptr, body_len, content_type[0] ? content_type : nullptr, cookie[0] ? cookie : nullptr};
                struct http_response hres = {nullptr, 0, "text/plain", 200, nullptr};

                bool handled = false;
                size_t best_index = SIZE_MAX;
                int best_score = 0;
                for (size_t i = 0; i < endpoints_count; i++) {
                        int score = get_endpoint_match_score(srv_endpoints[i].path, path, path_len);
                        if (score > best_score) {
                                best_score = score;
                                best_index = i;
                        }
                }

                if (best_score > 0 && best_index < endpoints_count) {
                        srv_endpoints[best_index].handle(&hreq, &hres);
                        handled = true;

                        if (hres.body_len == 0 && hres.body != nullptr) {
                                ctx->c_s->static_file = fopen(hres.body, "rb");
                                free(hres.body);

                                if (ctx->c_s->static_file) {
                                        fseek(ctx->c_s->static_file, 0, SEEK_END);
                                        ctx->c_s->file_bytes_total = ftell(ctx->c_s->static_file);
                                        fseek(ctx->c_s->static_file, 0, SEEK_SET);
                                        ctx->c_s->file_bytes_sent = 0;

                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n\r\n",
                                                hres.status_code, http_status_reason(hres.status_code), hres.content_type, ctx->c_s->file_bytes_total);
                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);

                                        load_bio_to_net_buff(ctx->c_s);
                                        ctx->type = TASK_FILE_CHUNK_SEND;
                                        submit_send(wt, ctx);
                                } else {
                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\n\r\n");
                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);

                                        load_bio_to_net_buff(ctx->c_s);
                                        ctx->type = TASK_APP_SEND;
                                        submit_send(wt, ctx);
                                }
                        } else {
                                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%s\r\n",
                                                hres.status_code, http_status_reason(hres.status_code), hres.content_type, hres.body_len,
                                                hres.extra_headers ? hres.extra_headers : "");
                                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                SSL_write(ctx->c_s->ssl, hres.body, hres.body_len);
                                if (hres.body) free(hres.body);
                                if (hres.extra_headers) free(hres.extra_headers);

                                load_bio_to_net_buff(ctx->c_s);
                                ctx->type = TASK_APP_SEND;
                                submit_send(wt, ctx);
                        }
                }

                if (!handled) {
                        if (strncmp(path, "/api/", 5) == 0) {
                                const char *err_body = "{\"error\":\"Not Found\"}";
                                size_t err_len = strlen(err_body);
                                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                        "HTTP/1.1 404 Not Found\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s",
                                        err_len, err_body);
                                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                load_bio_to_net_buff(ctx->c_s);
                                ctx->type = TASK_APP_SEND;
                                submit_send(wt, ctx);
                                return;
                        }

                        char filepath[512];
                        const char *c_type = "text/html";

                        const char *ext = strrchr(path, '.');
                        if (ext) {
                                if (strcmp(ext, ".css") == 0) c_type = "text/css";
                                else if (strcmp(ext, ".js") == 0) c_type = "application/javascript";
                                else if (strcmp(ext, ".png") == 0) c_type = "image/png";
                                else if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0) c_type = "image/jpeg";
                                else if (strcmp(ext, ".svg") == 0) c_type = "image/svg+xml";
                                else if (strcmp(ext, ".webp") == 0) c_type = "image/webp";
                                else if (strcmp(ext, ".ico") == 0) c_type = "image/x-icon";
                                else if (strcmp(ext, ".json") == 0) c_type = "application/json";
                                else if (strcmp(ext, ".woff2") == 0) c_type = "font/woff2";
                                else if (strcmp(ext, ".woff") == 0) c_type = "font/woff";
                                else if (strcmp(ext, ".ttf") == 0) c_type = "font/ttf";
                                else if (strcmp(ext, ".html") == 0) c_type = "text/html";
                        }

                        bool is_spa_fallback = false;
                        if (strncmp(path, "/doxygen/", 9) == 0 || strncmp(path, "/docs/doxygen/", 14) == 0) {
                                const char *subpath = strncmp(path, "/docs/doxygen/", 14) == 0 ? path + 14 : path + 9;
                                if (subpath[0] == '\0' || strcmp(subpath, "/") == 0) subpath = "index.html";
                                snprintf(filepath, sizeof(filepath), "backend/doxygen/generated_docs/html/%s", subpath);
                                ctx->c_s->static_file = fopen(filepath, "rb");
                        } else if (ext && (strcmp(ext, ".css") == 0 || strcmp(ext, ".js") == 0 || strcmp(ext, ".png") == 0 || strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0 || strcmp(ext, ".svg") == 0 || strcmp(ext, ".webp") == 0 || strcmp(ext, ".ico") == 0 || strcmp(ext, ".json") == 0 || strcmp(ext, ".woff2") == 0 || strcmp(ext, ".woff") == 0 || strcmp(ext, ".ttf") == 0 || strcmp(ext, ".html") == 0)) {
                                if (strncmp(path, "/frontend/assets/", 17) == 0) {
                                        snprintf(filepath, sizeof(filepath), ".%s", path);
                                } else {
                                        snprintf(filepath, sizeof(filepath), "frontend/build%s", path);
                                }
                                ctx->c_s->static_file = fopen(filepath, "rb");
                        } else {
                                snprintf(filepath, sizeof(filepath), "frontend/build/index.html");
                                ctx->c_s->static_file = fopen(filepath, "rb");
                                is_spa_fallback = true;
                        }

                        if (ctx->c_s->static_file) {
                                fseek(ctx->c_s->static_file, 0, SEEK_END);
                                ctx->c_s->file_bytes_total = ftell(ctx->c_s->static_file);
                                fseek(ctx->c_s->static_file, 0, SEEK_SET);
                                ctx->c_s->file_bytes_sent = 0;
                                const int static_status = 200;

                                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: %s\r\n\r\n",
                                        static_status, http_status_reason(static_status), c_type, ctx->c_s->file_bytes_total,
                                        is_spa_fallback ? "no-store" : "public, max-age=31536000, immutable");

                                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);

                                load_bio_to_net_buff(ctx->c_s);
                                ctx->type = TASK_FILE_CHUNK_SEND;
                                submit_send(wt, ctx);
                        } else {
                                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
                                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);

                                load_bio_to_net_buff(ctx->c_s);
                                ctx->type = TASK_APP_SEND;
                                submit_send(wt, ctx);
                        }
                }
                ctx->c_s->app_buff_len = 0;
                ctx->c_s->req_expected_len = 0;
        } else {
                int err = SSL_get_error(ctx->c_s->ssl, read_b);
                int pending = BIO_pending(ctx->c_s->wbio);
                if (pending > 0) {
                        load_bio_to_net_buff(ctx->c_s);
                        ctx->type = TASK_APP_SEND;
                        submit_send(wt, ctx);
                } else if (err == SSL_ERROR_WANT_READ) {
                        submit_recv(wt, ctx);
                } else {
                        submit_close(wt, ctx);
                }
        }
}

/**
 * @brief Worker-thread entry point: sets up TLS/socket/io_uring and runs the completion loop.
 *
 * Pins the thread to its assigned CPU core, creates a TLS 1.3 SSL_CTX and loads the
 * certificate chain and private key, opens a SO_REUSEADDR/SO_REUSEPORT listening socket
 * and binds/listens on the server address, initialises an io_uring with a registered
 * fixed-file table, and arms a multishot direct-accept. It then loops on io_uring
 * completions, dispatching each on @ref ring_task_type to drive every connection through
 * accept, TLS handshake, request receive, response/file send and close, updating the
 * per-worker byte and user counters. On shutdown it tears down the ring, socket and
 * SSL_CTX. On any fatal setup error it clears the shared running flag and returns early.
 *
 * @param arg  Pointer to this thread's @ref worker_thread (cast from void*).
 * @return Always NULL.
 */
static void * server_worker_thrd(void *arg) {
        struct worker_thread *curr_worker = (struct worker_thread *)arg;
        atomic_store(&curr_worker->tdd.state, THREAD_RUNNING);

        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(curr_worker->tdd.core_aff_num, &cpuset);
        pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);

        curr_worker->ssl_ctx = SSL_CTX_new(TLS_server_method());
        SSL_CTX_set_min_proto_version(curr_worker->ssl_ctx, TLS1_3_VERSION);
        
        /* Use the chain loader so a Let's Encrypt fullchain.pem (leaf + intermediate)
         * is served in full; for a single self-signed cert it behaves the same. */
        if (SSL_CTX_use_certificate_chain_file(curr_worker->ssl_ctx, "backend/.certificates/cert.pem") <= 0) {
                fprintf(stderr, "[SchoolMoney][FATAL] Could not load TLS certificate 'backend/.certificates/cert.pem'. "
                                "Start the server from the project/app root and make sure the certificate exists.\n");
                ERR_print_errors_fp(stderr);
                atomic_store(curr_worker->srv_running, false);
                return nullptr;
        }

        if (SSL_CTX_use_PrivateKey_file(curr_worker->ssl_ctx, "backend/.certificates/key.pem", SSL_FILETYPE_PEM) <= 0) {
                fprintf(stderr, "[SchoolMoney][FATAL] Could not load TLS private key 'backend/.certificates/key.pem' "
                                "(missing, unreadable, or does not match the certificate).\n");
                ERR_print_errors_fp(stderr);
                atomic_store(curr_worker->srv_running, false);
                return nullptr;
        }

        curr_worker->l_sck = socket(AF_INET, SOCK_STREAM, 0);
        if (curr_worker->l_sck < 0) {
                perror("socket");
                atomic_store(curr_worker->srv_running, false);
                return nullptr;
        }

        int opt = 1;
        if (setsockopt(curr_worker->l_sck, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
                perror("setsockopt(SO_REUSEADDR)");
        }
        if (setsockopt(curr_worker->l_sck, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) < 0) {
                perror("setsockopt(SO_REUSEPORT)");
        }

        if (bind(curr_worker->l_sck, (struct sockaddr *)curr_worker->srv_isa, sizeof(*curr_worker->srv_isa)) < 0) {
                fprintf(stderr, "[SchoolMoney][FATAL] Could not bind the HTTPS socket on port %d: %s. "
                                "The port may already be in use, or binding to a port below 1024 needs elevated privileges.\n",
                                ntohs(curr_worker->srv_isa->sin_port), strerror(errno));
                atomic_store(curr_worker->srv_running, false);
                close(curr_worker->l_sck);
                return nullptr;
        }

        if (listen(curr_worker->l_sck, INT32_MAX) < 0) {
                fprintf(stderr, "[SchoolMoney][FATAL] listen() failed on the HTTPS socket: %s.\n", strerror(errno));
                atomic_store(curr_worker->srv_running, false);
                close(curr_worker->l_sck);
                return nullptr;
        }

        if (io_uring_queue_init(curr_worker->c_managed, &curr_worker->ring, IORING_SETUP_CLAMP) < 0) {
                fprintf(stderr, "[SchoolMoney][FATAL] io_uring_queue_init() failed: %s. "
                                "The kernel may be too old or io_uring may be disabled (see kernel.io_uring_disabled).\n",
                                strerror(errno));
                atomic_store(curr_worker->srv_running, false);
                close(curr_worker->l_sck);
                return nullptr;
        }
        
        if (io_uring_register_files(&curr_worker->ring, curr_worker->c_scks, curr_worker->c_managed) < 0) {
                perror("io_uring_register_files");
                atomic_store(curr_worker->srv_running, false);
                close(curr_worker->l_sck);
                return nullptr;
        }

        struct io_uring_sqe *sqe = io_uring_get_sqe(&curr_worker->ring);
        if (sqe) {
                sqe->file_index = IORING_FILE_INDEX_ALLOC;
                io_uring_prep_multishot_accept_direct(sqe, curr_worker->l_sck, nullptr, nullptr, 0);
                
                struct request_context *req_ctx = calloc(1, sizeof(struct request_context));
                req_ctx->type = TASK_CONN_ACCEPT;
                io_uring_sqe_set_data(sqe, req_ctx);
                io_uring_submit(&curr_worker->ring);
        }

        struct io_uring_cqe *cqe;
        while (atomic_load(curr_worker->srv_running)) {
                int wait_ret = io_uring_wait_cqe(&curr_worker->ring, &cqe);
                if (wait_ret < 0 || cqe == NULL) {
                        break;
                }

                struct request_context *ctx = io_uring_cqe_get_data(cqe);
                if (!ctx) {
                        io_uring_cqe_seen(&curr_worker->ring, cqe);
                        break;
                }

                enum ring_task_type current_task = ctx->type;
                bool rearm_accept = false;

                switch (current_task) {
                        case TASK_CONN_ACCEPT: {
                                if (cqe->res >= 0) {
                                        struct client_session *new_client = calloc(1, sizeof(struct client_session));
                                        new_client->fixed_sck_idx = cqe->res;
                                        socklen_t peer_len = sizeof(new_client->isa);
                                        if (getpeername(cqe->res, (struct sockaddr*)&new_client->isa, &peer_len) != 0) {
                                                memset(&new_client->isa, 0, sizeof(new_client->isa));
                                        }
                                        
                                        new_client->ssl = SSL_new(curr_worker->ssl_ctx);
                                        new_client->rbio = BIO_new(BIO_s_mem());
                                        new_client->wbio = BIO_new(BIO_s_mem());
                                        SSL_set_bio(new_client->ssl, new_client->rbio, new_client->wbio);
                                        SSL_set_accept_state(new_client->ssl);

                                        atomic_fetch_add(&curr_worker->connected_users, 1);

                                        struct request_context *hs_ctx = calloc(1, sizeof(struct request_context));
                                        hs_ctx->type = TASK_TLS_HANDSHAKE_RECV;
                                        hs_ctx->c_s = new_client;

                                        submit_recv(curr_worker, hs_ctx);
                                }
                                if (!(cqe->flags & IORING_CQE_F_MORE)) {
                                        rearm_accept = true;
                                }
                                break;
                        }
                        case TASK_TLS_HANDSHAKE_RECV: {
                                if (cqe->res <= 0) { submit_close(curr_worker, ctx); break; }
                                atomic_fetch_add(&curr_worker->bytes_recvd, cqe->res);
                                BIO_write(ctx->c_s->rbio, ctx->c_s->net_buff, cqe->res);
                                process_handshake(curr_worker, ctx);
                                break;
                        }
                        case TASK_TLS_HANDSHAKE_SEND: {
                                if (cqe->res <= 0) { submit_close(curr_worker, ctx); break; }
                                atomic_fetch_add(&curr_worker->bytes_sent, cqe->res);
                                
                                ctx->c_s->net_buff_offset += cqe->res;
                                if (ctx->c_s->net_buff_offset < ctx->c_s->net_buff_len) {
                                        submit_send(curr_worker, ctx);
                                } else {
                                        process_handshake(curr_worker, ctx);
                                }
                                break;
                        }
                        case TASK_APP_RECV: {
                                if (cqe->res <= 0) { submit_close(curr_worker, ctx); break; }
                                atomic_fetch_add(&curr_worker->bytes_recvd, cqe->res);
                                BIO_write(ctx->c_s->rbio, ctx->c_s->net_buff, cqe->res);

                                int read_b = 0;
                                bool overflow = false;
                                while ((read_b = SSL_read(ctx->c_s->ssl,
                                                          ctx->c_s->app_buff + ctx->c_s->app_buff_len,
                                                          C_BUFF_SIZE - 1 - ctx->c_s->app_buff_len)) > 0) {
                                        ctx->c_s->app_buff_len += (size_t)read_b;
                                        if (ctx->c_s->app_buff_len >= C_BUFF_SIZE - 1) {
                                                overflow = true;
                                                break;
                                        }
                                }

                                if (overflow) {
                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                                "HTTP/1.1 413 Payload Too Large\r\nContent-Type: text/plain\r\nContent-Length: 17\r\n\r\nPayload Too Large");
                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                        load_bio_to_net_buff(ctx->c_s);
                                        ctx->type = TASK_APP_SEND;
                                        submit_send(curr_worker, ctx);
                                        break;
                                }

                                if (ctx->c_s->app_buff_len > 0) {
                                        ctx->c_s->app_buff[ctx->c_s->app_buff_len] = 0;

                                        const char *req_raw = (char*)ctx->c_s->app_buff;
                                        const char *header_end = strstr(req_raw, "\r\n\r\n");
                                        if (!header_end) {
                                                submit_recv(curr_worker, ctx);
                                                break;
                                        }

                                        if (ctx->c_s->req_expected_len == 0) {
                                                size_t header_len = (size_t)((header_end + 4) - req_raw);
                                                size_t content_length = parse_content_length(req_raw);
                                                ctx->c_s->req_expected_len = header_len + content_length;
                                        }

                                        if (ctx->c_s->app_buff_len < ctx->c_s->req_expected_len) {
                                                submit_recv(curr_worker, ctx);
                                                break;
                                        }

                                        log_conn("REQUEST", &ctx->c_s->isa, (char*)ctx->c_s->app_buff, true);

                                        char method[16] = {0}, path[256] = {0};
                                        sscanf((char*)ctx->c_s->app_buff, "%15s %255s", method, path);

                                        const char *body_ptr = "";
                                        size_t body_len = 0;
                                        char content_type[128] = {0};
                                        char cookie[8192] = {0};

                                        if (header_end) {
                                                const char *ct = find_header_value(req_raw, "Content-Type");
                                                if (ct) {
                                                        const char *ct_end = strstr(ct, "\r\n");
                                                        size_t ct_len = ct_end ? (size_t)(ct_end - ct) : strlen(ct);
                                                        if (ct_len >= sizeof(content_type)) ct_len = sizeof(content_type) - 1;
                                                        memcpy(content_type, ct, ct_len);
                                                        content_type[ct_len] = '\0';
                                                }

                                                const char *cookie_val = find_header_value(req_raw, "Cookie");
                                                if (cookie_val) {
                                                        const char *cookie_end = strstr(cookie_val, "\r\n");
                                                        size_t cookie_len = cookie_end ? (size_t)(cookie_end - cookie_val) : strlen(cookie_val);
                                                        if (cookie_len >= sizeof(cookie)) cookie_len = sizeof(cookie) - 1;
                                                        memcpy(cookie, cookie_val, cookie_len);
                                                        cookie[cookie_len] = '\0';
                                                }

                                                body_ptr = header_end + 4;
                                                size_t body_offset = (size_t)(body_ptr - req_raw);
                                                body_len = ctx->c_s->app_buff_len > body_offset ? (size_t)(ctx->c_s->app_buff_len - body_offset) : 0;
                                        }

                                        const char *query_start = strchr(path, '?');
                                        size_t path_len = query_start ? (size_t)(query_start - path) : strlen(path);

                                        struct http_request hreq = {method, path, body_ptr, body_len, content_type[0] ? content_type : nullptr, cookie[0] ? cookie : nullptr};
                                        struct http_response hres = {nullptr, 0, "text/plain", 200, nullptr};
                                        
                                        bool handled = false;
                                        size_t best_index = SIZE_MAX;
                                        int best_score = 0;
                                        for (size_t i = 0; i < endpoints_count; i++) {
                                                int score = get_endpoint_match_score(srv_endpoints[i].path, path, path_len);
                                                if (score > best_score) {
                                                        best_score = score;
                                                        best_index = i;
                                                }
                                        }

                                        if (best_score > 0 && best_index < endpoints_count) {
                                                srv_endpoints[best_index].handle(&hreq, &hres);
                                                handled = true;

                                                if (hres.body_len == 0 && hres.body != nullptr) {
                                                        ctx->c_s->static_file = fopen(hres.body, "rb");
                                                        free(hres.body);

                                                        if (ctx->c_s->static_file) {
                                                                fseek(ctx->c_s->static_file, 0, SEEK_END);
                                                                ctx->c_s->file_bytes_total = ftell(ctx->c_s->static_file);
                                                                fseek(ctx->c_s->static_file, 0, SEEK_SET);
                                                                ctx->c_s->file_bytes_sent = 0;

                                                                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE, 
                                                                        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n\r\n", 
                                                                        hres.status_code, http_status_reason(hres.status_code), hres.content_type, ctx->c_s->file_bytes_total);
                                                                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);

                                                                load_bio_to_net_buff(ctx->c_s);
                                                                ctx->type = TASK_FILE_CHUNK_SEND;
                                                                submit_send(curr_worker, ctx);
                                                        } else {
                                                                int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE, 
                                                                        "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\n\r\n");
                                                                SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                                                
                                                                load_bio_to_net_buff(ctx->c_s);
                                                                ctx->type = TASK_APP_SEND;
                                                                submit_send(curr_worker, ctx);
                                                        }
                                                } else {
                                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                                        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%s\r\n",
                                                                        hres.status_code, http_status_reason(hres.status_code), hres.content_type, hres.body_len,
                                                                        hres.extra_headers ? hres.extra_headers : "");
                                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                                        SSL_write(ctx->c_s->ssl, hres.body, hres.body_len);
                                                        if (hres.body) free(hres.body);
                                                        if (hres.extra_headers) free(hres.extra_headers);

                                                        load_bio_to_net_buff(ctx->c_s);
                                                        ctx->type = TASK_APP_SEND;
                                                        submit_send(curr_worker, ctx);
                                                }
                                        }

                                        if (!handled) {
                                                if (strncmp(path, "/api/", 5) == 0) {
                                                        const char *err_body = "{\"error\":\"Not Found\"}";
                                                        size_t err_len = strlen(err_body);
                                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                                "HTTP/1.1 404 Not Found\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s",
                                                                err_len, err_body);
                                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                                        load_bio_to_net_buff(ctx->c_s);
                                                        ctx->type = TASK_APP_SEND;
                                                        submit_send(curr_worker, ctx);
                                                        continue;
                                                }

                                                char filepath[512];
                                                const char *c_type = "text/html";

                                                const char *ext = strrchr(path, '.');
                                                if (ext) {
                                                        if (strcmp(ext, ".css") == 0) c_type = "text/css";
                                                        else if (strcmp(ext, ".js") == 0) c_type = "application/javascript";
                                                        else if (strcmp(ext, ".png") == 0) c_type = "image/png";
                                                        else if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0) c_type = "image/jpeg";
                                                        else if (strcmp(ext, ".svg") == 0) c_type = "image/svg+xml";
                                                        else if (strcmp(ext, ".webp") == 0) c_type = "image/webp";
                                                        else if (strcmp(ext, ".ico") == 0) c_type = "image/x-icon";
                                                        else if (strcmp(ext, ".json") == 0) c_type = "application/json";
                                                        else if (strcmp(ext, ".woff2") == 0) c_type = "font/woff2";
                                                        else if (strcmp(ext, ".woff") == 0) c_type = "font/woff";
                                                        else if (strcmp(ext, ".ttf") == 0) c_type = "font/ttf";
                                                        else if (strcmp(ext, ".html") == 0) c_type = "text/html";
                                                }

                                                bool is_spa_fallback = false;
                                                if (strncmp(path, "/doxygen/", 9) == 0 || strncmp(path, "/docs/doxygen/", 14) == 0) {
                                                        const char *subpath = strncmp(path, "/docs/doxygen/", 14) == 0 ? path + 14 : path + 9;
                                                        if (subpath[0] == '\0' || strcmp(subpath, "/") == 0) subpath = "index.html";
                                                        snprintf(filepath, sizeof(filepath), "backend/doxygen/generated_docs/html/%s", subpath);
                                                        ctx->c_s->static_file = fopen(filepath, "rb");
                                                } else if (ext && (strcmp(ext, ".css") == 0 || strcmp(ext, ".js") == 0 || strcmp(ext, ".png") == 0 || strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0 || strcmp(ext, ".svg") == 0 || strcmp(ext, ".webp") == 0 || strcmp(ext, ".ico") == 0 || strcmp(ext, ".json") == 0 || strcmp(ext, ".woff2") == 0 || strcmp(ext, ".woff") == 0 || strcmp(ext, ".ttf") == 0 || strcmp(ext, ".html") == 0)) {
                                                        if (strncmp(path, "/frontend/assets/", 17) == 0) {
                                                                snprintf(filepath, sizeof(filepath), ".%s", path);
                                                        } else {
                                                                snprintf(filepath, sizeof(filepath), "frontend/build%s", path);
                                                        }
                                                        ctx->c_s->static_file = fopen(filepath, "rb");
                                                } else {
                                                        snprintf(filepath, sizeof(filepath), "frontend/build/index.html");
                                                        ctx->c_s->static_file = fopen(filepath, "rb");
                                                        is_spa_fallback = true;
                                                }
                                                
                                                if (ctx->c_s->static_file) {
                                                        fseek(ctx->c_s->static_file, 0, SEEK_END);
                                                        ctx->c_s->file_bytes_total = ftell(ctx->c_s->static_file);
                                                        fseek(ctx->c_s->static_file, 0, SEEK_SET);
                                                        ctx->c_s->file_bytes_sent = 0;
                                                        const int static_status = 200;

                                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE,
                                                                "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: %s\r\nPragma: %s\r\nExpires: %s\r\n\r\n",
                                                                static_status, http_status_reason(static_status), c_type, ctx->c_s->file_bytes_total,
                                                                is_spa_fallback ? "no-cache, no-store, must-revalidate" : "public, max-age=31536000, immutable",
                                                                is_spa_fallback ? "no-cache" : "",
                                                                is_spa_fallback ? "0" : "");
                                                        
                                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                                        
                                                        load_bio_to_net_buff(ctx->c_s);
                                                        ctx->type = TASK_FILE_CHUNK_SEND;
                                                        submit_send(curr_worker, ctx);
                                                } else {
                                                        int hdrs_len = snprintf((char*)ctx->c_s->app_buff, C_BUFF_SIZE, 
                                                                "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
                                                        SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, hdrs_len);
                                                        
                                                        load_bio_to_net_buff(ctx->c_s);
                                                        ctx->type = TASK_APP_SEND;
                                                        submit_send(curr_worker, ctx);
                                                }
                                        }
                                        ctx->c_s->app_buff_len = 0;
                                        ctx->c_s->req_expected_len = 0;
                                } else {
                                        int err = SSL_get_error(ctx->c_s->ssl, read_b);
                                        int pending = BIO_pending(ctx->c_s->wbio);
                                        if (pending > 0) {
                                                load_bio_to_net_buff(ctx->c_s);
                                                ctx->type = TASK_APP_SEND;
                                                submit_send(curr_worker, ctx);
                                        } else if (err == SSL_ERROR_WANT_READ) {
                                                submit_recv(curr_worker, ctx);
                                        } else {
                                                submit_close(curr_worker, ctx);
                                        }
                                }
                                break;
                        }
                        case TASK_FILE_CHUNK_SEND: {
                                if (cqe->res <= 0) {
                                        if (ctx->c_s->static_file) {
                                                fclose(ctx->c_s->static_file);
                                                ctx->c_s->static_file = nullptr;
                                        }
                                        submit_close(curr_worker, ctx); 
                                        break; 
                                }
                                atomic_fetch_add(&curr_worker->bytes_sent, cqe->res);
                                ctx->c_s->net_buff_offset += cqe->res;

                                if (ctx->c_s->net_buff_offset < ctx->c_s->net_buff_len) {
                                        submit_send(curr_worker, ctx);
                                } else if (BIO_pending(ctx->c_s->wbio) > 0) {
                                        load_bio_to_net_buff(ctx->c_s);
                                        submit_send(curr_worker, ctx);
                                } else if (ctx->c_s->file_bytes_sent < ctx->c_s->file_bytes_total) {
                                                                                size_t bytes_to_read = 16 * 1024;
                                        if (ctx->c_s->file_bytes_total - ctx->c_s->file_bytes_sent < bytes_to_read) {
                                                bytes_to_read = ctx->c_s->file_bytes_total - ctx->c_s->file_bytes_sent;
                                        }

                                                                                size_t bytes_read = fread(ctx->c_s->app_buff, 1, bytes_to_read, ctx->c_s->static_file);
                                                                                if (bytes_read == 0) {
                                                                                                if (ctx->c_s->static_file) {
                                                                                                                fclose(ctx->c_s->static_file);
                                                                                                                ctx->c_s->static_file = nullptr;
                                                                                                }
                                                                                                ctx->type = TASK_APP_RECV;
                                                                                                submit_recv(curr_worker, ctx);
                                                                                                break;
                                                                                }

                                                                                int ssl_written = SSL_write(ctx->c_s->ssl, ctx->c_s->app_buff, (int)bytes_read);
                                                                                if (ssl_written <= 0) {
                                                                                                submit_close(curr_worker, ctx);
                                                                                                break;
                                                                                }

                                                                                if ((size_t)ssl_written < bytes_read) {
                                                                                                long rewind_bytes = (long)(bytes_read - (size_t)ssl_written);
                                                                                                fseek(ctx->c_s->static_file, -rewind_bytes, SEEK_CUR);
                                                                                }
                                                                                ctx->c_s->file_bytes_sent += (size_t)ssl_written;
                                        
                                        load_bio_to_net_buff(ctx->c_s);
                                        submit_send(curr_worker, ctx);
                                } else {
                                        log_conn("RESPONSE", &ctx->c_s->isa, "STATIC FILE SENT", false);
                                        if (ctx->c_s->static_file) {
                                                fclose(ctx->c_s->static_file);
                                                ctx->c_s->static_file = nullptr;
                                        }
                                        ctx->type = TASK_APP_RECV;
                                        submit_recv(curr_worker, ctx);
                                }
                                break;
                        }
                        case TASK_APP_SEND: {
                                if (cqe->res <= 0) { submit_close(curr_worker, ctx); break; }
                                atomic_fetch_add(&curr_worker->bytes_sent, cqe->res);
                                ctx->c_s->net_buff_offset += cqe->res;

                                if (ctx->c_s->net_buff_offset < ctx->c_s->net_buff_len) {
                                        submit_send(curr_worker, ctx);
                                } else {
                                        if (BIO_pending(ctx->c_s->wbio) > 0) {
                                                load_bio_to_net_buff(ctx->c_s);
                                                submit_send(curr_worker, ctx);
                                        } else if (BIO_pending(ctx->c_s->rbio) > 0) {
                                                process_pending_app_data(curr_worker, ctx);
                                        } else {
                                                log_conn("RESPONSE", &ctx->c_s->isa, "API RESPONSE SENT", false);
                                                ctx->type = TASK_APP_RECV;
                                                submit_recv(curr_worker, ctx);
                                        }
                                }
                                break;
                        }
                        case TASK_CONN_CLOSE: {
                                if (ctx->c_s->static_file) {
                                        fclose(ctx->c_s->static_file);
                                        ctx->c_s->static_file = nullptr;
                                }
                                atomic_fetch_sub(&curr_worker->connected_users, 1);
                                if (ctx->c_s->ssl) SSL_free(ctx->c_s->ssl);
                                free(ctx->c_s);
                                free(ctx);
                                ctx = nullptr;
                                ERR_clear_error();
                                malloc_trim(0);
                                break; 
                        }
                }

                io_uring_cqe_seen(&curr_worker->ring, cqe);
                
                if (rearm_accept) {
                        struct io_uring_sqe *nsqe = io_uring_get_sqe(&curr_worker->ring);
                        if (!nsqe) {
                                io_uring_submit(&curr_worker->ring);
                                nsqe = io_uring_get_sqe(&curr_worker->ring);
                        }
                        if (nsqe) {
                                nsqe->file_index = IORING_FILE_INDEX_ALLOC;
                                io_uring_prep_multishot_accept_direct(nsqe, curr_worker->l_sck, nullptr, nullptr, 0);
                                io_uring_sqe_set_data(nsqe, ctx); 
                        }
                }

                io_uring_submit(&curr_worker->ring);
        }

        io_uring_queue_exit(&curr_worker->ring);
        close(curr_worker->l_sck);
        SSL_CTX_free(curr_worker->ssl_ctx);
        return nullptr;
}

/**
 * @brief CLI-thread entry point: interactive "status"/"quit" console over stdin.
 *
 * Returns immediately if stdin is not a TTY. Otherwise it prompts on stdout and reads
 * commands: "quit" clears the server running flag to trigger shutdown, and "status"
 * prints the max RSS and per-worker statistics (core, connected users, bytes rx/tx).
 *
 * @param arg  Pointer to the @ref cli_thread (cast from void*).
 * @return Always NULL.
 */
static void * server_cli_thrd(void *arg) {
        struct cli_thread *curr_cli = (struct cli_thread *)arg;
        atomic_store(&curr_cli->tdd.state, THREAD_RUNNING);

        if (!isatty(STDIN_FILENO)) {
                return nullptr;
        }

        while (atomic_load(&curr_cli->srv->running)) {
                write(STDOUT_FILENO, ">> ", 3);
                char cmd[CLI_BUFF_SIZE] = {};
                int rd_ret = read(STDIN_FILENO, cmd, CLI_BUFF_SIZE);
                if (rd_ret <= 0) {
                        if (rd_ret < 0 && errno == EINTR) continue;
                        return nullptr;
                }
                if (rd_ret > 0) cmd[rd_ret - 1] = '\0';

                if (strcmp(cmd, "quit") == 0) {
                        atomic_store(&curr_cli->srv->running, false);
                } else if (strcmp(cmd, "status") == 0) {
                        malloc_trim(0);
                        long current_rss = get_current_rss_kb();
                        struct rusage r_usage;
                        getrusage(RUSAGE_SELF, &r_usage);
                        printf("\n--- SERVER STATUS ---\n");
                        printf("Memory (Current RSS): %ld KB\n", current_rss);
                        printf("Memory (Max RSS):     %ld KB\n", r_usage.ru_maxrss);
                        uint32_t w_sz = atomic_load(&curr_cli->srv->worker_thrds_size);
                        printf("Workers active: %u\n", w_sz);
                        for (uint32_t i = 0; i < w_sz; i++) {
                                struct worker_thread *w = curr_cli->srv->worker_thrds + i;
                                printf(" Worker [%u] PID: %lu, Core: %u, Users: %u, Rx: %lu B, Tx: %lu B\n",
                                        i, (unsigned long)w->tdd.t_id, w->tdd.core_aff_num,
                                        atomic_load(&w->connected_users), atomic_load(&w->bytes_recvd), atomic_load(&w->bytes_sent));
                        }
                        printf("---------------------\n\n");
                }
        }
        return nullptr;
}

/**
 * @brief Monitoring-thread entry point: bootstraps and elastically scales worker threads.
 *
 * Starts the first worker (allocating its fixed-file socket table) if none exists, then
 * wakes every two seconds while the server runs and spawns an additional worker (up to
 * worker_thrds_capacity) whenever an existing worker exceeds 50000 connected users. On
 * shutdown it cancels and joins every worker thread and frees their socket tables.
 *
 * @param arg  Pointer to the @ref monitoring_thread (cast from void*).
 * @return Always NULL.
 */
static void * server_monitoring_thrd(void *arg) {
        struct monitoring_thread *curr_mon = (struct monitoring_thread *)arg;
        atomic_store(&curr_mon->tdd.state, THREAD_RUNNING);

        if (atomic_load(&curr_mon->srv->worker_thrds_size) <= 0) {
                struct worker_thread *w = curr_mon->srv->worker_thrds + 0;
                w->c_managed = 100000;
                w->c_scks = calloc(w->c_managed, sizeof(int));
                memset(w->c_scks, -1, w->c_managed * sizeof(int));
                w->tdd.core_aff_num = 0;
                atomic_store(&w->tdd.state, THREAD_STARTING);
                pthread_create(&w->tdd.t_id, nullptr, server_worker_thrd, w);
                atomic_fetch_add(&curr_mon->srv->worker_thrds_size, 1);
        }

        while (atomic_load(&curr_mon->srv->running)) {
                sleep(2);
                malloc_trim(0);
                uint32_t active = atomic_load(&curr_mon->srv->worker_thrds_size);
                for (uint32_t i = 0; i < active; i++) {
                        struct worker_thread *w = curr_mon->srv->worker_thrds + i;
                        if (atomic_load(&w->connected_users) > 50000 && active < curr_mon->srv->worker_thrds_capacity) {
                                struct worker_thread *nw = curr_mon->srv->worker_thrds + active;
                                nw->c_managed = 100000;
                                nw->c_scks = calloc(nw->c_managed, sizeof(int));
                                memset(nw->c_scks, -1, nw->c_managed * sizeof(int));
                                nw->tdd.core_aff_num = active % curr_mon->cores_avail;
                                atomic_store(&nw->tdd.state, THREAD_STARTING);
                                pthread_create(&nw->tdd.t_id, nullptr, server_worker_thrd, nw);
                                atomic_fetch_add(&curr_mon->srv->worker_thrds_size, 1);
                                break;
                        }
                }
        }

        for (uint_fast8_t i = 0; i < atomic_load(&curr_mon->srv->worker_thrds_size); i++) {
                struct worker_thread *w = curr_mon->srv->worker_thrds + i;
                pthread_cancel(w->tdd.t_id);
                pthread_join(w->tdd.t_id, nullptr);
                free(w->c_scks);
        }
        return nullptr;
}

/**
 * @brief HTTP->HTTPS redirect-thread entry point.
 *
 * Opens a blocking listening socket on the plain-HTTP port and, for each accepted
 * connection, parses the request line and Host header and replies with a
 * "308 Permanent Redirect" to the equivalent https:// URL (omitting the port when it is
 * 443). Runs until the shared server running flag is cleared.
 *
 * @param arg  Pointer to the @ref http_redirect_thread (cast from void*).
 * @return Always NULL.
 */
static void *server_http_redirect_thrd(void *arg) {
        struct http_redirect_thread *th = (struct http_redirect_thread *)arg;
        atomic_store(&th->tdd.state, THREAD_RUNNING);

        int sck = socket(AF_INET, SOCK_STREAM, 0);
        if (sck < 0) return nullptr;

        int opt = 1;
        setsockopt(sck, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        if (bind(sck, (struct sockaddr *)&th->isa, sizeof(th->isa)) < 0) {
                fprintf(stderr, "HTTP redirect bind failed on port %d: %s\n", ntohs(th->isa.sin_port), strerror(errno));
                close(sck);
                return nullptr;
        }
        if (listen(sck, 256) < 0) {
                close(sck);
                return nullptr;
        }

        while (atomic_load(th->srv_running)) {
                int c = accept(sck, nullptr, nullptr);
                if (c < 0) {
                        if (errno == EINTR) continue;
                        if (!atomic_load(th->srv_running)) break;
                        continue;
                }

                char req[4096] = {0};
                ssize_t rd = recv(c, req, sizeof(req) - 1, 0);
                if (rd > 0) {
                        req[rd] = '\0';
                        char method[16] = {0};
                        char path[1024] = {0};
                        sscanf(req, "%15s %1023s", method, path);

                        const char *host = "127.0.0.1";
                        const char *host_hdr = strcasestr(req, "\r\nHost:");
                        char host_buf[512] = {0};
                        if (host_hdr) {
                                host_hdr += 7;
                                while (*host_hdr == ' ') host_hdr++;
                                const char *host_end = strstr(host_hdr, "\r\n");
                                size_t hn = host_end ? (size_t)(host_end - host_hdr) : strlen(host_hdr);
                                if (hn >= sizeof(host_buf)) hn = sizeof(host_buf) - 1;
                                memcpy(host_buf, host_hdr, hn);
                                host_buf[hn] = '\0';
                                char *port_sep = strchr(host_buf, ':');
                                if (port_sep) *port_sep = '\0';
                                if (host_buf[0]) host = host_buf;
                        }

                        char location[1600] = {0};
                        if (th->https_port == 443) {
                                snprintf(location, sizeof(location), "https://%s%s", host, path[0] ? path : "/");
                        } else {
                                snprintf(location, sizeof(location), "https://%s:%d%s", host, th->https_port, path[0] ? path : "/");
                        }

                        char response[2200] = {0};
                        int n = snprintf(response, sizeof(response),
                                         "HTTP/1.1 308 Permanent Redirect\r\n"
                                         "Connection: close\r\n"
                                         "Location: %s\r\n"
                                         "Content-Length: 0\r\n\r\n",
                                         location);
                        if (n > 0) send(c, response, (size_t)n, 0);
                }
                close(c);
        }

        close(sck);
        return nullptr;
}

/**
 * @brief Allocate and wire up a https_server with its CLI, monitoring, redirect and worker structs.
 *
 * calloc()s the server plus its CLI, monitoring and redirect thread wrappers, links the
 * back-references, determines the online CPU count, sizes the worker-pool capacity (CPU
 * count minus two, but at least one), allocates the worker array, and points each worker
 * at the shared running flag and server address.
 *
 * @return A newly allocated @ref https_server; ownership passes to the caller.
 * @note Allocation failures are not checked.
 */
static struct https_server * server_create(void) {
        struct https_server *srv = (struct https_server *)calloc(1, sizeof(struct https_server));
        srv->cli_thrd = (struct cli_thread *)calloc(1, sizeof(struct cli_thread));
        srv->cli_thrd->srv = srv;
        srv->mon_thrd = (struct monitoring_thread *)calloc(1, sizeof(struct monitoring_thread));
        srv->mon_thrd->srv = srv;
        srv->redir_thrd = (struct http_redirect_thread *)calloc(1, sizeof(struct http_redirect_thread));
        srv->redir_thrd->srv_running = &srv->running;
        srv->mon_thrd->cores_avail = sysconf(_SC_NPROCESSORS_ONLN);
        srv->worker_thrds_capacity = (srv->mon_thrd->cores_avail >= 3) ? (srv->mon_thrd->cores_avail - 2) : 1;
        srv->worker_thrds = (struct worker_thread *)calloc(srv->worker_thrds_capacity, sizeof(struct worker_thread));
        for (uint_fast8_t i = 0; i < srv->worker_thrds_capacity; i++) {
                (srv->worker_thrds + i)->srv_running = &srv->running;
                (srv->worker_thrds + i)->srv_isa = &srv->isa;
        }
        return srv;
}

int_fast8_t https_ipv4_server_start(const char * const addr) {
        struct https_server *srv = server_create();
        srv->isa.sin_addr.s_addr = inet_addr(addr);
        const char *port_env = getenv("SCHOOLMONEY_SERVER_PORT");
        int port_num = port_env ? atoi(port_env) : HTTPS_DEFAULT_PORT;
        if (port_num <= 0) {
                port_num = HTTPS_DEFAULT_PORT;
        }
        srv->isa.sin_port = htons((in_port_t)port_num);
        srv->isa.sin_family = AF_INET;

        const char *http_port_env = getenv("SCHOOLMONEY_HTTP_REDIRECT_PORT");
        int http_port = http_port_env ? atoi(http_port_env) : 80;
        if (http_port <= 0) http_port = 80;
        srv->redir_thrd->isa.sin_family = AF_INET;
        srv->redir_thrd->isa.sin_addr.s_addr = inet_addr(addr);
        srv->redir_thrd->isa.sin_port = htons((in_port_t)http_port);
        srv->redir_thrd->https_port = (in_port_t)port_num;

        printf("\n");
        printf("============================================================\n");
        printf("  SchoolMoney server starting\n");
        printf("  ----------------------------------------------------------\n");
        printf("  HTTPS    : https://%s:%d\n", addr, port_num);
        printf("  HTTP     : http://%s:%d  (308 redirect -> HTTPS)\n", addr, http_port);
        printf("  TLS cert : backend/.certificates/cert.pem\n");
        printf("  Database : %s@%s:%s/%s\n",
               getenv("DB_USER") ? getenv("DB_USER") : "schoolmoney_user",
               getenv("DB_HOST") ? getenv("DB_HOST") : "localhost",
               getenv("DB_PORT") ? getenv("DB_PORT") : "5432",
               getenv("DB_NAME") ? getenv("DB_NAME") : "schoolmoney");
        printf("  Requests : logged to ./server.log\n");
        printf("============================================================\n\n");
        fflush(stdout);

        atomic_store(&srv->running, true);
        atomic_store(&srv->cli_thrd->tdd.state, THREAD_STARTING);
        pthread_create(&srv->cli_thrd->tdd.t_id, nullptr, server_cli_thrd, srv->cli_thrd);

        atomic_store(&srv->mon_thrd->tdd.state, THREAD_STARTING);
        pthread_create(&srv->mon_thrd->tdd.t_id, nullptr, server_monitoring_thrd, srv->mon_thrd);

        atomic_store(&srv->redir_thrd->tdd.state, THREAD_STARTING);
        pthread_create(&srv->redir_thrd->tdd.t_id, nullptr, server_http_redirect_thrd, srv->redir_thrd);

        pthread_join(srv->cli_thrd->tdd.t_id, nullptr);
        pthread_join(srv->mon_thrd->tdd.t_id, nullptr);
        pthread_cancel(srv->redir_thrd->tdd.t_id);
        pthread_join(srv->redir_thrd->tdd.t_id, nullptr);

        return 0;
}