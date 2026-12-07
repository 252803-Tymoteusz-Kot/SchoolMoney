/**
 * @file schoolmoney_srv.c
 * @brief REST API and HTTP service layer for the SchoolMoney backend.
 *
 * Dispatches requests to handlers, manages sessions, enforces authorization,
 * calls the database layer (db_api), and formats JSON responses.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <ctype.h>
#include <time.h>
#include <cjson/cJSON.h>
#include <openssl/rand.h>

#include "https_server.h"
#include "db_api.h"

#define SESSION_COOKIE_NAME "schoolmoney_session"
static const int SESSION_COOKIE_MAX_AGE_SECONDS = 12 * 3600;

/* =========================================================================
 * Response & JSON Helpers
 * ========================================================================= */

static void send_cjson(struct http_response *res, cJSON *root, int status_code) {
    if (!root) {
        res->status_code = 500;
        res->content_type = "application/json";
        res->body = strdup("{\"error\":\"Internal Server Error\"}");
        res->body_len = strlen(res->body);
        return;
    }
    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    res->status_code = status_code;
    res->content_type = "application/json";
    res->body = json_str;
    res->body_len = json_str ? strlen(json_str) : 0;
}

static void send_error(struct http_response *res, int status_code, const char *message) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "error", message ? message : "Error");
    send_cjson(res, root, status_code);
}

static void send_db_error(struct http_response *res) {
    const char *err = db_api_last_error();
    int code = 500;
    if (db_api_errno == DB_API_ERR_NOT_FOUND) code = 404;
    else if (db_api_errno == DB_API_ERR_BAD_INPUT) code = 400;
    else if (db_api_errno == DB_API_ERR_UNAUTHORIZED) code = 401;
    else if (db_api_errno == DB_API_ERR_FORBIDDEN) code = 403;

    send_error(res, code, (err && err[0]) ? err : "Database operation failed");
}

static cJSON *parse_json_body(const struct http_request *req) {
    if (!req || !req->body || req->body_len == 0) return NULL;
    return cJSON_ParseWithLength(req->body, req->body_len);
}

/* =========================================================================
 * Path & Query Helpers
 * ========================================================================= */

static bool extract_path_param(const char *path, const char *prefix, char *out, size_t out_size) {
    if (!path || !prefix || !out || out_size == 0) return false;
    out[0] = '\0';

    const char *p = strstr(path, prefix);
    if (!p) return false;
    p += strlen(prefix);

    size_t i = 0;
    while (*p && *p != '/' && *p != '?' && i + 1 < out_size) {
        out[i++] = *p++;
    }
    out[i] = '\0';
    return i > 0;
}

static bool extract_two_path_params(const char *path, const char *prefix, const char *middle,
                                    char *out1, size_t size1, char *out2, size_t size2) {
    if (!path || !prefix || !middle || !out1 || !out2) return false;
    out1[0] = '\0';
    out2[0] = '\0';

    const char *p = strstr(path, prefix);
    if (!p) return false;
    p += strlen(prefix);

    const char *m = strstr(p, middle);
    if (!m) return false;

    size_t len1 = m - p;
    if (len1 == 0 || len1 >= size1) return false;
    strncpy(out1, p, len1);
    out1[len1] = '\0';

    p = m + strlen(middle);
    size_t i = 0;
    while (*p && *p != '/' && *p != '?' && i + 1 < size2) {
        out2[i++] = *p++;
    }
    out2[i] = '\0';
    return i > 0;
}

/* True when `path` contains `/segment` as a whole path segment (followed by end, '/' or '?').
 * Unlike a bare strstr(path, "/pay") it does not also match "/payout". */
static bool path_has_segment(const char *path, const char *segment) {
    if (!path || !segment) return false;
    size_t len = strlen(segment);
    for (const char *p = strchr(path, '/'); p; p = strchr(p + 1, '/')) {
        if (strncmp(p + 1, segment, len) == 0) {
            char end = p[1 + len];
            if (end == '\0' || end == '/' || end == '?') return true;
        }
    }
    return false;
}

static bool get_query_param(const char *path, const char *key, char *out, size_t out_size) {
    if (!path || !key || !out || out_size == 0) return false;
    out[0] = '\0';

    const char *q = strchr(path, '?');
    if (!q) return false;
    q++;

    size_t key_len = strlen(key);
    while (*q) {
        if (strncmp(q, key, key_len) == 0 && q[key_len] == '=') {
            q += key_len + 1;
            size_t i = 0;
            while (*q && *q != '&' && i + 1 < out_size) {
                out[i++] = *q++;
            }
            out[i] = '\0';
            return true;
        }
        q = strchr(q, '&');
        if (!q) break;
        q++;
    }
    return false;
}

/* =========================================================================
 * Authentication & Cookie Helpers
 * ========================================================================= */

static bool extract_session_token(const char *cookie_header, char *out_token, size_t out_size) {
    if (!cookie_header || !out_token || out_size == 0) return false;
    out_token[0] = '\0';

    /* Walk the "name=value; name2=value2" pairs and match the cookie NAME exactly.
     * A plain strstr("session_id=") also matched foreign cookies such as
     * "jupyter_session_id=..." that browsers send to every localhost port. */
    static const char *const names[] = { SESSION_COOKIE_NAME, "session_id" };
    for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
        size_t name_len = strlen(names[n]);
        const char *p = cookie_header;
        while (*p) {
            while (*p == ' ' || *p == ';') p++;
            if (strncmp(p, names[n], name_len) == 0 && p[name_len] == '=') {
                const char *start = p + name_len + 1;
                size_t i = 0;
                while (start[i] && start[i] != ';' && start[i] != '\r' && start[i] != '\n' && i + 1 < out_size) {
                    out_token[i] = start[i];
                    i++;
                }
                out_token[i] = '\0';
                if (i > 0) return true;
            }
            const char *next = strchr(p, ';');
            if (!next) break;
            p = next + 1;
        }
    }
    return false;
}

/* Cryptographically random session token (48 hex chars). */
static void make_session_token(char *out, size_t out_size) {
    unsigned char raw[24];
    if (RAND_bytes(raw, sizeof(raw)) != 1) {
        /* extremely unlikely; fall back to a time/rand mix so login still works */
        for (size_t i = 0; i < sizeof(raw); i++) raw[i] = (unsigned char)(rand() ^ (time(NULL) >> (i % 8)));
    }
    size_t pos = 0;
    for (size_t i = 0; i < sizeof(raw) && pos + 2 < out_size; i++) pos += (size_t)snprintf(out + pos, out_size - pos, "%02x", raw[i]);
    out[pos] = 0;
}

static char *make_cookie_header(const char *token, int max_age) {
    char header_buf[512];
    if (token && token[0] && max_age > 0) {
        snprintf(header_buf, sizeof(header_buf),
                 "Set-Cookie: " SESSION_COOKIE_NAME "=%s; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=%d\r\n",
                 token, max_age);
    } else {
        /* Clear both the current and the legacy cookie name. */
        snprintf(header_buf, sizeof(header_buf),
                 "Set-Cookie: " SESSION_COOKIE_NAME "=; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=0\r\n"
                 "Set-Cookie: session_id=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0\r\n");
    }
    return strdup(header_buf);
}

static bool resolve_user(const struct http_request *req, char *user_uuid, size_t size) {
    if (!req || !user_uuid || size == 0) return false;
    user_uuid[0] = '\0';

    char token[256] = {0};
    if (req->cookie && extract_session_token(req->cookie, token, sizeof(token))) {
        char *uid = db_api_get_user_uuid_for_session(token, true);
        if (uid && uid[0]) {
            strncpy(user_uuid, uid, size - 1);
            user_uuid[size - 1] = '\0';
            free(uid);
            return true;
        }
        if (uid) free(uid);
    }
    return false;
}

/** @brief Resolves the caller and rejects administrators with 403. The administrator only manages
 * user accounts: no classes, collections, reports or bank accounts (wallet). */
static bool resolve_non_admin(const struct http_request *req, struct http_response *res,
                              char *user_uuid, size_t size, const char *admin_message) {
    if (!resolve_user(req, user_uuid, size)) {
        send_error(res, 401, "Unauthorized");
        return false;
    }
    if (db_api_is_admin(user_uuid)) {
        send_error(res, 403, admin_message);
        return false;
    }
    return true;
}

#define ADMIN_NO_WALLET "Administrator nie posiada rachunku wirtualnego ani rzeczywistego"
#define ADMIN_NO_CLASSES "Administrator nie ma wglądu w klasy"
#define ADMIN_NO_COLLECTIONS "Administrator nie ma dostępu do zbiórek"
#define ADMIN_NO_REPORTS "Administrator nie ma dostępu do raportów"

/* =========================================================================
 * Endpoint Handlers
 * ========================================================================= */

/* GET /api/v1/specification */
static int api_v1_specification(const struct http_request *req, struct http_response *res) {
    FILE *f = fopen("api/SchoolMoney_API_1.0.0_onefile.json", "rb");
    if (!f) f = fopen("api/SchoolMoney_API_1.0.0.json", "rb");

    if (!f) {
        send_error(res, 404, "Specification file not found");
        return 0;
    }

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc(len + 1);
    if (!buf) {
        fclose(f);
        send_error(res, 500, "Memory allocation error");
        return 0;
    }

    size_t read_bytes = fread(buf, 1, len, f);
    buf[read_bytes] = '\0';
    fclose(f);

    res->status_code = 200;
    res->content_type = "application/json";
    res->body = buf;
    res->body_len = read_bytes;
    return 0;
}

/* GET /api/v1/database */
static int api_v1_database(const struct http_request *req, struct http_response *res) {
    FILE *f = fopen("database/SchoolMoney_Database_1.0.0.json", "rb");
    if (!f) f = fopen("database/SchoolMoney_DB_1.0.0.json", "rb");

    if (!f) {
        send_error(res, 404, "Database schema file not found");
        return 0;
    }

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc(len + 1);
    if (!buf) {
        fclose(f);
        send_error(res, 500, "Memory allocation error");
        return 0;
    }

    size_t read_bytes = fread(buf, 1, len, f);
    buf[read_bytes] = '\0';
    fclose(f);

    res->status_code = 200;
    res->content_type = "application/json";
    res->body = buf;
    res->body_len = read_bytes;
    return 0;
}

/* GET /api/v1/documentation */
static int api_v1_documentation(const struct http_request *req, struct http_response *res) {
    FILE *f = fopen("docs/DOCUMENTATION.md", "rb");
    if (!f) f = fopen("README.md", "rb");

    if (!f) {
        send_error(res, 404, "Documentation file not found");
        return 0;
    }

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc(len + 1);
    if (!buf) {
        fclose(f);
        send_error(res, 500, "Memory allocation error");
        return 0;
    }

    size_t read_bytes = fread(buf, 1, len, f);
    buf[read_bytes] = '\0';
    fclose(f);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "markdown", buf);
    free(buf);
    send_cjson(res, root, 200);
    return 0;
}

/* POST /api/v1/auth/register */
static int api_v1_auth_register(const struct http_request *req, struct http_response *res) {
    if (strcmp(req->method, "POST") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }

    cJSON *body = parse_json_body(req);
    if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

    const char *email = cJSON_GetStringValue(cJSON_GetObjectItem(body, "email"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItem(body, "password"));
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "name"));
    const char *surname = cJSON_GetStringValue(cJSON_GetObjectItem(body, "surname"));
    const char *phone = cJSON_GetStringValue(cJSON_GetObjectItem(body, "phone"));
    const char *avatar_url = cJSON_GetStringValue(cJSON_GetObjectItem(body, "avatar_url"));
    const char *external_iban = cJSON_GetStringValue(cJSON_GetObjectItem(body, "external_iban"));

    if (!email || !password || !name || !surname) {
        cJSON_Delete(body);
        send_error(res, 400, "Missing required fields: email, password, name, surname");
        return 0;
    }

    cJSON *user = db_api_register_user(email, password, name, surname, phone, avatar_url, external_iban);
    cJSON_Delete(body);
    if (!user) { send_db_error(res); return 0; }

    /* Auto-login upon registration */
    const char *uid = cJSON_GetStringValue(cJSON_GetObjectItem(user, "id"));
    char token[64];
    make_session_token(token, sizeof(token));
    db_api_create_session(uid, token, SESSION_COOKIE_MAX_AGE_SECONDS);
    res->extra_headers = make_cookie_header(token, SESSION_COOKIE_MAX_AGE_SECONDS);

    cJSON_AddStringToObject(user, "token", token);
    send_cjson(res, user, 201);
    return 0;
}

/* POST /api/v1/auth/login */
static int api_v1_auth_login(const struct http_request *req, struct http_response *res) {
    if (strcmp(req->method, "POST") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }

    cJSON *body = parse_json_body(req);
    if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

    const char *email = cJSON_GetStringValue(cJSON_GetObjectItem(body, "email"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItem(body, "password"));

    if (!email || !password) {
        cJSON_Delete(body);
        send_error(res, 400, "Missing email or password");
        return 0;
    }

    cJSON *user = db_api_login_user(email, password);
    cJSON_Delete(body);
    if (!user) { send_db_error(res); return 0; }

    const char *uid = cJSON_GetStringValue(cJSON_GetObjectItem(user, "id"));
    char token[64];
    make_session_token(token, sizeof(token));
    db_api_create_session(uid, token, SESSION_COOKIE_MAX_AGE_SECONDS);
    res->extra_headers = make_cookie_header(token, SESSION_COOKIE_MAX_AGE_SECONDS);

    cJSON_AddStringToObject(user, "token", token);
    send_cjson(res, user, 200);
    return 0;
}

/* POST /api/v1/auth/logout */
static int api_v1_auth_logout(const struct http_request *req, struct http_response *res) {
    char token[256] = {0};
    if (req->cookie && extract_session_token(req->cookie, token, sizeof(token))) {
        db_api_delete_session(token);
    }
    res->extra_headers = make_cookie_header(NULL, 0);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "success", true);
    send_cjson(res, root, 200);
    return 0;
}

/* GET, PUT /api/v1/me */
static int api_v1_me(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_user(req, user_uuid, sizeof(user_uuid))) {
        send_error(res, 401, "Unauthorized");
        return 0;
    }

    if (strcmp(req->method, "GET") == 0) {
        cJSON *user = db_api_get_user(user_uuid);
        if (!user) { send_db_error(res); return 0; }
        send_cjson(res, user, 200);
        return 0;
    } else if (strcmp(req->method, "PUT") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "name"));
        const char *surname = cJSON_GetStringValue(cJSON_GetObjectItem(body, "surname"));
        const char *phone = cJSON_GetStringValue(cJSON_GetObjectItem(body, "phone"));
        const char *avatar_url = cJSON_GetStringValue(cJSON_GetObjectItem(body, "avatar_url"));
        const char *external_iban = cJSON_GetStringValue(cJSON_GetObjectItem(body, "external_iban"));
        if (db_api_is_admin(user_uuid)) external_iban = NULL; /* administrator has no bank account */

        cJSON *updated = db_api_update_user(user_uuid, name, surname, phone, avatar_url, external_iban);
        cJSON_Delete(body);
        if (!updated) { send_db_error(res); return 0; }
        send_cjson(res, updated, 200);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/* GET /api/v1/wallet */
static int api_v1_wallet(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_WALLET)) return 0;

    if (strcmp(req->method, "GET") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }

    cJSON *w = db_api_get_wallet(user_uuid);
    if (!w) { send_db_error(res); return 0; }
    send_cjson(res, w, 200);
    return 0;
}

/* POST /api/v1/wallet/topup */
static int api_v1_wallet_topup(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_WALLET)) return 0;

    if (strcmp(req->method, "POST") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }

    cJSON *body = parse_json_body(req);
    if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

    cJSON *amt_item = cJSON_GetObjectItem(body, "amount");
    double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;
    cJSON_Delete(body);

    if (amount <= 0) { send_error(res, 400, "Amount must be greater than 0"); return 0; }

    cJSON *resp = db_api_wallet_topup(user_uuid, amount);
    if (!resp) { send_db_error(res); return 0; }
    send_cjson(res, resp, 200);
    return 0;
}

/* POST /api/v1/wallet/external-transfer */
static int api_v1_wallet_external_transfer(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_WALLET)) return 0;

    if (strcmp(req->method, "POST") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }

    cJSON *body = parse_json_body(req);
    if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

    cJSON *amt_item = cJSON_GetObjectItem(body, "amount");
    double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;
    const char *dest_iban = cJSON_GetStringValue(cJSON_GetObjectItem(body, "destination_iban"));

    cJSON *resp = db_api_wallet_external_transfer(user_uuid, amount, dest_iban);
    cJSON_Delete(body);
    if (!resp) { send_db_error(res); return 0; }
    send_cjson(res, resp, 200);
    return 0;
}

/* GET, POST /api/v1/children */
static int api_v1_children(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_user(req, user_uuid, sizeof(user_uuid))) {
        send_error(res, 401, "Unauthorized");
        return 0;
    }

    if (strcmp(req->method, "GET") == 0) {
        cJSON *arr = db_api_get_children_for_parent(user_uuid);
        if (!arr) { send_db_error(res); return 0; }
        send_cjson(res, arr, 200);
        return 0;
    } else if (strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *first_name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "first_name"));
        const char *last_name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "last_name"));
        const char *avatar_url = cJSON_GetStringValue(cJSON_GetObjectItem(body, "avatar_url"));
        const char *birth_date = cJSON_GetStringValue(cJSON_GetObjectItem(body, "birth_date"));

        if (!first_name || !last_name || !birth_date) {
            cJSON_Delete(body);
            send_error(res, 400, "Missing required fields: first_name, last_name, birth_date");
            return 0;
        }

        cJSON *ch = db_api_add_child(user_uuid, first_name, last_name, avatar_url, birth_date);
        cJSON_Delete(body);
        if (!ch) { send_db_error(res); return 0; }
        send_cjson(res, ch, 201);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/* GET, PUT, DELETE /api/v1/children/{uuid} */
static int api_v1_children_uuid(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_user(req, user_uuid, sizeof(user_uuid))) {
        send_error(res, 401, "Unauthorized");
        return 0;
    }

    char child_uuid[128];
    if (!extract_path_param(req->path, "/api/v1/children/", child_uuid, sizeof(child_uuid))) {
        send_error(res, 400, "Missing child UUID in path");
        return 0;
    }

    /* Sub-route check: /api/v1/children/{uuid}/join-class */
    if (strstr(req->path, "/join-class")) {
        if (strcmp(req->method, "POST") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *code = cJSON_GetStringValue(cJSON_GetObjectItem(body, "access_code"));
        cJSON *own = db_api_get_child(child_uuid);
        const char *owner = own ? cJSON_GetStringValue(cJSON_GetObjectItem(own, "parent_id")) : NULL;
        bool is_own = owner && strcmp(owner, user_uuid) == 0;
        if (own) cJSON_Delete(own);
        if (!is_own) {
            cJSON_Delete(body);
            send_error(res, 403, "Do klasy możesz zapisać tylko własne dziecko");
            return 0;
        }
        cJSON *resp = db_api_join_class_by_code(child_uuid, code);
        cJSON_Delete(body);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    if (strcmp(req->method, "GET") == 0) {
        cJSON *ch = db_api_get_child(child_uuid);
        if (!ch) { send_db_error(res); return 0; }
        send_cjson(res, ch, 200);
        return 0;
    } else if (strcmp(req->method, "PUT") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *first_name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "first_name"));
        const char *last_name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "last_name"));
        const char *avatar_url = cJSON_GetStringValue(cJSON_GetObjectItem(body, "avatar_url"));
        const char *birth_date = cJSON_GetStringValue(cJSON_GetObjectItem(body, "birth_date"));

        cJSON *ch = db_api_update_child(child_uuid, user_uuid, first_name, last_name, avatar_url, birth_date);
        cJSON_Delete(body);
        if (!ch) { send_db_error(res); return 0; }
        send_cjson(res, ch, 200);
        return 0;
    } else if (strcmp(req->method, "DELETE") == 0) {
        bool ok = db_api_delete_child(child_uuid, user_uuid);
        if (!ok) { send_db_error(res); return 0; }
        cJSON *resp = cJSON_CreateObject();
        cJSON_AddBoolToObject(resp, "success", true);
        send_cjson(res, resp, 200);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/** @brief GET, POST /api/v1/classes
 * Every parent may create a class (Teams-like). The creator owns the class and either becomes
 * its treasurer right away ("become_treasurer": true, default) or appoints one later. */
static int api_v1_classes(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_CLASSES)) return 0;

    if (strcmp(req->method, "GET") == 0) {
        cJSON *arr = db_api_get_classes_for_user(user_uuid);
        if (!arr) { send_db_error(res); return 0; }
        send_cjson(res, arr, 200);
        return 0;
    } else if (strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "name"));
        const char *school = cJSON_GetStringValue(cJSON_GetObjectItem(body, "school_name"));
        const char *desc = cJSON_GetStringValue(cJSON_GetObjectItem(body, "description"));
        const char *code = cJSON_GetStringValue(cJSON_GetObjectItem(body, "access_code"));
        cJSON *bt = cJSON_GetObjectItem(body, "become_treasurer");
        bool become_treasurer = !bt || cJSON_IsTrue(bt);

        if (!name || !name[0]) {
            cJSON_Delete(body);
            send_error(res, 400, "Wymagane pole: name");
            return 0;
        }

        cJSON *cl = db_api_create_class(user_uuid, become_treasurer, name, school, desc, code);
        cJSON_Delete(body);
        if (!cl) { send_db_error(res); return 0; }
        send_cjson(res, cl, 201);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/* GET, PUT /api/v1/classes/{uuid} and sub-actions */
static int api_v1_classes_uuid(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_CLASSES)) return 0;

    char class_uuid[128];
    if (!extract_path_param(req->path, "/api/v1/classes/", class_uuid, sizeof(class_uuid))) {
        send_error(res, 400, "Missing class UUID");
        return 0;
    }

    /* Sub-route: POST /api/v1/classes/{uuid}/treasurer  body: {"user_id": "..."} (class owner only) */
    if (path_has_segment(req->path, "treasurer")) {
        if (strcmp(req->method, "POST") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }
        const char *new_t = cJSON_GetStringValue(cJSON_GetObjectItem(body, "user_id"));
        cJSON *cl = db_api_set_class_treasurer(class_uuid, user_uuid, new_t);
        cJSON_Delete(body);
        if (!cl) { send_db_error(res); return 0; }
        send_cjson(res, cl, 200);
        return 0;
    }

    /* The class owner (creator) and the treasurer manage enrollments. */
    bool manager = db_api_is_treasurer_of_class(user_uuid, class_uuid) || db_api_is_class_owner(user_uuid, class_uuid);

    /* Sub-route: /api/v1/classes/{uuid}/children */
    if (strstr(req->path, "/children")) {
        /* Parse into separate buffers: on failure extract_two_path_params() clears its
         * outputs, which would wipe class_uuid for plain GET /classes/{uuid}/children. */
        char sub_class_uuid[128] = {0};
        char child_uuid[128] = {0};
        if (extract_two_path_params(req->path, "/api/v1/classes/", "/children/", sub_class_uuid, sizeof(sub_class_uuid), child_uuid, sizeof(child_uuid))) {
            strcpy(class_uuid, sub_class_uuid);
            if (strstr(req->path, "/approve") && strcmp(req->method, "POST") == 0) {
                if (!manager) {
                    send_error(res, 403, "Zgłoszenia zatwierdza skarbnik lub założyciel klasy");
                    return 0;
                }
                bool ok = db_api_approve_child_in_class(class_uuid, child_uuid);
                cJSON *resp = cJSON_CreateObject();
                cJSON_AddBoolToObject(resp, "success", ok);
                send_cjson(res, resp, ok ? 200 : 500);
                return 0;
            } else if (strstr(req->path, "/reject") && strcmp(req->method, "POST") == 0) {
                if (!manager) {
                    send_error(res, 403, "Zgłoszenia odrzuca skarbnik lub założyciel klasy");
                    return 0;
                }
                bool ok = db_api_reject_child_in_class(class_uuid, child_uuid);
                cJSON *resp = cJSON_CreateObject();
                cJSON_AddBoolToObject(resp, "success", ok);
                send_cjson(res, resp, ok ? 200 : 500);
                return 0;
            } else if (strcmp(req->method, "DELETE") == 0) {
                /* Only the class treasurer/owner or the child's own parent may unenroll. */
                bool allowed = manager;
                if (!allowed) {
                    cJSON *child = db_api_get_child(child_uuid);
                    const char *parent = child ? cJSON_GetStringValue(cJSON_GetObjectItem(child, "parent_id")) : NULL;
                    allowed = parent && strcmp(parent, user_uuid) == 0;
                    if (child) cJSON_Delete(child);
                }
                if (!allowed) {
                    send_error(res, 403, "Dziecko z klasy wypisuje skarbnik, założyciel klasy lub rodzic dziecka");
                    return 0;
                }
                bool ok = db_api_unenroll_child_from_class(class_uuid, child_uuid);
                cJSON *resp = cJSON_CreateObject();
                cJSON_AddBoolToObject(resp, "success", ok);
                send_cjson(res, resp, ok ? 200 : 500);
                return 0;
            }
        }

        if (strcmp(req->method, "GET") == 0) {
            if (!db_api_is_class_member(user_uuid, class_uuid)) {
                send_error(res, 403, "Nie należysz do tej klasy");
                return 0;
            }
            cJSON *arr = db_api_get_class_children(class_uuid);
            if (!arr) { send_db_error(res); return 0; }
            send_cjson(res, arr, 200);
            return 0;
        }
    }

    if (strcmp(req->method, "GET") == 0) {
        if (!db_api_is_class_member(user_uuid, class_uuid)) {
            send_error(res, 403, "Nie należysz do tej klasy");
            return 0;
        }
        cJSON *cl = db_api_get_class(class_uuid, user_uuid);
        if (!cl) { send_db_error(res); return 0; }
        send_cjson(res, cl, 200);
        return 0;
    } else if (strcmp(req->method, "PUT") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *name = cJSON_GetStringValue(cJSON_GetObjectItem(body, "name"));
        const char *school = cJSON_GetStringValue(cJSON_GetObjectItem(body, "school_name"));
        const char *desc = cJSON_GetStringValue(cJSON_GetObjectItem(body, "description"));
        const char *code = cJSON_GetStringValue(cJSON_GetObjectItem(body, "access_code"));

        cJSON *cl = db_api_update_class(class_uuid, user_uuid, name, school, desc, code);
        cJSON_Delete(body);
        if (!cl) { send_db_error(res); return 0; }
        send_cjson(res, cl, 200);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/* GET, POST /api/v1/collections */
static int api_v1_collections(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_COLLECTIONS)) return 0;

    if (strcmp(req->method, "GET") == 0) {
        char class_filter[128] = {0};
        char status_filter[32] = {0};
        get_query_param(req->path, "class_id", class_filter, sizeof(class_filter));
        get_query_param(req->path, "status", status_filter, sizeof(status_filter));

        cJSON *arr = db_api_get_collections(class_filter[0] ? class_filter : NULL,
                                            status_filter[0] ? status_filter : NULL,
                                            user_uuid);
        if (!arr) { send_db_error(res); return 0; }
        send_cjson(res, arr, 200);
        return 0;
    } else if (strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *class_id = cJSON_GetStringValue(cJSON_GetObjectItem(body, "class_id"));
        const char *title = cJSON_GetStringValue(cJSON_GetObjectItem(body, "title"));
        const char *description = cJSON_GetStringValue(cJSON_GetObjectItem(body, "description"));
        const char *logo_url = cJSON_GetStringValue(cJSON_GetObjectItem(body, "logo_url"));
        cJSON *amt_item = cJSON_GetObjectItem(body, "amount_per_child");
        double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;
        const char *start_date = cJSON_GetStringValue(cJSON_GetObjectItem(body, "start_date"));
        const char *end_date = cJSON_GetStringValue(cJSON_GetObjectItem(body, "end_date"));

        if (!class_id || !title || amount <= 0 || !start_date || !end_date) {
            cJSON_Delete(body);
            send_error(res, 400, "Missing required collection fields or invalid amount");
            return 0;
        }

        if (!db_api_is_treasurer_of_class(user_uuid, class_id)) {
            cJSON_Delete(body);
            send_error(res, 403, "Zbiórki tworzy tylko skarbnik klasy");
            return 0;
        }

        cJSON *col = db_api_create_collection(user_uuid, class_id, title, description, logo_url, amount, start_date, end_date);
        cJSON_Delete(body);
        if (!col) { send_db_error(res); return 0; }
        send_cjson(res, col, 201);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/* GET, PUT, POST /api/v1/collections/{uuid} and subactions */
static int api_v1_collections_uuid(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_COLLECTIONS)) return 0;

    char col_uuid[128];
    if (!extract_path_param(req->path, "/api/v1/collections/", col_uuid, sizeof(col_uuid))) {
        send_error(res, 400, "Missing collection UUID");
        return 0;
    }

    if (!db_api_can_view_collection(user_uuid, col_uuid)) {
        send_error(res, 403, "Nie należysz do klasy tej zbiórki");
        return 0;
    }

    /* Sub-routes */
    if (path_has_segment(req->path, "pay") && strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *child_id = cJSON_GetStringValue(cJSON_GetObjectItem(body, "child_id"));
        cJSON *amt_item = cJSON_GetObjectItem(body, "amount");
        double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;

        cJSON *resp = db_api_pay_collection(user_uuid, col_uuid, child_id, amount);
        cJSON_Delete(body);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    if (path_has_segment(req->path, "refund") && strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *payment_id = cJSON_GetStringValue(cJSON_GetObjectItem(body, "payment_id"));
        cJSON *resp = db_api_refund_payment(user_uuid, payment_id);
        cJSON_Delete(body);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    if (path_has_segment(req->path, "payout") && strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        cJSON *amt_item = cJSON_GetObjectItem(body, "amount");
        double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;
        const char *desc = cJSON_GetStringValue(cJSON_GetObjectItem(body, "description"));

        cJSON *resp = db_api_collection_payout(user_uuid, col_uuid, amount, desc);
        cJSON_Delete(body);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    if (path_has_segment(req->path, "deposit") && strcmp(req->method, "POST") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        cJSON *amt_item = cJSON_GetObjectItem(body, "amount");
        double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;
        const char *desc = cJSON_GetStringValue(cJSON_GetObjectItem(body, "description"));

        cJSON *resp = db_api_collection_deposit_back(user_uuid, col_uuid, amount, desc);
        cJSON_Delete(body);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    if (path_has_segment(req->path, "close") && strcmp(req->method, "POST") == 0) {
        cJSON *resp = db_api_close_collection(user_uuid, col_uuid);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    if (path_has_segment(req->path, "audit") && strcmp(req->method, "GET") == 0) {
        cJSON *audit = db_api_get_collection_audit(col_uuid);
        if (!audit) { send_db_error(res); return 0; }
        send_cjson(res, audit, 200);
        return 0;
    }

    if (path_has_segment(req->path, "invoices")) {
        if (strcmp(req->method, "GET") == 0) {
            cJSON *invs = db_api_get_collection_invoices(col_uuid);
            if (!invs) { send_db_error(res); return 0; }
            send_cjson(res, invs, 200);
            return 0;
        }
        /* Invoices are created automatically together with each payout (no manual upload). */
        send_error(res, 405, "Faktury tworzą się automatycznie przy wypłacie środków");
        return 0;
    }

    if (strcmp(req->method, "GET") == 0) {
        cJSON *col = db_api_get_collection(col_uuid);
        if (!col) { send_db_error(res); return 0; }
        send_cjson(res, col, 200);
        return 0;
    } else if (strcmp(req->method, "PUT") == 0) {
        cJSON *body = parse_json_body(req);
        if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }

        const char *title = cJSON_GetStringValue(cJSON_GetObjectItem(body, "title"));
        const char *description = cJSON_GetStringValue(cJSON_GetObjectItem(body, "description"));
        const char *logo_url = cJSON_GetStringValue(cJSON_GetObjectItem(body, "logo_url"));
        cJSON *amt_item = cJSON_GetObjectItem(body, "amount_per_child");
        double amount = (amt_item && cJSON_IsNumber(amt_item)) ? amt_item->valuedouble : 0;
        const char *start_date = cJSON_GetStringValue(cJSON_GetObjectItem(body, "start_date"));
        const char *end_date = cJSON_GetStringValue(cJSON_GetObjectItem(body, "end_date"));

        cJSON *col = db_api_update_collection(col_uuid, user_uuid, title, description, logo_url, amount, start_date, end_date);
        cJSON_Delete(body);
        if (!col) { send_db_error(res); return 0; }
        send_cjson(res, col, 200);
        return 0;
    }

    send_error(res, 405, "Method Not Allowed");
    return 0;
}

/* Reports */
static int api_v1_reports(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_non_admin(req, res, user_uuid, sizeof(user_uuid), ADMIN_NO_REPORTS)) return 0;
    if (strcmp(req->method, "GET") != 0) { send_error(res, 405, "Method Not Allowed"); return 0; }

    char target_uuid[128] = {0};

    if (extract_path_param(req->path, "/api/v1/reports/collection/", target_uuid, sizeof(target_uuid))) {
        if (!db_api_can_view_collection(user_uuid, target_uuid)) {
            send_error(res, 403, "Brak dostępu do raportu tej zbiórki");
            return 0;
        }
        cJSON *rep = db_api_report_collection(target_uuid);
        if (!rep) { send_db_error(res); return 0; }
        send_cjson(res, rep, 200);
        return 0;
    }

    if (extract_path_param(req->path, "/api/v1/reports/child/", target_uuid, sizeof(target_uuid))) {
        if (!db_api_can_view_child(user_uuid, target_uuid)) {
            send_error(res, 403, "Brak dostępu do raportu tego dziecka");
            return 0;
        }
        cJSON *rep = db_api_report_child(target_uuid);
        if (!rep) { send_db_error(res); return 0; }
        send_cjson(res, rep, 200);
        return 0;
    }

    if (extract_path_param(req->path, "/api/v1/reports/class/", target_uuid, sizeof(target_uuid))) {
        if (!db_api_is_class_member(user_uuid, target_uuid)) {
            send_error(res, 403, "Brak dostępu do raportu tej klasy");
            return 0;
        }
        cJSON *rep = db_api_report_class(target_uuid);
        if (!rep) { send_db_error(res); return 0; }
        send_cjson(res, rep, 200);
        return 0;
    }

    send_error(res, 404, "Report type not found");
    return 0;
}

/* Chat */
static int api_v1_chat(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_user(req, user_uuid, sizeof(user_uuid))) {
        send_error(res, 401, "Unauthorized");
        return 0;
    }

    /* Class chat: /api/v1/chat/classes/{uuid} */
    char class_uuid[128] = {0};
    if (extract_path_param(req->path, "/api/v1/chat/classes/", class_uuid, sizeof(class_uuid))) {
        if (db_api_is_admin(user_uuid)) {
            send_error(res, 403, "Administrator nie uczestniczy w czatach klasowych");
            return 0;
        }
        if (!db_api_is_class_member(user_uuid, class_uuid)) {
            send_error(res, 403, "Nie należysz do tej klasy");
            return 0;
        }
        if (strcmp(req->method, "GET") == 0) {
            cJSON *msgs = db_api_get_class_chat(class_uuid, 50);
            if (!msgs) { send_db_error(res); return 0; }
            send_cjson(res, msgs, 200);
            return 0;
        } else if (strcmp(req->method, "POST") == 0) {
            cJSON *body = parse_json_body(req);
            if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }
            const char *msg = cJSON_GetStringValue(cJSON_GetObjectItem(body, "message"));
            cJSON *ret = db_api_add_class_chat_message(user_uuid, class_uuid, msg);
            cJSON_Delete(body);
            if (!ret) { send_db_error(res); return 0; }
            send_cjson(res, ret, 201);
            return 0;
        }
    }

    /* Direct chat: /api/v1/chat/direct or /api/v1/chat/direct/{other_uuid} */
    char other_uuid[128] = {0};
    if (extract_path_param(req->path, "/api/v1/chat/direct/", other_uuid, sizeof(other_uuid))) {
        if (strcmp(req->method, "GET") == 0) {
            cJSON *msgs = db_api_get_direct_chat(user_uuid, other_uuid, 50);
            if (!msgs) { send_db_error(res); return 0; }
            send_cjson(res, msgs, 200);
            return 0;
        } else if (strcmp(req->method, "POST") == 0) {
            cJSON *body = parse_json_body(req);
            if (!body) { send_error(res, 400, "Invalid JSON body"); return 0; }
            const char *msg = cJSON_GetStringValue(cJSON_GetObjectItem(body, "message"));
            cJSON *ret = db_api_add_direct_chat_message(user_uuid, other_uuid, msg);
            cJSON_Delete(body);
            if (!ret) { send_db_error(res); return 0; }
            send_cjson(res, ret, 201);
            return 0;
        }
    }

    if (strcmp(req->path, "/api/v1/chat/contacts") == 0 && strcmp(req->method, "GET") == 0) {
        cJSON *contacts = db_api_get_chat_contacts(user_uuid, db_api_is_admin(user_uuid));
        if (!contacts) { send_db_error(res); return 0; }
        send_cjson(res, contacts, 200);
        return 0;
    }

    if (strcmp(req->path, "/api/v1/chat/direct") == 0 && strcmp(req->method, "GET") == 0) {
        cJSON *threads = db_api_get_direct_chat_threads(user_uuid);
        if (!threads) { send_db_error(res); return 0; }
        send_cjson(res, threads, 200);
        return 0;
    }

    send_error(res, 404, "Chat endpoint not found");
    return 0;
}

/** @brief Admin Panel - account administration only: list users and block / unblock them. */
static int api_v1_admin(const struct http_request *req, struct http_response *res) {
    char user_uuid[128];
    if (!resolve_user(req, user_uuid, sizeof(user_uuid))) {
        send_error(res, 401, "Unauthorized");
        return 0;
    }
    if (!db_api_is_admin(user_uuid)) {
        send_error(res, 403, "Administrator access required");
        return 0;
    }

    /* /api/v1/admin/users */
    if (strcmp(req->path, "/api/v1/admin/users") == 0 && strcmp(req->method, "GET") == 0) {
        cJSON *users = db_api_admin_get_users();
        if (!users) { send_db_error(res); return 0; }
        send_cjson(res, users, 200);
        return 0;
    }

    /* /api/v1/admin/users/{uuid}/toggle-block */
    char target_user[128] = {0};
    if (extract_path_param(req->path, "/api/v1/admin/users/", target_user, sizeof(target_user)) &&
        strstr(req->path, "/toggle-block") && strcmp(req->method, "POST") == 0) {
        cJSON *resp = db_api_admin_toggle_block_user(target_user);
        if (!resp) { send_db_error(res); return 0; }
        send_cjson(res, resp, 200);
        return 0;
    }

    send_error(res, 404, "Admin endpoint not found");
    return 0;
}

/* =========================================================================
 * Main Server Entry Point
 * ========================================================================= */

int main(void) {
    srand((unsigned int)time(NULL));

    printf("[SchoolMoney] Checking database connection...\n");
    if (!db_api_init()) {
        fprintf(stderr, "[SchoolMoney] Warning: Database connection failed on startup: %s\n", db_api_last_error());
    } else {
        printf("[SchoolMoney] Database connection OK\n");
    }

    /* Register REST API Endpoints */
    https_ipv4_server_add_endpoint("/api/v1/specification", api_v1_specification);
    https_ipv4_server_add_endpoint("/api/specification", api_v1_specification);
    https_ipv4_server_add_endpoint("/api/v1/database", api_v1_database);
    https_ipv4_server_add_endpoint("/api/database", api_v1_database);
    https_ipv4_server_add_endpoint("/api/v1/documentation", api_v1_documentation);
    https_ipv4_server_add_endpoint("/api/documentation", api_v1_documentation);

    /* Auth */
    https_ipv4_server_add_endpoint("/api/v1/auth/register", api_v1_auth_register);
    https_ipv4_server_add_endpoint("/api/v1/auth/login", api_v1_auth_login);
    https_ipv4_server_add_endpoint("/api/v1/auth/logout", api_v1_auth_logout);
    https_ipv4_server_add_endpoint("/api/v1/me", api_v1_me);

    /* Wallet */
    https_ipv4_server_add_endpoint("/api/v1/wallet", api_v1_wallet);
    https_ipv4_server_add_endpoint("/api/v1/wallet/topup", api_v1_wallet_topup);
    https_ipv4_server_add_endpoint("/api/v1/wallet/external-transfer", api_v1_wallet_external_transfer);

    /* Children */
    https_ipv4_server_add_endpoint("/api/v1/children", api_v1_children);
    https_ipv4_server_add_endpoint("/api/v1/children/*", api_v1_children_uuid);

    /* Classes */
    https_ipv4_server_add_endpoint("/api/v1/classes", api_v1_classes);
    https_ipv4_server_add_endpoint("/api/v1/classes/*", api_v1_classes_uuid);

    /* Collections */
    https_ipv4_server_add_endpoint("/api/v1/collections", api_v1_collections);
    https_ipv4_server_add_endpoint("/api/v1/collections/*", api_v1_collections_uuid);

    /* Reports */
    https_ipv4_server_add_endpoint("/api/v1/reports", api_v1_reports);
    https_ipv4_server_add_endpoint("/api/v1/reports/*", api_v1_reports);

    /* Chat */
    https_ipv4_server_add_endpoint("/api/v1/chat", api_v1_chat);
    https_ipv4_server_add_endpoint("/api/v1/chat/*", api_v1_chat);
    https_ipv4_server_add_endpoint("/api/v1/chat/direct", api_v1_chat);
    https_ipv4_server_add_endpoint("/api/v1/chat/direct/*", api_v1_chat);

    /* Admin Panel */
    https_ipv4_server_add_endpoint("/api/v1/admin", api_v1_admin);
    https_ipv4_server_add_endpoint("/api/v1/admin/*", api_v1_admin);
    https_ipv4_server_add_endpoint("/api/v1/admin/users", api_v1_admin);
    https_ipv4_server_add_endpoint("/api/v1/chat/contacts", api_v1_chat);

    /* Start HTTPS server on 0.0.0.0 */
    https_ipv4_server_start("0.0.0.0");
    return 0;
}
