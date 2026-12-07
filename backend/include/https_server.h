/**
 * @file https_server.h
 * @brief Public interface of the SchoolMoney io_uring + OpenSSL HTTPS server module.
 *
 * Declares the request/response value types exchanged with endpoint handlers and
 * the two entry points used to configure and run the server: register endpoint
 * handlers with https_ipv4_server_add_endpoint(), then start the (blocking)
 * multi-threaded server loop with https_ipv4_server_start().
 *
 * The implementation (src/https_server.c) is a from-scratch, multi-threaded
 * HTTPS/TLS 1.3 server: each worker thread drives its own io_uring instance and
 * OpenSSL memory BIOs, terminates TLS, parses HTTP/1.1 requests, dispatches them
 * to the best-matching registered endpoint, and otherwise serves static files
 * from the frontend build directory (with SPA index.html fallback).
 *
 * @see https_ipv4_server_add_endpoint
 * @see https_ipv4_server_start
 */
#ifndef HTTPS_SERVER_H
#define HTTPS_SERVER_H

#include <stdint.h>
#include <stddef.h>

/**
 * @brief Parsed, read-only view of a single incoming HTTP request passed to an endpoint handler.
 *
 * All fields are populated and owned by the server; they point into per-connection
 * scratch buffers and are valid only for the duration of the handler call. The
 * handler must not modify or free any of them.
 */
struct http_request {
        /** HTTP method token, NUL-terminated (e.g. "GET", "POST", "PATCH", "DELETE"). */
        const char *method;
        /** Request target including any query string, NUL-terminated (e.g. "/api/v1/clubs/123?member_only=1"). */
        const char *path;
        /** Pointer to the request body bytes (may be binary); empty string "" when there is no body. Use @ref body_len for the length. */
        const char *body;
        /** Length in bytes of @ref body; 0 when the request has no body. */
        size_t body_len;
        /** Value of the request Content-Type header, or NULL if the header was absent. */
        const char *content_type;
        /** Value of the request Cookie header, or NULL if the header was absent. */
        const char *cookie;
};

/**
 * @brief Response an endpoint handler fills in; the server serializes it into an HTTP/1.1 reply.
 *
 * The server pre-initializes @ref content_type to "text/plain" and @ref status_code
 * to 200 before invoking the handler; the handler overwrites whichever fields it needs.
 * Ownership of the heap fields (@ref body and @ref extra_headers) transfers to the
 * server, which frees them with free() after sending.
 *
 * @note The @ref body field selects one of two response modes; see its description.
 */
struct http_response {
        /**
         * Response payload, interpreted in one of two ways:
         *  - In-memory mode: a heap buffer of @ref body_len bytes; the server sends it and then frees it.
         *  - Static-file mode: when @ref body_len is 0 and @c body is non-NULL, @c body is instead
         *    treated as a NUL-terminated filesystem path that the server opens, streams to the client,
         *    and frees (a 500 is returned if the file cannot be opened).
         * A NULL @c body yields an empty response body. Must be allocated with malloc/strdup so the server can free() it.
         */
        char *body;
        /** Number of bytes in @ref body for in-memory mode; leaving it 0 with a non-NULL @ref body selects static-file mode. */
        size_t body_len;
        /** MIME type for the Content-Type header (e.g. "application/json"). Not freed by the server; defaults to "text/plain". */
        const char *content_type;
        /** HTTP status code to return; defaults to 200. Only 201/400/404/500 map to specific reason phrases, all others send "OK". */
        int status_code;
        /** Optional extra raw header lines (each ending in "\r\n"), or NULL. Heap-allocated; the server sends then frees it. In-memory mode only. */
        char *extra_headers;
};

/**
 * @brief Create and run the multi-threaded io_uring/OpenSSL HTTPS server (blocking call).
 *
 * Binds an IPv4 listening socket and starts the supporting threads: an interactive
 * CLI thread ("status"/"quit" commands), a monitoring/autoscaling thread that spawns
 * io_uring worker threads, and an HTTP->HTTPS redirect thread (answers plain HTTP with
 * 308 redirects to HTTPS). The HTTPS port is taken from the SchoolMoney_SERVER_PORT environment
 * variable (default 443) and the HTTP redirect port from SchoolMoney_HTTP_REDIRECT_PORT (default 80).
 * TLS certificate and key are loaded from backend/.certificates/cert.pem and key.pem.
 * The call blocks the caller until the server is told to shut down (e.g. CLI "quit").
 *
 * All endpoints must be registered with https_ipv4_server_add_endpoint() before calling this.
 *
 * @param addr NUL-terminated dotted-quad IPv4 address to bind, parsed with inet_addr()
 *             (e.g. "0.0.0.0" to listen on all interfaces).
 * @return 0 on normal shutdown. Fatal per-worker setup failures (socket/bind/listen,
 *         io_uring init, TLS cert/key load) are reported on stderr and stop the server;
 *         the function itself currently always returns 0.
 * @note Blocks the calling thread for the server's entire lifetime.
 * @see https_ipv4_server_add_endpoint
 */
int_fast8_t https_ipv4_server_start(const char * const addr);

/**
 * @brief Register a request handler for an endpoint path pattern.
 *
 * Appends an entry to the server's global endpoint table (fixed capacity of 64). For each
 * incoming request the server scores every registered pattern against the request path
 * (the query string is excluded from matching) and dispatches to the highest-scoring
 * pattern; longer / more literal matches win. Pattern syntax:
 *  - literal characters must match the path exactly;
 *  - a @c {name} placeholder matches exactly one non-empty path segment (up to the next '/');
 *  - a trailing @c * matches any remaining suffix.
 * For example "/api/v1/clubs/{uuid}/settings" is preferred over "/api/v1/clubs/{uuid}", and
 * "/api/v1/users/\*" matches "/api/v1/users/\<id\>".
 *
 * @param endpoint NUL-terminated pattern string. It is copied into the table (truncated to
 *                 255 characters), so the caller need not keep it alive afterwards.
 * @param handle   Handler callback invoked as handle(req, res): it reads the parsed
 *                 const struct http_request and fills the struct http_response. The handler's
 *                 int return value is currently ignored by the server; handlers conventionally return 0.
 * @return 0 on success.
 * @warning Not thread-safe and performs no capacity, bounds, or duplicate checking. Register
 *          all endpoints once at startup, before calling https_ipv4_server_start(); at most
 *          64 endpoints are supported.
 * @see https_ipv4_server_start
 */
int_fast8_t https_ipv4_server_add_endpoint(const char * const endpoint, int (*handle)(const struct http_request *req, struct http_response *res));

#endif