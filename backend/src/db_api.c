/**
 * @file db_api.c
 * @brief Data-access layer implementation for the SchoolMoney backend.
 *
 * Implements the database API on top of PostgreSQL (libpq) and cJSON.
 */
#include "db_api.h"

#include <libpq-fe.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include <openssl/rand.h>

db_api_status db_api_errno = DB_API_OK;
static char g_last_error[512] = {0};

static const char *SESSION_TTL_SQL = "12 hours";

const char *db_api_last_error(void) {
    return g_last_error;
}

static void set_error(db_api_status status, const char *msg) {
    db_api_errno = status;
    if (msg) {
        snprintf(g_last_error, sizeof(g_last_error), "%s", msg);
    } else {
        g_last_error[0] = '\0';
    }
}

static PGconn *db_connect(void) {
    const char *host = getenv("DB_HOST");
    const char *port = getenv("DB_PORT");
    const char *dbname = getenv("DB_NAME");
    const char *user = getenv("DB_USER");
    const char *password = getenv("DB_PASSWORD");

    if (!host) host = "localhost";
    if (!port) port = "5432";
    if (!dbname) dbname = "schoolmoney";
    if (!user) user = "schoolmoney_user";
    if (!password) password = "1234";

    char conninfo[512];
    snprintf(conninfo, sizeof(conninfo),
             "host=%s port=%s dbname=%s user=%s password=%s connect_timeout=5",
             host, port, dbname, user, password);

    PGconn *conn = PQconnectdb(conninfo);
    if (PQstatus(conn) != CONNECTION_OK) {
        set_error(DB_API_ERR_CONNECTION, PQerrorMessage(conn));
        PQfinish(conn);
        return NULL;
    }
    return conn;
}

static void db_disconnect(PGconn *conn) {
    if (conn) PQfinish(conn);
}

static PGresult *exec_params(PGconn *conn, const char *sql, int nparams, const char *const *values) {
    PGresult *res = PQexecParams(conn, sql, nparams, NULL, values, NULL, NULL, 0);
    ExecStatusType st = PQresultStatus(res);
    if (st != PGRES_TUPLES_OK && st != PGRES_COMMAND_OK) {
        const char *sqlstate = PQresultErrorField(res, PG_DIAG_SQLSTATE);
        if (sqlstate && (strcmp(sqlstate, "23503") == 0 || strcmp(sqlstate, "23001") == 0)) {
            /* foreign_key / restrict violation: e.g. deleting a child that has payment history */
            set_error(DB_API_ERR_BAD_INPUT,
                      "Operacja niemożliwa: rekord posiada powiązaną historię finansową (np. wpłaty na zbiórki)");
        } else {
            set_error(DB_API_ERR_QUERY, PQresultErrorMessage(res));
        }
        PQclear(res);
        return NULL;
    }
    return res;
}

static const char *cell(PGresult *res, int row, const char *col) {
    if (!res) return NULL;
    int col_idx = PQfnumber(res, col);
    if (col_idx < 0) return NULL;
    if (PQgetisnull(res, row, col_idx)) return NULL;
    return PQgetvalue(res, row, col_idx);
}

/* Generates a valid Polish IBAN (PLkk + 8-digit sort code + 16-digit account number, 28 chars).
 * Sort code identifies the fictional "SchoolMoney" virtual bank: 1880 0001 for parent wallets,
 * 1880 0002 for collection sub-accounts (prefix "88" / "90" kept for backward compatibility).
 * Check digits follow ISO 13616 (mod 97). Uniqueness is enforced by the UNIQUE column. */
static void generate_iban(char *buf, size_t size, const char *prefix) {
    const char *sort_code = (prefix && strcmp(prefix, "90") == 0) ? "18800002" : "18800001";
    unsigned char rnd[16];
    if (RAND_bytes(rnd, sizeof(rnd)) != 1) {
        for (size_t i = 0; i < sizeof(rnd); i++) rnd[i] = (unsigned char)(rand() ^ time(NULL));
    }
    char bban[25];
    memcpy(bban, sort_code, 8);
    for (int i = 0; i < 16; i++) bban[8 + i] = (char)('0' + rnd[i] % 10);
    bban[24] = '\0';

    /* mod 97 of BBAN + "PL00" rearranged ("P"=25, "L"=21) */
    char num[40];
    snprintf(num, sizeof(num), "%s252100", bban);
    unsigned int mod = 0;
    for (const char *p = num; *p; p++) mod = (mod * 10 + (unsigned int)(*p - '0')) % 97;
    snprintf(buf, size, "PL%02u%s", 98 - mod, bban);
}

bool db_api_init(void) {
    PGconn *conn = db_connect();
    if (!conn) return false;
    db_disconnect(conn);
    return true;
}

/* =========================================================================
 * Sessions
 * ========================================================================= */

char *db_api_get_user_uuid_for_session(const char *token, bool touch) {
    set_error(DB_API_OK, NULL);
    if (!token || !token[0]) {
        set_error(DB_API_ERR_BAD_INPUT, "missing session token");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    const char *p1[] = { token };
    PGresult *res = exec_params(conn,
        "SELECT s.user_id::text AS user_id, u.is_blocked "
        "FROM sessions s "
        "JOIN users u ON u.id = s.user_id "
        "WHERE s.token = $1 AND s.expires_at > NOW()",
        1, p1);
    if (!res) { db_disconnect(conn); return NULL; }

    if (PQntuples(res) == 0) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "session not found or expired");
        return NULL;
    }

    const char *is_blocked = cell(res, 0, "is_blocked");
    if (is_blocked && (is_blocked[0] == 't' || is_blocked[0] == '1')) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "user account is blocked");
        return NULL;
    }

    const char *uid = cell(res, 0, "user_id");
    char *copy = uid ? strdup(uid) : NULL;

    if (touch && copy) {
        PGresult *upd = exec_params(conn,
            "UPDATE sessions SET expires_at = NOW() + $2::interval WHERE token = $1",
            2, (const char *const[]){ token, SESSION_TTL_SQL });
        if (upd) PQclear(upd);
    }

    PQclear(res);
    db_disconnect(conn);
    return copy;
}

bool db_api_create_session(const char *user_uuid, const char *token, int max_age_seconds) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid || !token) return false;

    PGconn *conn = db_connect();
    if (!conn) return false;

    char interval_str[64];
    snprintf(interval_str, sizeof(interval_str), "%d seconds", max_age_seconds > 0 ? max_age_seconds : 43200);

    PGresult *res = exec_params(conn,
        "INSERT INTO sessions (token, user_id, expires_at) "
        "VALUES ($1, $2::uuid, NOW() + $3::interval) "
        "ON CONFLICT (token) DO UPDATE SET expires_at = EXCLUDED.expires_at",
        3, (const char *const[]){ token, user_uuid, interval_str });
    if (!res) { db_disconnect(conn); return false; }

    PQclear(res);
    db_disconnect(conn);
    return true;
}

bool db_api_delete_session(const char *token) {
    set_error(DB_API_OK, NULL);
    if (!token) return false;

    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn, "DELETE FROM sessions WHERE token = $1", 1, (const char *const[]){ token });
    if (!res) { db_disconnect(conn); return false; }

    PQclear(res);
    db_disconnect(conn);
    return true;
}

/* =========================================================================
 * Auth & Users
 * ========================================================================= */

cJSON *db_api_register_user(const char *email, const char *password, const char *name,
                            const char *surname, const char *phone, const char *avatar_url,
                            const char *external_iban) {
    set_error(DB_API_OK, NULL);
    if (!email || !password || !name || !surname) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing required fields");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    char iban[35];
    generate_iban(iban, sizeof(iban), "88");

    const char *vals[] = {
        email, password, name, surname,
        phone ? phone : "",
        avatar_url ? avatar_url : "",
        iban,
        external_iban ? external_iban : ""
    };

    PGresult *res = exec_params(conn,
        "INSERT INTO users (email, password_hash, name, surname, phone, avatar_url, iban, external_iban) "
        "VALUES ($1, crypt($2, gen_salt('bf', 10)), $3, $4, $5, $6, $7, $8) "
        "RETURNING id::text AS id, email, name, surname, phone, avatar_url, COALESCE(iban, '') AS iban, balance, external_iban, is_blocked",
        8, vals);
    if (!res) { db_disconnect(conn); return NULL; }

    if (PQntuples(res) == 0) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to insert user");
        return NULL;
    }

    const char *new_id = cell(res, 0, "id");
    /* Assign default role 'parent' */
    PGresult *role_res = exec_params(conn,
        "INSERT INTO users_roles (user_id, role_id) "
        "SELECT $1::uuid, id FROM roles WHERE name = 'parent' ON CONFLICT DO NOTHING",
        1, (const char *const[]){ new_id });
    if (role_res) PQclear(role_res);

    cJSON *u = cJSON_CreateObject();
    cJSON_AddStringToObject(u, "id", new_id);
    cJSON_AddStringToObject(u, "email", cell(res, 0, "email"));
    cJSON_AddStringToObject(u, "name", cell(res, 0, "name"));
    cJSON_AddStringToObject(u, "surname", cell(res, 0, "surname"));
    cJSON_AddStringToObject(u, "phone", cell(res, 0, "phone") ? cell(res, 0, "phone") : "");
    cJSON_AddStringToObject(u, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(u, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(u, "balance", atof(cell(res, 0, "balance") ? cell(res, 0, "balance") : "0"));
    cJSON_AddStringToObject(u, "external_iban", cell(res, 0, "external_iban") ? cell(res, 0, "external_iban") : "");
    cJSON_AddBoolToObject(u, "is_blocked", false);

    cJSON *roles = cJSON_AddArrayToObject(u, "roles");
    cJSON_AddItemToArray(roles, cJSON_CreateString("parent"));

    PQclear(res);
    db_disconnect(conn);
    return u;
}

cJSON *db_api_login_user(const char *email, const char *password) {
    set_error(DB_API_OK, NULL);
    if (!email || !password) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing email or password");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    const char *vals[] = { email, password };
    PGresult *res = exec_params(conn,
        "SELECT id::text AS id, email, name, surname, phone, avatar_url, COALESCE(iban, '') AS iban, balance, external_iban, is_blocked "
        "FROM users WHERE lower(email) = lower($1) AND password_hash = crypt($2, password_hash)",
        2, vals);
    if (!res) { db_disconnect(conn); return NULL; }

    if (PQntuples(res) == 0) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_UNAUTHORIZED, "Invalid email or password");
        return NULL;
    }

    const char *is_blocked = cell(res, 0, "is_blocked");
    if (is_blocked && (is_blocked[0] == 't' || is_blocked[0] == '1')) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "User account is blocked");
        return NULL;
    }

    const char *user_id = cell(res, 0, "id");
    cJSON *u = cJSON_CreateObject();
    cJSON_AddStringToObject(u, "id", user_id);
    cJSON_AddStringToObject(u, "email", cell(res, 0, "email"));
    cJSON_AddStringToObject(u, "name", cell(res, 0, "name"));
    cJSON_AddStringToObject(u, "surname", cell(res, 0, "surname"));
    cJSON_AddStringToObject(u, "phone", cell(res, 0, "phone") ? cell(res, 0, "phone") : "");
    cJSON_AddStringToObject(u, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(u, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(u, "balance", atof(cell(res, 0, "balance") ? cell(res, 0, "balance") : "0"));
    cJSON_AddStringToObject(u, "external_iban", cell(res, 0, "external_iban") ? cell(res, 0, "external_iban") : "");
    cJSON_AddBoolToObject(u, "is_blocked", false);

    /* Fetch roles */
    PGresult *r_res = exec_params(conn,
        "SELECT r.name FROM roles r JOIN users_roles ur ON ur.role_id = r.id WHERE ur.user_id = $1::uuid",
        1, (const char *const[]){ user_id });
    cJSON *roles = cJSON_AddArrayToObject(u, "roles");
    if (r_res) {
        int n = PQntuples(r_res);
        for (int i = 0; i < n; i++) {
            const char *r_name = cell(r_res, i, "name");
            if (r_name) cJSON_AddItemToArray(roles, cJSON_CreateString(r_name));
        }
        PQclear(r_res);
    }

    PQclear(res);
    db_disconnect(conn);
    return u;
}

cJSON *db_api_get_user(const char *user_uuid) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT id::text AS id, email, name, surname, phone, avatar_url, COALESCE(iban, '') AS iban, balance, external_iban, is_blocked "
        "FROM users WHERE id = $1::uuid",
        1, (const char *const[]){ user_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    if (PQntuples(res) == 0) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "User not found");
        return NULL;
    }

    cJSON *u = cJSON_CreateObject();
    cJSON_AddStringToObject(u, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(u, "email", cell(res, 0, "email"));
    cJSON_AddStringToObject(u, "name", cell(res, 0, "name"));
    cJSON_AddStringToObject(u, "surname", cell(res, 0, "surname"));
    cJSON_AddStringToObject(u, "phone", cell(res, 0, "phone") ? cell(res, 0, "phone") : "");
    cJSON_AddStringToObject(u, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(u, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(u, "balance", atof(cell(res, 0, "balance") ? cell(res, 0, "balance") : "0"));
    cJSON_AddStringToObject(u, "external_iban", cell(res, 0, "external_iban") ? cell(res, 0, "external_iban") : "");
    const char *is_b = cell(res, 0, "is_blocked");
    cJSON_AddBoolToObject(u, "is_blocked", is_b && (is_b[0] == 't' || is_b[0] == '1'));

    PGresult *r_res = exec_params(conn,
        "SELECT r.name FROM roles r JOIN users_roles ur ON ur.role_id = r.id WHERE ur.user_id = $1::uuid",
        1, (const char *const[]){ user_uuid });
    cJSON *roles = cJSON_AddArrayToObject(u, "roles");
    if (r_res) {
        int n = PQntuples(r_res);
        for (int i = 0; i < n; i++) {
            const char *r_name = cell(r_res, i, "name");
            if (r_name) cJSON_AddItemToArray(roles, cJSON_CreateString(r_name));
        }
        PQclear(r_res);
    }

    PQclear(res);
    db_disconnect(conn);
    return u;
}

cJSON *db_api_update_user(const char *user_uuid, const char *name, const char *surname,
                          const char *phone, const char *avatar_url, const char *external_iban) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    const char *vals[] = {
        user_uuid,
        name ? name : "",
        surname ? surname : "",
        phone ? phone : "",
        avatar_url ? avatar_url : "",
        external_iban ? external_iban : ""
    };

    PGresult *res = exec_params(conn,
        "UPDATE users SET "
        "  name = CASE WHEN $2 <> '' THEN $2 ELSE name END, "
        "  surname = CASE WHEN $3 <> '' THEN $3 ELSE surname END, "
        "  phone = CASE WHEN $4 <> '' THEN $4 ELSE phone END, "
        "  avatar_url = CASE WHEN $5 <> '' THEN $5 ELSE avatar_url END, "
        "  external_iban = CASE WHEN $6 <> '' THEN $6 ELSE external_iban END, "
        "  updated_at = NOW() "
        "WHERE id = $1::uuid "
        "RETURNING id::text AS id, email, name, surname, phone, avatar_url, COALESCE(iban, '') AS iban, balance, external_iban, is_blocked",
        6, vals);
    if (!res) { db_disconnect(conn); return NULL; }

    if (PQntuples(res) == 0) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "User not found");
        return NULL;
    }

    cJSON *u = cJSON_CreateObject();
    cJSON_AddStringToObject(u, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(u, "email", cell(res, 0, "email"));
    cJSON_AddStringToObject(u, "name", cell(res, 0, "name"));
    cJSON_AddStringToObject(u, "surname", cell(res, 0, "surname"));
    cJSON_AddStringToObject(u, "phone", cell(res, 0, "phone") ? cell(res, 0, "phone") : "");
    cJSON_AddStringToObject(u, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(u, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(u, "balance", atof(cell(res, 0, "balance") ? cell(res, 0, "balance") : "0"));
    cJSON_AddStringToObject(u, "external_iban", cell(res, 0, "external_iban") ? cell(res, 0, "external_iban") : "");

    PQclear(res);
    db_disconnect(conn);
    return u;
}

bool db_api_is_admin(const char *user_uuid) {
    if (!user_uuid) return false;
    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "SELECT 1 FROM users_roles ur JOIN roles r ON r.id = ur.role_id "
        "WHERE ur.user_id = $1::uuid AND r.name = 'admin' LIMIT 1",
        1, (const char *const[]){ user_uuid });
    bool ok = res && PQntuples(res) > 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

bool db_api_is_treasurer_of_class(const char *user_uuid, const char *class_uuid) {
    if (!user_uuid || !class_uuid) return false;
    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "SELECT 1 FROM classes WHERE id = $1::uuid AND treasurer_id = $2::uuid LIMIT 1",
        2, (const char *const[]){ class_uuid, user_uuid });
    bool ok = res && PQntuples(res) > 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

bool db_api_is_user_blocked(const char *user_uuid) {
    if (!user_uuid) return false;
    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "SELECT is_blocked FROM users WHERE id = $1::uuid",
        1, (const char *const[]){ user_uuid });
    if (!res) { db_disconnect(conn); return false; }
    const char *b = cell(res, 0, "is_blocked");
    bool blocked = b && (b[0] == 't' || b[0] == '1');
    PQclear(res);
    db_disconnect(conn);
    return blocked;
}

/* =========================================================================
 * Wallet (Rachunki)
 * ========================================================================= */

cJSON *db_api_get_wallet(const char *user_uuid) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT COALESCE(iban, '') AS iban, balance, external_iban FROM users WHERE id = $1::uuid",
        1, (const char *const[]){ user_uuid });
    if (!res) { db_disconnect(conn); return NULL; }
    if (PQntuples(res) == 0) {
        PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "User wallet not found");
        return NULL;
    }

    cJSON *w = cJSON_CreateObject();
    cJSON_AddStringToObject(w, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(w, "balance", atof(cell(res, 0, "balance") ? cell(res, 0, "balance") : "0"));
    cJSON_AddStringToObject(w, "external_iban", cell(res, 0, "external_iban") ? cell(res, 0, "external_iban") : "");
    PQclear(res);

    /* Fetch recent transactions */
    PGresult *tx_res = exec_params(conn,
        "SELECT id::text AS id, collection_id::text AS collection_id, type, amount, source_iban, destination_iban, description, created_at "
        "FROM wallet_transactions WHERE user_id = $1::uuid ORDER BY created_at DESC LIMIT 50",
        1, (const char *const[]){ user_uuid });

    cJSON *txs = cJSON_AddArrayToObject(w, "transactions");
    if (tx_res) {
        int n = PQntuples(tx_res);
        for (int i = 0; i < n; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "id", cell(tx_res, i, "id"));
            const char *cid = cell(tx_res, i, "collection_id");
            if (cid) cJSON_AddStringToObject(item, "collection_id", cid);
            cJSON_AddStringToObject(item, "type", cell(tx_res, i, "type"));
            cJSON_AddNumberToObject(item, "amount", atof(cell(tx_res, i, "amount") ? cell(tx_res, i, "amount") : "0"));
            cJSON_AddStringToObject(item, "source_iban", cell(tx_res, i, "source_iban") ? cell(tx_res, i, "source_iban") : "");
            cJSON_AddStringToObject(item, "destination_iban", cell(tx_res, i, "destination_iban") ? cell(tx_res, i, "destination_iban") : "");
            cJSON_AddStringToObject(item, "description", cell(tx_res, i, "description") ? cell(tx_res, i, "description") : "");
            cJSON_AddStringToObject(item, "created_at", cell(tx_res, i, "created_at"));
            cJSON_AddItemToArray(txs, item);
        }
        PQclear(tx_res);
    }

    db_disconnect(conn);
    return w;
}

cJSON *db_api_wallet_topup(const char *user_uuid, double amount) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid || amount <= 0) {
        set_error(DB_API_ERR_BAD_INPUT, "Amount must be greater than zero");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amount);

    PGresult *upd = exec_params(conn,
        "UPDATE users SET balance = balance + $2::numeric, updated_at = NOW() "
        "WHERE id = $1::uuid RETURNING iban, balance",
        2, (const char *const[]){ user_uuid, amt_str });
    if (!upd || PQntuples(upd) == 0) {
        PQexec(conn, "ROLLBACK");
        if (upd) PQclear(upd);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to top up balance");
        return NULL;
    }

    const char *iban = cell(upd, 0, "iban");
    double new_balance = atof(cell(upd, 0, "balance"));

    PGresult *tx = exec_params(conn,
        "INSERT INTO wallet_transactions (user_id, type, amount, source_iban, destination_iban, description) "
        "VALUES ($1::uuid, 'topup', $2::numeric, 'EXTERNAL_MOCK_BANK', $3, 'Wirtualne doładowanie konta głównego')",
        3, (const char *const[]){ user_uuid, amt_str, iban });
    if (tx) PQclear(tx);

    PQexec(conn, "COMMIT");
    PQclear(upd);
    db_disconnect(conn);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddNumberToObject(resp, "amount", amount);
    cJSON_AddNumberToObject(resp, "new_balance", new_balance);
    return resp;
}

cJSON *db_api_wallet_external_transfer(const char *user_uuid, double amount, const char *dest_iban) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid || amount <= 0) {
        set_error(DB_API_ERR_BAD_INPUT, "Amount must be positive");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    PGresult *check = exec_params(conn,
        "SELECT balance, iban, external_iban FROM users WHERE id = $1::uuid FOR UPDATE",
        1, (const char *const[]){ user_uuid });
    if (!check || PQntuples(check) == 0) {
        PQexec(conn, "ROLLBACK");
        if (check) PQclear(check);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "User not found");
        return NULL;
    }

    double current_balance = atof(cell(check, 0, "balance"));
    const char *user_iban = cell(check, 0, "iban");
    const char *configured_ext = cell(check, 0, "external_iban");
    const char *target_iban = (dest_iban && dest_iban[0]) ? dest_iban : configured_ext;

    if (!target_iban || !target_iban[0]) {
        target_iban = "PL99000000000000000000000099";
    }

    if (current_balance < amount) {
        PQexec(conn, "ROLLBACK");
        PQclear(check);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Insufficient funds for external transfer");
        return NULL;
    }

    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amount);

    PGresult *upd = exec_params(conn,
        "UPDATE users SET balance = balance - $2::numeric, updated_at = NOW() WHERE id = $1::uuid RETURNING balance",
        2, (const char *const[]){ user_uuid, amt_str });
    if (!upd) {
        PQexec(conn, "ROLLBACK");
        PQclear(check);
        db_disconnect(conn);
        return NULL;
    }

    double new_balance = atof(cell(upd, 0, "balance"));
    char neg_amt_str[32];
    snprintf(neg_amt_str, sizeof(neg_amt_str), "-%.2f", amount);

    PGresult *tx = exec_params(conn,
        "INSERT INTO wallet_transactions (user_id, type, amount, source_iban, destination_iban, description) "
        "VALUES ($1::uuid, 'external_transfer', $2::numeric, $3, $4, 'Przelew zewnętrzny na konto bankowe')",
        4, (const char *const[]){ user_uuid, neg_amt_str, user_iban, target_iban });
    if (tx) PQclear(tx);

    PQexec(conn, "COMMIT");
    PQclear(check);
    PQclear(upd);
    db_disconnect(conn);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddNumberToObject(resp, "transferred_amount", amount);
    cJSON_AddStringToObject(resp, "destination_iban", target_iban);
    cJSON_AddNumberToObject(resp, "new_balance", new_balance);
    return resp;
}

/* =========================================================================
 * Children (Dzieci)
 * ========================================================================= */

cJSON *db_api_get_children_for_parent(const char *parent_uuid) {
    set_error(DB_API_OK, NULL);
    if (!parent_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT c.id::text AS id, c.first_name, c.last_name, c.avatar_url, c.birth_date::text AS birth_date, c.created_at "
        "FROM children c WHERE c.parent_id = $1::uuid ORDER BY c.first_name",
        1, (const char *const[]){ parent_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *ch = cJSON_CreateObject();
        const char *cid = cell(res, i, "id");
        cJSON_AddStringToObject(ch, "id", cid);
        cJSON_AddStringToObject(ch, "first_name", cell(res, i, "first_name"));
        cJSON_AddStringToObject(ch, "last_name", cell(res, i, "last_name"));
        cJSON_AddStringToObject(ch, "avatar_url", cell(res, i, "avatar_url") ? cell(res, i, "avatar_url") : "");
        cJSON_AddStringToObject(ch, "birth_date", cell(res, i, "birth_date"));

        /* Fetch classes for this child */
        PGresult *cls = exec_params(conn,
            "SELECT cl.id::text AS class_id, cl.name AS class_name, cm.status "
            "FROM class_memberships cm "
            "JOIN classes cl ON cl.id = cm.class_id "
            "WHERE cm.child_id = $1::uuid",
            1, (const char *const[]){ cid });

        cJSON *classes_arr = cJSON_AddArrayToObject(ch, "classes");
        if (cls) {
            int cn = PQntuples(cls);
            for (int j = 0; j < cn; j++) {
                cJSON *citem = cJSON_CreateObject();
                cJSON_AddStringToObject(citem, "class_id", cell(cls, j, "class_id"));
                cJSON_AddStringToObject(citem, "class_name", cell(cls, j, "class_name"));
                cJSON_AddStringToObject(citem, "status", cell(cls, j, "status"));
                cJSON_AddItemToArray(classes_arr, citem);
            }
            PQclear(cls);
        }

        cJSON_AddItemToArray(arr, ch);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_add_child(const char *parent_uuid, const char *first_name, const char *last_name,
                        const char *avatar_url, const char *birth_date) {
    set_error(DB_API_OK, NULL);
    if (!parent_uuid || !first_name || !last_name || !birth_date) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing required child fields");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    const char *vals[] = {
        parent_uuid, first_name, last_name,
        avatar_url ? avatar_url : "",
        birth_date
    };

    PGresult *res = exec_params(conn,
        "INSERT INTO children (parent_id, first_name, last_name, avatar_url, birth_date) "
        "VALUES ($1::uuid, $2, $3, $4, $5::date) "
        "RETURNING id::text AS id, first_name, last_name, avatar_url, birth_date::text AS birth_date",
        5, vals);
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to insert child");
        return NULL;
    }

    cJSON *ch = cJSON_CreateObject();
    cJSON_AddStringToObject(ch, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(ch, "first_name", cell(res, 0, "first_name"));
    cJSON_AddStringToObject(ch, "last_name", cell(res, 0, "last_name"));
    cJSON_AddStringToObject(ch, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(ch, "birth_date", cell(res, 0, "birth_date"));
    cJSON_AddArrayToObject(ch, "classes");

    PQclear(res);
    db_disconnect(conn);
    return ch;
}

cJSON *db_api_get_child(const char *child_uuid) {
    set_error(DB_API_OK, NULL);
    if (!child_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT c.id::text AS id, c.parent_id::text AS parent_id, c.first_name, c.last_name, c.avatar_url, c.birth_date::text AS birth_date "
        "FROM children c WHERE c.id = $1::uuid",
        1, (const char *const[]){ child_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Child not found");
        return NULL;
    }

    cJSON *ch = cJSON_CreateObject();
    cJSON_AddStringToObject(ch, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(ch, "parent_id", cell(res, 0, "parent_id"));
    cJSON_AddStringToObject(ch, "first_name", cell(res, 0, "first_name"));
    cJSON_AddStringToObject(ch, "last_name", cell(res, 0, "last_name"));
    cJSON_AddStringToObject(ch, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(ch, "birth_date", cell(res, 0, "birth_date"));

    PQclear(res);
    db_disconnect(conn);
    return ch;
}

cJSON *db_api_update_child(const char *child_uuid, const char *parent_uuid, const char *first_name,
                           const char *last_name, const char *avatar_url, const char *birth_date) {
    set_error(DB_API_OK, NULL);
    if (!child_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    const char *vals[] = {
        child_uuid,
        parent_uuid ? parent_uuid : "",
        first_name ? first_name : "",
        last_name ? last_name : "",
        avatar_url ? avatar_url : "",
        birth_date ? birth_date : ""
    };

    PGresult *res = exec_params(conn,
        "UPDATE children SET "
        "  first_name = CASE WHEN $3 <> '' THEN $3 ELSE first_name END, "
        "  last_name = CASE WHEN $4 <> '' THEN $4 ELSE last_name END, "
        "  avatar_url = CASE WHEN $5 <> '' THEN $5 ELSE avatar_url END, "
        "  birth_date = CASE WHEN $6 <> '' THEN $6::date ELSE birth_date END, "
        "  updated_at = NOW() "
        "WHERE id = $1::uuid AND ($2::text = '' OR parent_id::text = $2::text) "
        "RETURNING id::text AS id, first_name, last_name, avatar_url, birth_date::text AS birth_date",
        6, vals);
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Child not found or permission denied");
        return NULL;
    }

    cJSON *ch = cJSON_CreateObject();
    cJSON_AddStringToObject(ch, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(ch, "first_name", cell(res, 0, "first_name"));
    cJSON_AddStringToObject(ch, "last_name", cell(res, 0, "last_name"));
    cJSON_AddStringToObject(ch, "avatar_url", cell(res, 0, "avatar_url") ? cell(res, 0, "avatar_url") : "");
    cJSON_AddStringToObject(ch, "birth_date", cell(res, 0, "birth_date"));

    PQclear(res);
    db_disconnect(conn);
    return ch;
}

bool db_api_delete_child(const char *child_uuid, const char *parent_uuid) {
    set_error(DB_API_OK, NULL);
    if (!child_uuid) return false;

    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "DELETE FROM children WHERE id = $1::uuid AND ($2::text = '' OR parent_id::text = $2::text)",
        2, (const char *const[]){ child_uuid, parent_uuid ? parent_uuid : "" });
    bool ok = res && PQntuples(res) >= 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

cJSON *db_api_join_class_by_code(const char *child_uuid, const char *access_code) {
    set_error(DB_API_OK, NULL);
    if (!child_uuid || !access_code) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing child ID or access code");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    /* Find class by access code */
    PGresult *c_res = exec_params(conn,
        "SELECT id::text AS id, name FROM classes WHERE upper(trim(access_code)) = upper(trim($1))",
        1, (const char *const[]){ access_code });
    if (!c_res || PQntuples(c_res) == 0) {
        if (c_res) PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Nieprawidłowy kod dostępu do klasy");
        return NULL;
    }

    const char *class_id = cell(c_res, 0, "id");
    const char *class_name = cell(c_res, 0, "name");

    /* Insert membership with status 'pending'. An existing approved/pending membership is kept
     * as is (re-entering the code must not send an already enrolled child back to approval);
     * only a rejected/withdrawn one is turned into a new request. */
    PGresult *ins = exec_params(conn,
        "INSERT INTO class_memberships (class_id, child_id, status) "
        "VALUES ($1::uuid, $2::uuid, 'pending') "
        "ON CONFLICT (class_id, child_id) DO UPDATE SET "
        "  status = CASE WHEN class_memberships.status IN ('approved', 'pending') THEN class_memberships.status ELSE 'pending' END, "
        "  joined_at = CASE WHEN class_memberships.status IN ('approved', 'pending') THEN class_memberships.joined_at ELSE NOW() END "
        "RETURNING id::text AS id, status",
        2, (const char *const[]){ class_id, child_uuid });
    if (!ins || PQntuples(ins) == 0) {
        if (ins) PQclear(ins);
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to submit class join request");
        return NULL;
    }

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddStringToObject(resp, "class_id", class_id);
    cJSON_AddStringToObject(resp, "class_name", class_name);
    const char *st = cell(ins, 0, "status");
    cJSON_AddStringToObject(resp, "status", st);
    cJSON_AddStringToObject(resp, "message", (st && strcmp(st, "approved") == 0)
        ? "Dziecko jest już członkiem tej klasy"
        : "Zgłoszenie dołączenia dziecka do klasy oczekuje na zatwierdzenie przez Skarbnika");

    PQclear(ins);
    PQclear(c_res);
    db_disconnect(conn);
    return resp;
}

/* =========================================================================
 * Classes (Klasy)
 * ========================================================================= */

/* Shared SELECT list of a class row (owner and treasurer names resolved). $1 = current user. */
#define CLASS_SELECT_SQL \
    "SELECT cl.id::text AS id, cl.name, cl.school_name, cl.description, cl.access_code, " \
    "COALESCE(cl.treasurer_id::text, '') AS treasurer_id, COALESCE(t.name || ' ' || t.surname, '') AS treasurer_name, " \
    "COALESCE(t.email, '') AS treasurer_email, COALESCE(t.phone, '') AS treasurer_phone, " \
    "COALESCE(cl.created_by::text, '') AS created_by, COALESCE(o.name || ' ' || o.surname, '') AS owner_name, " \
    "COALESCE(cl.treasurer_id::text = $1::text, false) AS is_treasurer, " \
    "COALESCE(cl.created_by::text = $1::text, false) AS is_owner, " \
    "(SELECT count(*) FROM class_memberships cm WHERE cm.class_id = cl.id AND cm.status = 'approved') AS approved_children_count, " \
    "(SELECT count(*) FROM class_memberships cm WHERE cm.class_id = cl.id AND cm.status = 'pending') AS pending_children_count " \
    "FROM classes cl " \
    "LEFT JOIN users t ON t.id = cl.treasurer_id " \
    "LEFT JOIN users o ON o.id = cl.created_by "

static cJSON *class_row_to_json(PGresult *res, int i) {
    cJSON *item = cJSON_CreateObject();
    const char *v;
    cJSON_AddStringToObject(item, "id", cell(res, i, "id"));
    cJSON_AddStringToObject(item, "name", cell(res, i, "name"));
    cJSON_AddStringToObject(item, "school_name", (v = cell(res, i, "school_name")) ? v : "");
    cJSON_AddStringToObject(item, "description", (v = cell(res, i, "description")) ? v : "");
    cJSON_AddStringToObject(item, "access_code", cell(res, i, "access_code"));
    cJSON_AddStringToObject(item, "treasurer_id", (v = cell(res, i, "treasurer_id")) ? v : "");
    cJSON_AddStringToObject(item, "treasurer_name", (v = cell(res, i, "treasurer_name")) ? v : "");
    cJSON_AddStringToObject(item, "treasurer_email", (v = cell(res, i, "treasurer_email")) ? v : "");
    cJSON_AddStringToObject(item, "treasurer_phone", (v = cell(res, i, "treasurer_phone")) ? v : "");
    cJSON_AddStringToObject(item, "created_by", (v = cell(res, i, "created_by")) ? v : "");
    cJSON_AddStringToObject(item, "owner_name", (v = cell(res, i, "owner_name")) ? v : "");
    v = cell(res, i, "is_treasurer");
    cJSON_AddBoolToObject(item, "is_treasurer", v && (v[0] == 't' || v[0] == '1'));
    v = cell(res, i, "is_owner");
    cJSON_AddBoolToObject(item, "is_owner", v && (v[0] == 't' || v[0] == '1'));
    cJSON_AddNumberToObject(item, "approved_children_count", atoi((v = cell(res, i, "approved_children_count")) ? v : "0"));
    cJSON_AddNumberToObject(item, "pending_children_count", atoi((v = cell(res, i, "pending_children_count")) ? v : "0"));
    return item;
}

/* Keeps the informational 'treasurer' role in users_roles in sync with classes.treasurer_id. */
static void sync_treasurer_role(PGconn *conn, const char *user_uuid) {
    if (!user_uuid || !user_uuid[0]) return;
    PGresult *r = exec_params(conn,
        "INSERT INTO users_roles (user_id, role_id) "
        "SELECT $1::uuid, r.id FROM roles r WHERE r.name = 'treasurer' "
        "AND EXISTS (SELECT 1 FROM classes WHERE treasurer_id::text = $1) ON CONFLICT DO NOTHING",
        1, (const char *const[]){ user_uuid });
    if (r) PQclear(r);
    r = exec_params(conn,
        "DELETE FROM users_roles WHERE user_id::text = $1 AND role_id = (SELECT id FROM roles WHERE name = 'treasurer') "
        "AND NOT EXISTS (SELECT 1 FROM classes WHERE treasurer_id::text = $1)",
        1, (const char *const[]){ user_uuid });
    if (r) PQclear(r);
}

cJSON *db_api_get_classes_for_user(const char *user_uuid) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    /* Classes the user owns (created), manages as treasurer, or has an approved child in. */
    PGresult *res = exec_params(conn,
        CLASS_SELECT_SQL
        "WHERE cl.treasurer_id = $1::uuid OR cl.created_by = $1::uuid OR EXISTS ("
        "  SELECT 1 FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id "
        "  WHERE cm.class_id = cl.id AND cm.status = 'approved' AND ch.parent_id = $1::uuid) "
        "ORDER BY cl.name",
        1, (const char *const[]){ user_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) cJSON_AddItemToArray(arr, class_row_to_json(res, i));

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_create_class(const char *creator_uuid, bool creator_is_treasurer, const char *name,
                           const char *school_name, const char *description, const char *access_code) {
    set_error(DB_API_OK, NULL);
    if (!creator_uuid || !creator_uuid[0]) {
        set_error(DB_API_ERR_UNAUTHORIZED, "Missing class creator");
        return NULL;
    }
    if (!name || !name[0]) {
        set_error(DB_API_ERR_BAD_INPUT, "Wymagane pole: name");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    char code_buf[32];
    if (access_code && access_code[0]) {
        snprintf(code_buf, sizeof(code_buf), "%s", access_code);
    } else {
        unsigned char rnd[4];
        if (RAND_bytes(rnd, sizeof(rnd)) != 1) for (size_t i = 0; i < sizeof(rnd); i++) rnd[i] = (unsigned char)rand();
        snprintf(code_buf, sizeof(code_buf), "KLASA%02X%02X%02X", rnd[0], rnd[1], rnd[2]);
    }

    /* Access codes are compared case-insensitively when joining. */
    PGresult *dup = exec_params(conn,
        "SELECT 1 FROM classes WHERE upper(trim(access_code)) = upper(trim($1))",
        1, (const char *const[]){ code_buf });
    if (dup && PQntuples(dup) > 0) {
        PQclear(dup);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Ten kod dostępu jest już zajęty przez inną klasę");
        return NULL;
    }
    if (dup) PQclear(dup);

    const char *vals[] = {
        name,
        school_name ? school_name : "",
        description ? description : "",
        code_buf,
        creator_uuid,
        creator_is_treasurer ? "t" : "f"
    };

    PGresult *res = exec_params(conn,
        "INSERT INTO classes (name, school_name, description, access_code, created_by, treasurer_id) "
        "VALUES ($1, $2, $3, $4, $5::uuid, CASE WHEN $6::boolean THEN $5::uuid ELSE NULL END) "
        "RETURNING id::text AS id",
        6, vals);
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to create class");
        return NULL;
    }
    char class_id[64];
    snprintf(class_id, sizeof(class_id), "%s", cell(res, 0, "id"));
    PQclear(res);

    if (creator_is_treasurer) sync_treasurer_role(conn, creator_uuid);
    db_disconnect(conn);
    return db_api_get_class(class_id, creator_uuid);
}

cJSON *db_api_get_class(const char *class_uuid, const char *viewer_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        CLASS_SELECT_SQL "WHERE cl.id::text = $2",
        2, (const char *const[]){ viewer_uuid ? viewer_uuid : "", class_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Class not found");
        return NULL;
    }

    cJSON *item = class_row_to_json(res, 0);
    PQclear(res);
    db_disconnect(conn);
    return item;
}

cJSON *db_api_update_class(const char *class_uuid, const char *editor_uuid, const char *name,
                           const char *school_name, const char *description, const char *access_code) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid || !editor_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    if (access_code && access_code[0]) {
        PGresult *dup = exec_params(conn,
            "SELECT 1 FROM classes WHERE upper(trim(access_code)) = upper(trim($1)) AND id::text <> $2",
            2, (const char *const[]){ access_code, class_uuid });
        if (dup && PQntuples(dup) > 0) {
            PQclear(dup);
            db_disconnect(conn);
            set_error(DB_API_ERR_BAD_INPUT, "Ten kod dostępu jest już zajęty przez inną klasę");
            return NULL;
        }
        if (dup) PQclear(dup);
    }

    const char *vals[] = {
        class_uuid,
        editor_uuid,
        name ? name : "",
        school_name ? school_name : "",
        description ? description : "",
        access_code ? access_code : ""
    };

    /* Only the class owner (creator) or its treasurer may edit the class. */
    PGresult *res = exec_params(conn,
        "UPDATE classes SET "
        "  name = CASE WHEN $3 <> '' THEN $3 ELSE name END, "
        "  school_name = CASE WHEN $4 <> '' THEN $4 ELSE school_name END, "
        "  description = CASE WHEN $5 <> '' THEN $5 ELSE description END, "
        "  access_code = CASE WHEN $6 <> '' THEN $6 ELSE access_code END "
        "WHERE id::text = $1 AND (treasurer_id::text = $2 OR created_by::text = $2) "
        "RETURNING id::text AS id",
        6, vals);
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Klasę może edytować tylko jej założyciel lub skarbnik");
        return NULL;
    }
    PQclear(res);
    db_disconnect(conn);
    return db_api_get_class(class_uuid, editor_uuid);
}

cJSON *db_api_set_class_treasurer(const char *class_uuid, const char *owner_uuid, const char *new_treasurer_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid || !owner_uuid || !new_treasurer_uuid || !new_treasurer_uuid[0]) {
        set_error(DB_API_ERR_BAD_INPUT, "Wymagane pole: user_id");
        return NULL;
    }
    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQclear(PQexec(conn, "BEGIN"));
    PGresult *old = exec_params(conn,
        "SELECT COALESCE(treasurer_id::text, '') AS treasurer_id, COALESCE(created_by::text, '') AS created_by "
        "FROM classes WHERE id::text = $1 FOR UPDATE",
        1, (const char *const[]){ class_uuid });
    if (!old || PQntuples(old) == 0) {
        if (old) PQclear(old);
        PQclear(PQexec(conn, "ROLLBACK"));
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Class not found");
        return NULL;
    }
    char old_treasurer[64] = {0};
    const char *old_t = cell(old, 0, "treasurer_id");
    const char *owner = cell(old, 0, "created_by");
    snprintf(old_treasurer, sizeof(old_treasurer), "%s", old_t ? old_t : "");
    bool is_owner = owner && strcmp(owner, owner_uuid) == 0;
    PQclear(old);
    if (!is_owner) {
        PQclear(PQexec(conn, "ROLLBACK"));
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Skarbnika może wyznaczyć tylko założyciel klasy");
        return NULL;
    }

    /* The treasurer is the owner themself or a parent of an approved child of the class;
     * blocked accounts and administrators are never eligible. */
    PGresult *u = exec_params(conn,
        "SELECT 1 FROM users u WHERE u.id::text = $1 AND NOT u.is_blocked "
        "AND NOT EXISTS (SELECT 1 FROM users_roles ur JOIN roles r ON r.id = ur.role_id WHERE ur.user_id = u.id AND r.name = 'admin') "
        "AND (u.id::text = $3 OR EXISTS (SELECT 1 FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id "
        "     WHERE cm.class_id::text = $2 AND cm.status = 'approved' AND ch.parent_id = u.id))",
        3, (const char *const[]){ new_treasurer_uuid, class_uuid, owner_uuid });
    if (!u || PQntuples(u) == 0) {
        if (u) PQclear(u);
        PQclear(PQexec(conn, "ROLLBACK"));
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Skarbnikiem może zostać założyciel klasy albo rodzic dziecka zapisanego do tej klasy");
        return NULL;
    }
    PQclear(u);

    PGresult *r = exec_params(conn, "UPDATE classes SET treasurer_id = $2::uuid WHERE id::text = $1",
                              2, (const char *const[]){ class_uuid, new_treasurer_uuid });
    if (r) PQclear(r);
    /* Ongoing collections of the class are taken over by the new treasurer */
    r = exec_params(conn, "UPDATE collections SET author_id = $2::uuid WHERE class_id::text = $1 AND NOT is_closed",
                    2, (const char *const[]){ class_uuid, new_treasurer_uuid });
    if (r) PQclear(r);
    sync_treasurer_role(conn, new_treasurer_uuid);
    sync_treasurer_role(conn, old_treasurer);
    PQclear(PQexec(conn, "COMMIT"));
    db_disconnect(conn);
    return db_api_get_class(class_uuid, owner_uuid);
}

bool db_api_is_class_owner(const char *user_uuid, const char *class_uuid) {
    if (!user_uuid || !class_uuid) return false;
    PGconn *conn = db_connect();
    if (!conn) return false;
    PGresult *res = exec_params(conn,
        "SELECT 1 FROM classes WHERE id::text = $1 AND created_by::text = $2 LIMIT 1",
        2, (const char *const[]){ class_uuid, user_uuid });
    bool ok = res && PQntuples(res) > 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

cJSON *db_api_get_class_children(const char *class_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT ch.id::text AS child_id, ch.first_name, ch.last_name, ch.avatar_url, ch.birth_date::text AS birth_date, "
        "cm.status, cm.joined_at, u.id::text AS parent_id, u.name || ' ' || u.surname AS parent_name, u.email AS parent_email, u.phone AS parent_phone "
        "FROM class_memberships cm "
        "JOIN children ch ON ch.id = cm.child_id "
        "JOIN users u ON u.id = ch.parent_id "
        "WHERE cm.class_id = $1::uuid "
        "ORDER BY cm.status DESC, ch.last_name, ch.first_name",
        1, (const char *const[]){ class_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *ch = cJSON_CreateObject();
        cJSON_AddStringToObject(ch, "child_id", cell(res, i, "child_id"));
        cJSON_AddStringToObject(ch, "first_name", cell(res, i, "first_name"));
        cJSON_AddStringToObject(ch, "last_name", cell(res, i, "last_name"));
        cJSON_AddStringToObject(ch, "avatar_url", cell(res, i, "avatar_url") ? cell(res, i, "avatar_url") : "");
        cJSON_AddStringToObject(ch, "birth_date", cell(res, i, "birth_date"));
        cJSON_AddStringToObject(ch, "status", cell(res, i, "status"));
        cJSON_AddStringToObject(ch, "joined_at", cell(res, i, "joined_at"));
        cJSON_AddStringToObject(ch, "parent_id", cell(res, i, "parent_id"));
        cJSON_AddStringToObject(ch, "parent_name", cell(res, i, "parent_name"));
        cJSON_AddStringToObject(ch, "parent_email", cell(res, i, "parent_email"));
        cJSON_AddStringToObject(ch, "parent_phone", cell(res, i, "parent_phone") ? cell(res, i, "parent_phone") : "");
        cJSON_AddItemToArray(arr, ch);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

bool db_api_approve_child_in_class(const char *class_uuid, const char *child_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid || !child_uuid) return false;

    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "UPDATE class_memberships SET status = 'approved' WHERE class_id = $1::uuid AND child_id = $2::uuid",
        2, (const char *const[]){ class_uuid, child_uuid });
    bool ok = res && PQntuples(res) >= 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

bool db_api_reject_child_in_class(const char *class_uuid, const char *child_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid || !child_uuid) return false;

    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "UPDATE class_memberships SET status = 'rejected' WHERE class_id = $1::uuid AND child_id = $2::uuid",
        2, (const char *const[]){ class_uuid, child_uuid });
    bool ok = res && PQntuples(res) >= 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

bool db_api_unenroll_child_from_class(const char *class_uuid, const char *child_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid || !child_uuid) return false;

    PGconn *conn = db_connect();
    if (!conn) return false;

    PGresult *res = exec_params(conn,
        "DELETE FROM class_memberships WHERE class_id = $1::uuid AND child_id = $2::uuid",
        2, (const char *const[]){ class_uuid, child_uuid });
    bool ok = res && PQntuples(res) >= 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

/* =========================================================================
 * Collections (Zbiórki)
 * ========================================================================= */

cJSON *db_api_get_collections(const char *class_uuid, const char *status, const char *member_uuid) {
    set_error(DB_API_OK, NULL);
    PGconn *conn = db_connect();
    if (!conn) return NULL;

    const char *vals[] = {
        class_uuid ? class_uuid : "",
        status ? status : "",
        member_uuid ? member_uuid : ""
    };

    PGresult *res = exec_params(conn,
        "SELECT c.id::text AS id, c.class_id::text AS class_id, cl.name AS class_name, "
        "c.author_id::text AS author_id, u.name || ' ' || u.surname AS author_name, "
        "c.title, c.description, c.logo_url, c.amount_per_child, c.start_date::text AS start_date, c.end_date::text AS end_date, "
        "c.iban, c.balance, c.is_closed, "
        "(SELECT COALESCE(SUM(p.amount), 0) FROM collection_payments p WHERE p.collection_id = c.id AND p.status = 'completed') AS total_collected, "
        "(SELECT COUNT(DISTINCT p.child_id) FROM collection_payments p WHERE p.collection_id = c.id AND p.status = 'completed') AS paying_children_count, "
        "(SELECT COUNT(*) FROM class_memberships cm WHERE cm.class_id = c.class_id AND cm.status = 'approved') AS total_children_in_class "
        "FROM collections c "
        "JOIN classes cl ON cl.id = c.class_id "
        "JOIN users u ON u.id = c.author_id "
        "WHERE ($1::text = '' OR c.class_id::text = $1::text) "
        "  AND ($2 = '' OR ($2 = 'active' AND NOT c.is_closed) OR ($2 = 'closed' AND c.is_closed)) "
        "  AND ($3::text = '' OR cl.treasurer_id::text = $3::text OR cl.created_by::text = $3::text OR EXISTS ("
        "       SELECT 1 FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id "
        "       WHERE cm.class_id = c.class_id AND cm.status = 'approved' AND ch.parent_id::text = $3::text)) "
        "ORDER BY c.created_at DESC",
        3, vals);
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *col = cJSON_CreateObject();
        cJSON_AddStringToObject(col, "id", cell(res, i, "id"));
        cJSON_AddStringToObject(col, "class_id", cell(res, i, "class_id"));
        cJSON_AddStringToObject(col, "class_name", cell(res, i, "class_name"));
        cJSON_AddStringToObject(col, "author_id", cell(res, i, "author_id"));
        cJSON_AddStringToObject(col, "author_name", cell(res, i, "author_name"));
        cJSON_AddStringToObject(col, "title", cell(res, i, "title"));
        cJSON_AddStringToObject(col, "description", cell(res, i, "description") ? cell(res, i, "description") : "");
        cJSON_AddStringToObject(col, "logo_url", cell(res, i, "logo_url") ? cell(res, i, "logo_url") : "");
        cJSON_AddNumberToObject(col, "amount_per_child", atof(cell(res, i, "amount_per_child") ? cell(res, i, "amount_per_child") : "0"));
        cJSON_AddStringToObject(col, "start_date", cell(res, i, "start_date"));
        cJSON_AddStringToObject(col, "end_date", cell(res, i, "end_date"));
        cJSON_AddStringToObject(col, "iban", cell(res, i, "iban"));
        cJSON_AddNumberToObject(col, "balance", atof(cell(res, i, "balance") ? cell(res, i, "balance") : "0"));
        const char *closed = cell(res, i, "is_closed");
        cJSON_AddBoolToObject(col, "is_closed", closed && (closed[0] == 't' || closed[0] == '1'));
        cJSON_AddNumberToObject(col, "total_collected", atof(cell(res, i, "total_collected") ? cell(res, i, "total_collected") : "0"));
        cJSON_AddNumberToObject(col, "paying_children_count", atoi(cell(res, i, "paying_children_count") ? cell(res, i, "paying_children_count") : "0"));
        cJSON_AddNumberToObject(col, "total_children_in_class", atoi(cell(res, i, "total_children_in_class") ? cell(res, i, "total_children_in_class") : "0"));
        cJSON_AddItemToArray(arr, col);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_create_collection(const char *author_uuid, const char *class_uuid, const char *title,
                                const char *description, const char *logo_url, double amount_per_child,
                                const char *start_date, const char *end_date) {
    set_error(DB_API_OK, NULL);
    if (!author_uuid || !class_uuid || !title || amount_per_child <= 0 || !start_date || !end_date) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing required collection fields or invalid amount");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    char iban[35];
    generate_iban(iban, sizeof(iban), "90");

    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amount_per_child);

    const char *vals[] = {
        class_uuid, author_uuid, title,
        description ? description : "",
        logo_url ? logo_url : "",
        amt_str, start_date, end_date, iban
    };

    PGresult *res = exec_params(conn,
        "INSERT INTO collections (class_id, author_id, title, description, logo_url, amount_per_child, start_date, end_date, iban, balance) "
        "VALUES ($1::uuid, $2::uuid, $3, $4, $5, $6::numeric, $7::date, $8::date, $9, 0.00) "
        "RETURNING id::text AS id, title, amount_per_child, iban, balance",
        9, vals);
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to create collection");
        return NULL;
    }

    cJSON *col = cJSON_CreateObject();
    cJSON_AddStringToObject(col, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(col, "title", cell(res, 0, "title"));
    cJSON_AddNumberToObject(col, "amount_per_child", atof(cell(res, 0, "amount_per_child")));
    cJSON_AddStringToObject(col, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(col, "balance", 0.00);

    PQclear(res);
    db_disconnect(conn);
    return col;
}

cJSON *db_api_get_collection(const char *collection_uuid) {
    set_error(DB_API_OK, NULL);
    if (!collection_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT c.id::text AS id, c.class_id::text AS class_id, cl.name AS class_name, "
        "c.author_id::text AS author_id, u.name || ' ' || u.surname AS author_name, "
        "c.title, c.description, c.logo_url, c.amount_per_child, c.start_date::text AS start_date, c.end_date::text AS end_date, "
        "c.iban, c.balance, c.is_closed "
        "FROM collections c "
        "JOIN classes cl ON cl.id = c.class_id "
        "JOIN users u ON u.id = c.author_id "
        "WHERE c.id = $1::uuid",
        1, (const char *const[]){ collection_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found");
        return NULL;
    }

    cJSON *col = cJSON_CreateObject();
    cJSON_AddStringToObject(col, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(col, "class_id", cell(res, 0, "class_id"));
    cJSON_AddStringToObject(col, "class_name", cell(res, 0, "class_name"));
    cJSON_AddStringToObject(col, "author_id", cell(res, 0, "author_id"));
    cJSON_AddStringToObject(col, "author_name", cell(res, 0, "author_name"));
    cJSON_AddStringToObject(col, "title", cell(res, 0, "title"));
    cJSON_AddStringToObject(col, "description", cell(res, 0, "description") ? cell(res, 0, "description") : "");
    cJSON_AddStringToObject(col, "logo_url", cell(res, 0, "logo_url") ? cell(res, 0, "logo_url") : "");
    cJSON_AddNumberToObject(col, "amount_per_child", atof(cell(res, 0, "amount_per_child")));
    cJSON_AddStringToObject(col, "start_date", cell(res, 0, "start_date"));
    cJSON_AddStringToObject(col, "end_date", cell(res, 0, "end_date"));
    cJSON_AddStringToObject(col, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(col, "balance", atof(cell(res, 0, "balance")));
    const char *closed = cell(res, 0, "is_closed");
    cJSON_AddBoolToObject(col, "is_closed", closed && (closed[0] == 't' || closed[0] == '1'));
    const char *cid = cell(res, 0, "class_id");

    /* Status per child in class */
    PGresult *ch_res = exec_params(conn,
        "SELECT ch.id::text AS child_id, ch.first_name, ch.last_name, ch.avatar_url, "
        "u.id::text AS parent_id, u.name || ' ' || u.surname AS parent_name, "
        "COALESCE(SUM(p.amount) FILTER (WHERE p.status = 'completed'), 0) AS total_paid "
        "FROM class_memberships cm "
        "JOIN children ch ON ch.id = cm.child_id "
        "JOIN users u ON u.id = ch.parent_id "
        "LEFT JOIN collection_payments p ON p.child_id = ch.id AND p.collection_id = $1::uuid "
        "WHERE cm.class_id = $2::uuid AND cm.status = 'approved' "
        "GROUP BY ch.id, ch.first_name, ch.last_name, ch.avatar_url, u.id, u.name, u.surname "
        "ORDER BY ch.last_name, ch.first_name",
        2, (const char *const[]){ collection_uuid, cid });

    cJSON *children_status = cJSON_AddArrayToObject(col, "children_status");
    if (ch_res) {
        int cn = PQntuples(ch_res);
        for (int i = 0; i < cn; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "child_id", cell(ch_res, i, "child_id"));
            cJSON_AddStringToObject(item, "first_name", cell(ch_res, i, "first_name"));
            cJSON_AddStringToObject(item, "last_name", cell(ch_res, i, "last_name"));
            cJSON_AddStringToObject(item, "avatar_url", cell(ch_res, i, "avatar_url") ? cell(ch_res, i, "avatar_url") : "");
            cJSON_AddStringToObject(item, "parent_id", cell(ch_res, i, "parent_id"));
            cJSON_AddStringToObject(item, "parent_name", cell(ch_res, i, "parent_name"));
            double paid = atof(cell(ch_res, i, "total_paid") ? cell(ch_res, i, "total_paid") : "0");
            cJSON_AddNumberToObject(item, "total_paid", paid);
            double req_amt = atof(cell(res, 0, "amount_per_child"));
            cJSON_AddBoolToObject(item, "is_fully_paid", paid >= req_amt);
            cJSON_AddItemToArray(children_status, item);
        }
        PQclear(ch_res);
    }

    PQclear(res);
    db_disconnect(conn);
    return col;
}

cJSON *db_api_update_collection(const char *collection_uuid, const char *author_uuid,
                                const char *title, const char *description, const char *logo_url,
                                double amount_per_child, const char *start_date, const char *end_date) {
    set_error(DB_API_OK, NULL);
    if (!collection_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    char amt_str[32] = {0};
    if (amount_per_child > 0) snprintf(amt_str, sizeof(amt_str), "%.2f", amount_per_child);

    const char *vals[] = {
        collection_uuid,
        author_uuid ? author_uuid : "",
        title ? title : "",
        description ? description : "",
        logo_url ? logo_url : "",
        amt_str,
        start_date ? start_date : "",
        end_date ? end_date : ""
    };

    PGresult *res = exec_params(conn,
        "UPDATE collections SET "
        "  title = CASE WHEN $3 <> '' THEN $3 ELSE title END, "
        "  description = CASE WHEN $4 <> '' THEN $4 ELSE description END, "
        "  logo_url = CASE WHEN $5 <> '' THEN $5 ELSE logo_url END, "
        "  amount_per_child = CASE WHEN $6 <> '' THEN $6::numeric ELSE amount_per_child END, "
        "  start_date = CASE WHEN $7 <> '' THEN $7::date ELSE start_date END, "
        "  end_date = CASE WHEN $8 <> '' THEN $8::date ELSE end_date END, "
        "  updated_at = NOW() "
        "WHERE id = $1::uuid AND ($2::text = '' OR author_id::text = $2::text) "
        "RETURNING id::text AS id, title, amount_per_child, iban, balance",
        8, vals);
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found or permission denied");
        return NULL;
    }

    cJSON *col = cJSON_CreateObject();
    cJSON_AddStringToObject(col, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(col, "title", cell(res, 0, "title"));
    cJSON_AddNumberToObject(col, "amount_per_child", atof(cell(res, 0, "amount_per_child")));
    cJSON_AddStringToObject(col, "iban", cell(res, 0, "iban"));
    cJSON_AddNumberToObject(col, "balance", atof(cell(res, 0, "balance")));

    PQclear(res);
    db_disconnect(conn);
    return col;
}

cJSON *db_api_pay_collection(const char *payer_uuid, const char *collection_uuid,
                             const char *child_uuid, double amount) {
    set_error(DB_API_OK, NULL);
    if (!payer_uuid || !collection_uuid || !child_uuid || amount <= 0) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing parameters or invalid amount");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    /* Check payer balance */
    PGresult *u_res = exec_params(conn, "SELECT balance, iban FROM users WHERE id = $1::uuid FOR UPDATE",
                                  1, (const char *const[]){ payer_uuid });
    if (!u_res || PQntuples(u_res) == 0) {
        PQexec(conn, "ROLLBACK");
        if (u_res) PQclear(u_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Payer not found");
        return NULL;
    }
    double payer_balance = atof(cell(u_res, 0, "balance"));
    const char *payer_iban = cell(u_res, 0, "iban");

    if (payer_balance < amount) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Niewystarczające środki na koncie rodzica. Doładuj konto.");
        return NULL;
    }

    /* Check collection */
    PGresult *c_res = exec_params(conn,
        "SELECT id, iban, is_closed, title FROM collections WHERE id = $1::uuid FOR UPDATE",
        1, (const char *const[]){ collection_uuid });
    if (!c_res || PQntuples(c_res) == 0) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        if (c_res) PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found");
        return NULL;
    }

    const char *closed = cell(c_res, 0, "is_closed");
    if (closed && (closed[0] == 't' || closed[0] == '1')) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Zbiórka jest zamknięta");
        return NULL;
    }

    const char *col_iban = cell(c_res, 0, "iban");
    const char *col_title = cell(c_res, 0, "title");

    /* Only the child's own parent may pay, and the child must be an approved member of the class */
    PGresult *own_res = exec_params(conn,
        "SELECT 1 FROM children ch "
        "JOIN class_memberships cm ON cm.child_id = ch.id AND cm.status = 'approved' "
        "JOIN collections c ON c.class_id = cm.class_id "
        "WHERE ch.id = $1::uuid AND ch.parent_id = $2::uuid AND c.id = $3::uuid",
        3, (const char *const[]){ child_uuid, payer_uuid, collection_uuid });
    if (!own_res || PQntuples(own_res) == 0) {
        PQexec(conn, "ROLLBACK");
        if (own_res) PQclear(own_res);
        PQclear(u_res);
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Składkę może opłacić wyłącznie rodzic tego dziecka (dziecko musi należeć do klasy zbiórki)");
        return NULL;
    }
    PQclear(own_res);

    /* "Binary" payments: a child owes exactly amount_per_child (instalments allowed, no overpayment) */
    PGresult *rem_res = exec_params(conn,
        "SELECT c.amount_per_child - COALESCE((SELECT SUM(p.amount) FROM collection_payments p "
        "  WHERE p.collection_id = c.id AND p.child_id = $2::uuid AND p.status = 'completed'), 0) AS remaining "
        "FROM collections c WHERE c.id = $1::uuid",
        2, (const char *const[]){ collection_uuid, child_uuid });
    double remaining = (rem_res && PQntuples(rem_res) > 0) ? atof(cell(rem_res, 0, "remaining")) : 0;
    if (rem_res) PQclear(rem_res);
    if (amount > remaining + 0.004) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        PQclear(c_res);
        db_disconnect(conn);
        char msg[160];
        if (remaining <= 0.004) snprintf(msg, sizeof(msg), "Składka za to dziecko jest już w pełni opłacona");
        else snprintf(msg, sizeof(msg), "Kwota przekracza pozostałą do zapłaty składkę (%.2f zł)", remaining);
        set_error(DB_API_ERR_BAD_INPUT, msg);
        return NULL;
    }

    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amount);

    /* Deduct from payer */
    PGresult *upd_u = exec_params(conn, "UPDATE users SET balance = balance - $2::numeric WHERE id = $1::uuid RETURNING balance",
                                  2, (const char *const[]){ payer_uuid, amt_str });
    if (!upd_u) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        PQclear(c_res);
        db_disconnect(conn);
        return NULL;
    }
    double new_user_balance = atof(cell(upd_u, 0, "balance"));
    PQclear(upd_u);

    /* Add to collection balance */
    PGresult *upd_c = exec_params(conn, "UPDATE collections SET balance = balance + $2::numeric WHERE id = $1::uuid RETURNING balance",
                                  2, (const char *const[]){ collection_uuid, amt_str });
    if (!upd_c) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        PQclear(c_res);
        db_disconnect(conn);
        return NULL;
    }
    double new_col_balance = atof(cell(upd_c, 0, "balance"));
    PQclear(upd_c);

    /* Insert payment */
    PGresult *p_res = exec_params(conn,
        "INSERT INTO collection_payments (collection_id, payer_id, child_id, amount, status) "
        "VALUES ($1::uuid, $2::uuid, $3::uuid, $4::numeric, 'completed') "
        "RETURNING id::text AS id",
        4, (const char *const[]){ collection_uuid, payer_uuid, child_uuid, amt_str });
    const char *payment_id = (p_res && PQntuples(p_res) > 0) ? cell(p_res, 0, "id") : "";

    /* Insert wallet transaction */
    char desc_buf[256];
    snprintf(desc_buf, sizeof(desc_buf), "Wpłata na zbiórkę: %s", col_title ? col_title : "");
    char neg_amt[32];
    snprintf(neg_amt, sizeof(neg_amt), "-%.2f", amount);

    PGresult *tx = exec_params(conn,
        "INSERT INTO wallet_transactions (user_id, collection_id, type, amount, source_iban, destination_iban, description) "
        "VALUES ($1::uuid, $2::uuid, 'collection_payment', $3::numeric, $4, $5, $6)",
        6, (const char *const[]){ payer_uuid, collection_uuid, neg_amt, payer_iban, col_iban, desc_buf });
    if (tx) PQclear(tx);

    PQexec(conn, "COMMIT");

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddStringToObject(resp, "payment_id", payment_id);
    cJSON_AddNumberToObject(resp, "amount", amount);
    cJSON_AddNumberToObject(resp, "payer_new_balance", new_user_balance);
    cJSON_AddNumberToObject(resp, "collection_new_balance", new_col_balance);

    if (p_res) PQclear(p_res);
    PQclear(u_res);
    PQclear(c_res);
    db_disconnect(conn);
    return resp;
}

cJSON *db_api_refund_payment(const char *payer_uuid, const char *payment_uuid) {
    set_error(DB_API_OK, NULL);
    if (!payer_uuid || !payment_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    PGresult *p_res = exec_params(conn,
        "SELECT p.id, p.collection_id::text AS collection_id, p.payer_id::text AS payer_id, p.amount, p.status, "
        "c.iban AS col_iban, c.is_closed, u.iban AS user_iban, c.title AS col_title "
        "FROM collection_payments p "
        "JOIN collections c ON c.id = p.collection_id "
        "JOIN users u ON u.id = p.payer_id "
        "JOIN children ch ON ch.id = p.child_id "
        "WHERE p.id = $1::uuid AND ($2::text = '' OR ch.parent_id::text = $2::text) FOR UPDATE OF p, c, u",
        2, (const char *const[]){ payment_uuid, payer_uuid });
    if (!p_res || PQntuples(p_res) == 0) {
        PQexec(conn, "ROLLBACK");
        if (p_res) PQclear(p_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Payment not found or access denied");
        return NULL;
    }

    const char *status = cell(p_res, 0, "status");
    if (status && strcmp(status, "completed") != 0) {
        PQexec(conn, "ROLLBACK");
        PQclear(p_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Ta wpłata została już zwrócona");
        return NULL;
    }

    const char *is_closed = cell(p_res, 0, "is_closed");
    if (is_closed && (is_closed[0] == 't' || is_closed[0] == '1')) {
        PQexec(conn, "ROLLBACK");
        PQclear(p_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Nie można wycofać wpłaty po zamknięciu zbiórki");
        return NULL;
    }

    double paid_amt = atof(cell(p_res, 0, "amount"));
    const char *cid = cell(p_res, 0, "collection_id");

    /* The treasurer may already have paid part of the money out. The parent gets back what
     * is still on the sub-account; the rest stays as a (partial) payment for the child. */
    PGresult *bal_res = exec_params(conn, "SELECT balance FROM collections WHERE id = $1::uuid FOR UPDATE",
                                    1, (const char *const[]){ cid });
    double col_balance = (bal_res && PQntuples(bal_res) > 0) ? atof(cell(bal_res, 0, "balance")) : 0;
    if (bal_res) PQclear(bal_res);
    if (col_balance < 0.01) {
        PQexec(conn, "ROLLBACK");
        PQclear(p_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Na subkoncie zbiórki nie ma środków do zwrotu - Skarbnik wypłacił już zebrane pieniądze");
        return NULL;
    }
    double amt = paid_amt <= col_balance ? paid_amt : col_balance;
    bool partial = amt < paid_amt - 0.004;
    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amt);
    char rest_str[32];
    snprintf(rest_str, sizeof(rest_str), "%.2f", paid_amt - amt);
    const char *pid = cell(p_res, 0, "payer_id");
    const char *col_iban = cell(p_res, 0, "col_iban");
    const char *user_iban = cell(p_res, 0, "user_iban");
    const char *col_title = cell(p_res, 0, "col_title");

    bool ok = true;
    PGresult *upd_p;
    if (partial) {
        /* keep the unreturned part as a completed payment, record the returned part as refunded */
        upd_p = exec_params(conn, "UPDATE collection_payments SET amount = $2::numeric WHERE id = $1::uuid",
                            2, (const char *const[]){ payment_uuid, rest_str });
        ok = ok && upd_p; if (upd_p) PQclear(upd_p);
        upd_p = exec_params(conn,
            "INSERT INTO collection_payments (collection_id, payer_id, child_id, amount, paid_at, status) "
            "SELECT collection_id, payer_id, child_id, $2::numeric, paid_at, 'refunded' FROM collection_payments WHERE id = $1::uuid",
            2, (const char *const[]){ payment_uuid, amt_str });
    } else {
        upd_p = exec_params(conn, "UPDATE collection_payments SET status = 'refunded' WHERE id = $1::uuid",
                            1, (const char *const[]){ payment_uuid });
    }
    ok = ok && upd_p; if (upd_p) PQclear(upd_p);

    /* Deduct from collection */
    PGresult *upd_c = exec_params(conn, "UPDATE collections SET balance = balance - $2::numeric WHERE id = $1::uuid",
                                  2, (const char *const[]){ cid, amt_str });
    ok = ok && upd_c; if (upd_c) PQclear(upd_c);

    /* Return to parent wallet */
    PGresult *upd_u = exec_params(conn, "UPDATE users SET balance = balance + $2::numeric WHERE id = $1::uuid RETURNING balance",
                                  2, (const char *const[]){ pid, amt_str });
    ok = ok && upd_u;
    double new_balance = (upd_u && PQntuples(upd_u) > 0) ? atof(cell(upd_u, 0, "balance")) : 0;
    if (upd_u) PQclear(upd_u);

    /* Log transaction */
    char desc_buf[256];
    snprintf(desc_buf, sizeof(desc_buf), "Zwrot wpłaty ze zbiórki: %s", col_title ? col_title : "");
    PGresult *tx = exec_params(conn,
        "INSERT INTO wallet_transactions (user_id, collection_id, type, amount, source_iban, destination_iban, description) "
        "VALUES ($1::uuid, $2::uuid, 'collection_refund', $3::numeric, $4, $5, $6)",
        6, (const char *const[]){ pid, cid, amt_str, col_iban, user_iban, desc_buf });
    ok = ok && tx; if (tx) PQclear(tx);

    if (!ok) {
        PQexec(conn, "ROLLBACK");
        PQclear(p_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Nie udało się wycofać wpłaty");
        return NULL;
    }
    PQexec(conn, "COMMIT");
    PQclear(p_res);
    db_disconnect(conn);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddBoolToObject(resp, "partial", partial);
    cJSON_AddNumberToObject(resp, "remaining_paid", paid_amt - amt);
    cJSON_AddNumberToObject(resp, "refunded_amount", amt);
    cJSON_AddNumberToObject(resp, "new_user_balance", new_balance);
    return resp;
}

cJSON *db_api_collection_payout(const char *treasurer_uuid, const char *collection_uuid,
                                double amount, const char *description) {
    set_error(DB_API_OK, NULL);
    if (!treasurer_uuid || !collection_uuid || amount <= 0 || !description) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing payout fields or invalid amount");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    /* Check treasurer ownership and collection balance */
    PGresult *c_res = exec_params(conn,
        "SELECT balance, iban, author_id::text AS author_id, title, is_closed FROM collections WHERE id = $1::uuid FOR UPDATE",
        1, (const char *const[]){ collection_uuid });
    if (!c_res || PQntuples(c_res) == 0) {
        PQexec(conn, "ROLLBACK");
        if (c_res) PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found");
        return NULL;
    }
    const char *closed_flag = cell(c_res, 0, "is_closed");
    if (closed_flag && (closed_flag[0] == 't' || closed_flag[0] == '1')) {
        PQexec(conn, "ROLLBACK");
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Zbiórka jest zamknięta - wypłaty nie są już możliwe");
        return NULL;
    }

    const char *aid = cell(c_res, 0, "author_id");
    if (strcmp(aid, treasurer_uuid) != 0) {
        PQexec(conn, "ROLLBACK");
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Tylko autor zbiórki (Skarbnik) może dokonywać wypłat");
        return NULL;
    }

    double col_balance = atof(cell(c_res, 0, "balance"));
    if (col_balance < amount) {
        PQexec(conn, "ROLLBACK");
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Niewystarczające środki na subkoncie zbiórki");
        return NULL;
    }

    const char *col_iban = cell(c_res, 0, "iban");
    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amount);

    /* Deduct from collection */
    PGresult *upd_c = exec_params(conn, "UPDATE collections SET balance = balance - $2::numeric WHERE id = $1::uuid RETURNING balance",
                                  2, (const char *const[]){ collection_uuid, amt_str });
    double new_col_bal = (upd_c && PQntuples(upd_c) > 0) ? atof(cell(upd_c, 0, "balance")) : 0;
    if (upd_c) PQclear(upd_c);

    /* Add to treasurer wallet */
    PGresult *upd_u = exec_params(conn, "UPDATE users SET balance = balance + $2::numeric WHERE id = $1::uuid RETURNING iban, balance",
                                  2, (const char *const[]){ treasurer_uuid, amt_str });
    const char *u_iban = (upd_u && PQntuples(upd_u) > 0) ? cell(upd_u, 0, "iban") : "";
    double new_u_bal = (upd_u && PQntuples(upd_u) > 0) ? atof(cell(upd_u, 0, "balance")) : 0;

    /* Insert payout record */
    PGresult *p_ins = exec_params(conn,
        "INSERT INTO collection_payouts (collection_id, treasurer_id, amount, description) "
        "VALUES ($1::uuid, $2::uuid, $3::numeric, $4) RETURNING id::text AS id",
        4, (const char *const[]){ collection_uuid, treasurer_uuid, amt_str, description });
    if (p_ins) PQclear(p_ins);

    /* Every payout automatically gets its settlement document (invoice/receipt),
     * visible to all parents; the PDF is rendered by the web client. */
    PGresult *inv_ins = exec_params(conn,
        "INSERT INTO collection_invoices (collection_id, uploader_id, title, amount) VALUES ($1::uuid, $2::uuid, $3, $4::numeric)",
        4, (const char *const[]){ collection_uuid, treasurer_uuid, description, amt_str });
    if (inv_ins) PQclear(inv_ins);

    /* Transaction record */
    PGresult *tx = exec_params(conn,
        "INSERT INTO wallet_transactions (user_id, collection_id, type, amount, source_iban, destination_iban, description) "
        "VALUES ($1::uuid, $2::uuid, 'collection_withdrawal', $3::numeric, $4, $5, $6)",
        6, (const char *const[]){ treasurer_uuid, collection_uuid, amt_str, col_iban, u_iban, description });
    if (tx) PQclear(tx);

    PQexec(conn, "COMMIT");
    if (upd_u) PQclear(upd_u);
    PQclear(c_res);
    db_disconnect(conn);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddNumberToObject(resp, "payout_amount", amount);
    cJSON_AddNumberToObject(resp, "collection_balance", new_col_bal);
    cJSON_AddNumberToObject(resp, "treasurer_balance", new_u_bal);
    return resp;
}

cJSON *db_api_collection_deposit_back(const char *treasurer_uuid, const char *collection_uuid,
                                      double amount, const char *description) {
    set_error(DB_API_OK, NULL);
    if (!treasurer_uuid || !collection_uuid || amount <= 0) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing deposit fields or invalid amount");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    /* Check treasurer wallet balance */
    PGresult *u_res = exec_params(conn, "SELECT balance, iban FROM users WHERE id = $1::uuid FOR UPDATE",
                                  1, (const char *const[]){ treasurer_uuid });
    if (!u_res || PQntuples(u_res) == 0) {
        PQexec(conn, "ROLLBACK");
        if (u_res) PQclear(u_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "User not found");
        return NULL;
    }

    double u_bal = atof(cell(u_res, 0, "balance"));
    if (u_bal < amount) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_BAD_INPUT, "Niewystarczające środki na koncie Skarbnika");
        return NULL;
    }

    const char *u_iban = cell(u_res, 0, "iban");

    /* Check collection */
    PGresult *c_res = exec_params(conn, "SELECT iban, author_id::text AS author_id, is_closed FROM collections WHERE id = $1::uuid FOR UPDATE",
                                  1, (const char *const[]){ collection_uuid });
    if (!c_res || PQntuples(c_res) == 0) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        if (c_res) PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found");
        return NULL;
    }
    const char *dep_closed = cell(c_res, 0, "is_closed");
    if (dep_closed && (dep_closed[0] == 't' || dep_closed[0] == '1')) {
        PQexec(conn, "ROLLBACK");
        PQclear(u_res);
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Zbiórka jest zamknięta - wpłaty zwrotne nie są już możliwe");
        return NULL;
    }

    const char *col_iban = cell(c_res, 0, "iban");
    char amt_str[32];
    snprintf(amt_str, sizeof(amt_str), "%.2f", amount);

    /* Deduct from treasurer */
    PGresult *upd_u = exec_params(conn, "UPDATE users SET balance = balance - $2::numeric WHERE id = $1::uuid RETURNING balance",
                                  2, (const char *const[]){ treasurer_uuid, amt_str });
    double new_u_bal = (upd_u && PQntuples(upd_u) > 0) ? atof(cell(upd_u, 0, "balance")) : 0;
    if (upd_u) PQclear(upd_u);

    /* Add back to collection */
    PGresult *upd_c = exec_params(conn, "UPDATE collections SET balance = balance + $2::numeric WHERE id = $1::uuid RETURNING balance",
                                  2, (const char *const[]){ collection_uuid, amt_str });
    double new_col_bal = (upd_c && PQntuples(upd_c) > 0) ? atof(cell(upd_c, 0, "balance")) : 0;
    if (upd_c) PQclear(upd_c);

    /* Transaction record */
    char desc_buf[256];
    snprintf(desc_buf, sizeof(desc_buf), "Zwrot niewykorzystanych środków: %s", description ? description : "");
    char neg_amt[32];
    snprintf(neg_amt, sizeof(neg_amt), "-%.2f", amount);

    PGresult *tx = exec_params(conn,
        "INSERT INTO wallet_transactions (user_id, collection_id, type, amount, source_iban, destination_iban, description) "
        "VALUES ($1::uuid, $2::uuid, 'collection_deposit_back', $3::numeric, $4, $5, $6)",
        6, (const char *const[]){ treasurer_uuid, collection_uuid, neg_amt, u_iban, col_iban, desc_buf });
    if (tx) PQclear(tx);

    PQexec(conn, "COMMIT");
    PQclear(u_res);
    PQclear(c_res);
    db_disconnect(conn);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddNumberToObject(resp, "deposited_amount", amount);
    cJSON_AddNumberToObject(resp, "collection_balance", new_col_bal);
    cJSON_AddNumberToObject(resp, "treasurer_balance", new_u_bal);
    return resp;
}

cJSON *db_api_close_collection(const char *treasurer_uuid, const char *collection_uuid) {
    set_error(DB_API_OK, NULL);
    if (!treasurer_uuid || !collection_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PQexec(conn, "BEGIN");

    PGresult *c_res = exec_params(conn,
        "SELECT balance, iban, author_id::text AS author_id, title FROM collections WHERE id = $1::uuid FOR UPDATE",
        1, (const char *const[]){ collection_uuid });
    if (!c_res || PQntuples(c_res) == 0) {
        PQexec(conn, "ROLLBACK");
        if (c_res) PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found");
        return NULL;
    }

    const char *aid = cell(c_res, 0, "author_id");
    if (strcmp(aid, treasurer_uuid) != 0 && !db_api_is_admin(treasurer_uuid)) {
        PQexec(conn, "ROLLBACK");
        PQclear(c_res);
        db_disconnect(conn);
        set_error(DB_API_ERR_FORBIDDEN, "Tylko autor zbiórki lub administrator może zamknąć zbiórkę");
        return NULL;
    }

    double remaining_bal = atof(cell(c_res, 0, "balance"));
    const char *col_iban = cell(c_res, 0, "iban");
    const char *col_title = cell(c_res, 0, "title");

    /* Mark closed */
    PGresult *cls = exec_params(conn, "UPDATE collections SET is_closed = true, balance = 0.00 WHERE id = $1::uuid",
                                1, (const char *const[]){ collection_uuid });
    if (cls) PQclear(cls);

    int refunds_count = 0;
    double total_refunded = 0;

    /* If remaining balance > 0, distribute automatic refund back to parents who paid */
    if (remaining_bal > 0.01) {
        /* Find distinct payers and their contributions */
        PGresult *payers_res = exec_params(conn,
            "SELECT p.payer_id::text AS payer_id, u.iban AS user_iban, SUM(p.amount) AS total_paid "
            "FROM collection_payments p "
            "JOIN users u ON u.id = p.payer_id "
            "WHERE p.collection_id = $1::uuid AND p.status = 'completed' "
            "GROUP BY p.payer_id, u.iban",
            1, (const char *const[]){ collection_uuid });

        if (payers_res) {
            int num_payers = PQntuples(payers_res);
            if (num_payers > 0) {
                double total_all_paid = 0;
                for (int i = 0; i < num_payers; i++) {
                    total_all_paid += atof(cell(payers_res, i, "total_paid"));
                }

                for (int i = 0; i < num_payers; i++) {
                    const char *pid = cell(payers_res, i, "payer_id");
                    const char *p_iban = cell(payers_res, i, "user_iban");
                    double paid_by_user = atof(cell(payers_res, i, "total_paid"));
                    double share = total_all_paid > 0 ? (paid_by_user / total_all_paid) : (1.0 / num_payers);
                    double refund_amt = remaining_bal * share;
                    if (refund_amt > 0.009) {
                        char ref_str[32];
                        snprintf(ref_str, sizeof(ref_str), "%.2f", refund_amt);

                        PGresult *u_upd = exec_params(conn,
                            "UPDATE users SET balance = balance + $2::numeric WHERE id = $1::uuid",
                            2, (const char *const[]){ pid, ref_str });
                        if (u_upd) PQclear(u_upd);

                        char desc_buf[256];
                        snprintf(desc_buf, sizeof(desc_buf), "Automatyczny zwrot nadpłaty przy zamknięciu: %s", col_title ? col_title : "");
                        PGresult *tx = exec_params(conn,
                            "INSERT INTO wallet_transactions (user_id, collection_id, type, amount, source_iban, destination_iban, description) "
                            "VALUES ($1::uuid, $2::uuid, 'collection_refund', $3::numeric, $4, $5, $6)",
                            6, (const char *const[]){ pid, collection_uuid, ref_str, col_iban, p_iban, desc_buf });
                        if (tx) PQclear(tx);

                        refunds_count++;
                        total_refunded += refund_amt;
                    }
                }
            }
            PQclear(payers_res);
        }
    }

    PQexec(conn, "COMMIT");
    PQclear(c_res);
    db_disconnect(conn);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "success", true);
    cJSON_AddBoolToObject(resp, "is_closed", true);
    cJSON_AddNumberToObject(resp, "refunded_parents_count", refunds_count);
    cJSON_AddNumberToObject(resp, "total_refunded_amount", total_refunded);
    return resp;
}

cJSON *db_api_get_collection_audit(const char *collection_uuid) {
    set_error(DB_API_OK, NULL);
    if (!collection_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    cJSON *audit = cJSON_CreateObject();

    /* Payments log: who paid for whom, when, amount, status */
    PGresult *p_res = exec_params(conn,
        "SELECT p.id::text AS payment_id, p.amount, p.paid_at, p.status, "
        "ch.parent_id::text AS child_parent_id, "
        "u.name || ' ' || u.surname AS payer_name, "
        "ch.first_name || ' ' || ch.last_name AS child_name "
        "FROM collection_payments p "
        "JOIN users u ON u.id = p.payer_id "
        "JOIN children ch ON ch.id = p.child_id "
        "WHERE p.collection_id = $1::uuid "
        "ORDER BY p.paid_at DESC",
        1, (const char *const[]){ collection_uuid });

    cJSON *payments = cJSON_AddArrayToObject(audit, "payments");
    if (p_res) {
        int n = PQntuples(p_res);
        for (int i = 0; i < n; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "payment_id", cell(p_res, i, "payment_id"));
            cJSON_AddStringToObject(item, "payer_name", cell(p_res, i, "payer_name"));
            cJSON_AddStringToObject(item, "child_name", cell(p_res, i, "child_name"));
            cJSON_AddStringToObject(item, "child_parent_id", cell(p_res, i, "child_parent_id"));
            cJSON_AddNumberToObject(item, "amount", atof(cell(p_res, i, "amount") ? cell(p_res, i, "amount") : "0"));
            cJSON_AddStringToObject(item, "paid_at", cell(p_res, i, "paid_at"));
            cJSON_AddStringToObject(item, "status", cell(p_res, i, "status"));
            cJSON_AddItemToArray(payments, item);
        }
        PQclear(p_res);
    }

    /* Payouts log: withdrawals made from collection account */
    PGresult *po_res = exec_params(conn,
        "SELECT po.id::text AS payout_id, po.amount, po.description, po.created_at, "
        "COALESCE(u.name || ' ' || u.surname, '') AS treasurer_name "
        "FROM collection_payouts po "
        "JOIN users u ON u.id = po.treasurer_id "
        "WHERE po.collection_id = $1::uuid "
        "ORDER BY po.created_at DESC",
        1, (const char *const[]){ collection_uuid });

    cJSON *payouts = cJSON_AddArrayToObject(audit, "payouts");
    if (po_res) {
        int n = PQntuples(po_res);
        for (int i = 0; i < n; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "payout_id", cell(po_res, i, "payout_id"));
            cJSON_AddStringToObject(item, "treasurer_name", cell(po_res, i, "treasurer_name"));
            cJSON_AddNumberToObject(item, "amount", atof(cell(po_res, i, "amount") ? cell(po_res, i, "amount") : "0"));
            cJSON_AddStringToObject(item, "description", cell(po_res, i, "description"));
            cJSON_AddStringToObject(item, "created_at", cell(po_res, i, "created_at"));
            cJSON_AddItemToArray(payouts, item);
        }
        PQclear(po_res);
    }

    db_disconnect(conn);
    return audit;
}

cJSON *db_api_get_collection_invoices(const char *collection_uuid) {
    set_error(DB_API_OK, NULL);
    if (!collection_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT inv.id::text AS id, inv.title, inv.amount, inv.file_url, inv.created_at, "
        "u.name || ' ' || u.surname AS uploader_name "
        "FROM collection_invoices inv "
        "JOIN users u ON u.id = inv.uploader_id "
        "WHERE inv.collection_id = $1::uuid "
        "ORDER BY inv.created_at DESC",
        1, (const char *const[]){ collection_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "id", cell(res, i, "id"));
        cJSON_AddStringToObject(item, "title", cell(res, i, "title"));
        cJSON_AddNumberToObject(item, "amount", atof(cell(res, i, "amount") ? cell(res, i, "amount") : "0"));
        cJSON_AddStringToObject(item, "file_url", cell(res, i, "file_url") ? cell(res, i, "file_url") : "");
        cJSON_AddStringToObject(item, "created_at", cell(res, i, "created_at"));
        cJSON_AddStringToObject(item, "uploader_name", cell(res, i, "uploader_name"));
        cJSON_AddItemToArray(arr, item);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

/* =========================================================================
 * Reports (Raportowanie)
 * ========================================================================= */

cJSON *db_api_report_collection(const char *collection_uuid) {
    set_error(DB_API_OK, NULL);
    if (!collection_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    /* Collection info and totals */
    PGresult *res = exec_params(conn,
        "SELECT c.id::text AS id, c.title, c.amount_per_child, c.iban, c.balance, c.is_closed, "
        "cl.name AS class_name, u.name || ' ' || u.surname AS author_name, "
        "(SELECT COUNT(*) FROM class_memberships cm WHERE cm.class_id = c.class_id AND cm.status = 'approved') AS total_children, "
        "(SELECT COALESCE(SUM(p.amount), 0) FROM collection_payments p WHERE p.collection_id = c.id AND p.status = 'completed') AS total_collected, "
        "(SELECT COALESCE(SUM(po.amount), 0) FROM collection_payouts po WHERE po.collection_id = c.id) AS total_payouts, "
        "(SELECT COALESCE(SUM(inv.amount), 0) FROM collection_invoices inv WHERE inv.collection_id = c.id) AS total_invoices "
        "FROM collections c "
        "JOIN classes cl ON cl.id = c.class_id "
        "JOIN users u ON u.id = c.author_id "
        "WHERE c.id = $1::uuid",
        1, (const char *const[]){ collection_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Collection not found");
        return NULL;
    }

    cJSON *rep = cJSON_CreateObject();
    cJSON_AddStringToObject(rep, "type", "collection_report");
    cJSON_AddStringToObject(rep, "collection_id", cell(res, 0, "id"));
    cJSON_AddStringToObject(rep, "title", cell(res, 0, "title"));
    cJSON_AddStringToObject(rep, "class_name", cell(res, 0, "class_name"));
    cJSON_AddStringToObject(rep, "treasurer", cell(res, 0, "author_name"));
    cJSON_AddStringToObject(rep, "iban", cell(res, 0, "iban"));
    double req_per_child = atof(cell(res, 0, "amount_per_child"));
    int total_ch = atoi(cell(res, 0, "total_children"));
    double total_collected = atof(cell(res, 0, "total_collected"));
    double total_payouts = atof(cell(res, 0, "total_payouts"));
    double total_invoices = atof(cell(res, 0, "total_invoices"));
    double balance = atof(cell(res, 0, "balance"));

    cJSON_AddNumberToObject(rep, "amount_per_child", req_per_child);
    cJSON_AddNumberToObject(rep, "total_children", total_ch);
    cJSON_AddNumberToObject(rep, "expected_total", req_per_child * total_ch);
    cJSON_AddNumberToObject(rep, "total_collected", total_collected);
    cJSON_AddNumberToObject(rep, "total_payouts", total_payouts);
    cJSON_AddNumberToObject(rep, "total_invoices", total_invoices);
    cJSON_AddNumberToObject(rep, "current_balance", balance);
    const char *is_c = cell(res, 0, "is_closed");
    cJSON_AddBoolToObject(rep, "is_closed", is_c && (is_c[0] == 't' || is_c[0] == '1'));

    /* Detailed payment breakdown per child */
    PGresult *d_res = exec_params(conn,
        "SELECT ch.id::text AS child_id, ch.first_name || ' ' || ch.last_name AS child_name, "
        "u.name || ' ' || u.surname AS parent_name, "
        "COALESCE(SUM(p.amount) FILTER (WHERE p.status = 'completed'), 0) AS paid_amount "
        "FROM class_memberships cm "
        "JOIN children ch ON ch.id = cm.child_id "
        "JOIN users u ON u.id = ch.parent_id "
        "LEFT JOIN collection_payments p ON p.child_id = ch.id AND p.collection_id = $1::uuid "
        "WHERE cm.class_id = (SELECT class_id FROM collections WHERE id = $1::uuid) AND cm.status = 'approved' "
        "GROUP BY ch.id, ch.first_name, ch.last_name, u.name, u.surname "
        "ORDER BY ch.last_name",
        1, (const char *const[]){ collection_uuid });

    cJSON *breakdown = cJSON_AddArrayToObject(rep, "items");
    if (d_res) {
        int dn = PQntuples(d_res);
        for (int i = 0; i < dn; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "child_id", cell(d_res, i, "child_id"));
            cJSON_AddStringToObject(item, "child_name", cell(d_res, i, "child_name"));
            cJSON_AddStringToObject(item, "parent_name", cell(d_res, i, "parent_name"));
            double paid = atof(cell(d_res, i, "paid_amount"));
            cJSON_AddNumberToObject(item, "paid_amount", paid);
            cJSON_AddNumberToObject(item, "required_amount", req_per_child);
            cJSON_AddNumberToObject(item, "remaining_amount", (req_per_child - paid > 0) ? (req_per_child - paid) : 0);
            cJSON_AddBoolToObject(item, "settled", paid >= req_per_child);
            cJSON_AddItemToArray(breakdown, item);
        }
        PQclear(d_res);
    }

    PQclear(res);
    db_disconnect(conn);
    return rep;
}

cJSON *db_api_report_child(const char *child_uuid) {
    set_error(DB_API_OK, NULL);
    if (!child_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT ch.id::text AS id, ch.first_name, ch.last_name, ch.birth_date::text AS birth_date, "
        "u.name || ' ' || u.surname AS parent_name "
        "FROM children ch JOIN users u ON u.id = ch.parent_id WHERE ch.id = $1::uuid",
        1, (const char *const[]){ child_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Child not found");
        return NULL;
    }

    cJSON *rep = cJSON_CreateObject();
    cJSON_AddStringToObject(rep, "type", "child_report");
    cJSON_AddStringToObject(rep, "child_id", cell(res, 0, "id"));
    cJSON_AddStringToObject(rep, "first_name", cell(res, 0, "first_name"));
    cJSON_AddStringToObject(rep, "last_name", cell(res, 0, "last_name"));
    cJSON_AddStringToObject(rep, "birth_date", cell(res, 0, "birth_date"));
    cJSON_AddStringToObject(rep, "parent_name", cell(res, 0, "parent_name"));

    /* All collections for child's classes */
    PGresult *col_res = exec_params(conn,
        "SELECT col.id::text AS collection_id, col.title, col.amount_per_child, col.is_closed, cl.name AS class_name, "
        "COALESCE(SUM(p.amount) FILTER (WHERE p.status = 'completed'), 0) AS paid_amount "
        "FROM class_memberships cm "
        "JOIN collections col ON col.class_id = cm.class_id "
        "JOIN classes cl ON cl.id = col.class_id "
        "LEFT JOIN collection_payments p ON p.collection_id = col.id AND p.child_id = cm.child_id "
        "WHERE cm.child_id = $1::uuid AND cm.status = 'approved' "
        "GROUP BY col.id, col.title, col.amount_per_child, col.is_closed, cl.name",
        1, (const char *const[]){ child_uuid });

    cJSON *items = cJSON_AddArrayToObject(rep, "collections");
    double total_req = 0;
    double total_paid = 0;

    if (col_res) {
        int cn = PQntuples(col_res);
        for (int i = 0; i < cn; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "collection_id", cell(col_res, i, "collection_id"));
            cJSON_AddStringToObject(item, "title", cell(col_res, i, "title"));
            cJSON_AddStringToObject(item, "class_name", cell(col_res, i, "class_name"));
            double req = atof(cell(col_res, i, "amount_per_child"));
            double paid = atof(cell(col_res, i, "paid_amount"));
            total_req += req;
            total_paid += paid;
            cJSON_AddNumberToObject(item, "required_amount", req);
            cJSON_AddNumberToObject(item, "paid_amount", paid);
            cJSON_AddBoolToObject(item, "is_settled", paid >= req);
            const char *isc = cell(col_res, i, "is_closed");
            cJSON_AddBoolToObject(item, "is_closed", isc && (isc[0] == 't' || isc[0] == '1'));
            cJSON_AddItemToArray(items, item);
        }
        PQclear(col_res);
    }

    cJSON_AddNumberToObject(rep, "total_required", total_req);
    cJSON_AddNumberToObject(rep, "total_paid", total_paid);
    cJSON_AddNumberToObject(rep, "total_remaining", (total_req - total_paid > 0) ? (total_req - total_paid) : 0);

    PQclear(res);
    db_disconnect(conn);
    return rep;
}

cJSON *db_api_report_class(const char *class_uuid) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT cl.id::text AS id, cl.name, cl.school_name, "
        "COALESCE(u.name || ' ' || u.surname, '') AS treasurer_name, "
        "(SELECT COUNT(*) FROM class_memberships cm WHERE cm.class_id = cl.id AND cm.status = 'approved') AS total_children "
        "FROM classes cl LEFT JOIN users u ON u.id = cl.treasurer_id WHERE cl.id = $1::uuid",
        1, (const char *const[]){ class_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "Class not found");
        return NULL;
    }

    cJSON *rep = cJSON_CreateObject();
    cJSON_AddStringToObject(rep, "type", "class_report");
    cJSON_AddStringToObject(rep, "class_id", cell(res, 0, "id"));
    cJSON_AddStringToObject(rep, "class_name", cell(res, 0, "name"));
    cJSON_AddStringToObject(rep, "school_name", cell(res, 0, "school_name") ? cell(res, 0, "school_name") : "");
    cJSON_AddStringToObject(rep, "treasurer", cell(res, 0, "treasurer_name"));
    int total_ch = atoi(cell(res, 0, "total_children"));
    cJSON_AddNumberToObject(rep, "total_children", total_ch);

    /* Collections list */
    PGresult *cols = exec_params(conn,
        "SELECT c.id::text AS id, c.title, c.amount_per_child, c.balance, c.is_closed, "
        "(SELECT COALESCE(SUM(p.amount), 0) FROM collection_payments p WHERE p.collection_id = c.id AND p.status = 'completed') AS total_collected, "
        "(SELECT COALESCE(SUM(po.amount), 0) FROM collection_payouts po WHERE po.collection_id = c.id) AS total_payouts, "
        "(SELECT COALESCE(SUM(inv.amount), 0) FROM collection_invoices inv WHERE inv.collection_id = c.id) AS total_invoices "
        "FROM collections c WHERE c.class_id = $1::uuid ORDER BY c.created_at DESC",
        1, (const char *const[]){ class_uuid });

    cJSON *items = cJSON_AddArrayToObject(rep, "collections");
    double sum_collected = 0;
    double sum_payouts = 0;
    double sum_invoices = 0;
    double sum_balance = 0;

    if (cols) {
        int cn = PQntuples(cols);
        for (int i = 0; i < cn; i++) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "id", cell(cols, i, "id"));
            cJSON_AddStringToObject(item, "title", cell(cols, i, "title"));
            cJSON_AddNumberToObject(item, "amount_per_child", atof(cell(cols, i, "amount_per_child")));
            double collected = atof(cell(cols, i, "total_collected"));
            double payouts = atof(cell(cols, i, "total_payouts"));
            double invoices = atof(cell(cols, i, "total_invoices"));
            double bal = atof(cell(cols, i, "balance"));
            sum_collected += collected;
            sum_payouts += payouts;
            sum_invoices += invoices;
            sum_balance += bal;

            cJSON_AddNumberToObject(item, "total_collected", collected);
            cJSON_AddNumberToObject(item, "total_payouts", payouts);
            cJSON_AddNumberToObject(item, "total_invoices", invoices);
            cJSON_AddNumberToObject(item, "current_balance", bal);
            const char *isc = cell(cols, i, "is_closed");
            cJSON_AddBoolToObject(item, "is_closed", isc && (isc[0] == 't' || isc[0] == '1'));
            cJSON_AddItemToArray(items, item);
        }
        PQclear(cols);
    }

    cJSON_AddNumberToObject(rep, "overall_collected", sum_collected);
    cJSON_AddNumberToObject(rep, "overall_payouts", sum_payouts);
    cJSON_AddNumberToObject(rep, "overall_invoices", sum_invoices);
    cJSON_AddNumberToObject(rep, "overall_balance", sum_balance);

    PQclear(res);
    db_disconnect(conn);
    return rep;
}

/* =========================================================================
 * Chat
 * ========================================================================= */

cJSON *db_api_get_class_chat(const char *class_uuid, int limit) {
    set_error(DB_API_OK, NULL);
    if (!class_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    char lim_str[16];
    snprintf(lim_str, sizeof(lim_str), "%d", limit > 0 ? limit : 50);

    PGresult *res = exec_params(conn,
        "SELECT m.id::text AS id, m.sender_id::text AS sender_id, "
        "u.name || ' ' || u.surname AS sender_name, u.avatar_url, m.message, m.created_at "
        "FROM chat_messages m "
        "JOIN users u ON u.id = m.sender_id "
        "WHERE m.class_id = $1::uuid "
        "ORDER BY m.created_at ASC LIMIT $2::int",
        2, (const char *const[]){ class_uuid, lim_str });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "id", cell(res, i, "id"));
        cJSON_AddStringToObject(msg, "sender_id", cell(res, i, "sender_id"));
        cJSON_AddStringToObject(msg, "sender_name", cell(res, i, "sender_name"));
        cJSON_AddStringToObject(msg, "avatar_url", cell(res, i, "avatar_url") ? cell(res, i, "avatar_url") : "");
        cJSON_AddStringToObject(msg, "message", cell(res, i, "message"));
        cJSON_AddStringToObject(msg, "created_at", cell(res, i, "created_at"));
        cJSON_AddItemToArray(arr, msg);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_add_class_chat_message(const char *sender_uuid, const char *class_uuid, const char *message) {
    set_error(DB_API_OK, NULL);
    if (!sender_uuid || !class_uuid || !message || !message[0]) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing sender, class, or message body");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "INSERT INTO chat_messages (class_id, sender_id, message) "
        "VALUES ($1::uuid, $2::uuid, $3) "
        "RETURNING id::text AS id, created_at",
        3, (const char *const[]){ class_uuid, sender_uuid, message });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to post chat message");
        return NULL;
    }

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(msg, "class_id", class_uuid);
    cJSON_AddStringToObject(msg, "sender_id", sender_uuid);
    cJSON_AddStringToObject(msg, "message", message);
    cJSON_AddStringToObject(msg, "created_at", cell(res, 0, "created_at"));

    PQclear(res);
    db_disconnect(conn);
    return msg;
}

cJSON *db_api_get_direct_chat_threads(const char *user_uuid) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "SELECT DISTINCT u.id::text AS user_id, u.name || ' ' || u.surname AS user_name, u.email, u.avatar_url, "
        "(SELECT message FROM chat_messages m "
        " WHERE (m.sender_id = $1::uuid AND m.recipient_id = u.id) OR (m.sender_id = u.id AND m.recipient_id = $1::uuid) "
        " ORDER BY m.created_at DESC LIMIT 1) AS last_message, "
        "(SELECT created_at FROM chat_messages m "
        " WHERE (m.sender_id = $1::uuid AND m.recipient_id = u.id) OR (m.sender_id = u.id AND m.recipient_id = $1::uuid) "
        " ORDER BY m.created_at DESC LIMIT 1) AS last_time "
        "FROM users u "
        "WHERE u.id <> $1::uuid AND EXISTS ("
        "  SELECT 1 FROM chat_messages m "
        "  WHERE (m.sender_id = $1::uuid AND m.recipient_id = u.id) OR (m.sender_id = u.id AND m.recipient_id = $1::uuid)"
        ") "
        "ORDER BY last_time DESC NULLS LAST",
        1, (const char *const[]){ user_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "user_id", cell(res, i, "user_id"));
        cJSON_AddStringToObject(item, "user_name", cell(res, i, "user_name"));
        cJSON_AddStringToObject(item, "email", cell(res, i, "email"));
        cJSON_AddStringToObject(item, "avatar_url", cell(res, i, "avatar_url") ? cell(res, i, "avatar_url") : "");
        cJSON_AddStringToObject(item, "last_message", cell(res, i, "last_message") ? cell(res, i, "last_message") : "");
        cJSON_AddStringToObject(item, "last_time", cell(res, i, "last_time") ? cell(res, i, "last_time") : "");
        cJSON_AddItemToArray(arr, item);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_get_direct_chat(const char *user_uuid, const char *other_uuid, int limit) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid || !other_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    char lim_str[16];
    snprintf(lim_str, sizeof(lim_str), "%d", limit > 0 ? limit : 50);

    PGresult *res = exec_params(conn,
        "SELECT m.id::text AS id, m.sender_id::text AS sender_id, m.recipient_id::text AS recipient_id, "
        "u.name || ' ' || u.surname AS sender_name, m.message, m.created_at "
        "FROM chat_messages m "
        "JOIN users u ON u.id = m.sender_id "
        "WHERE (m.sender_id = $1::uuid AND m.recipient_id = $2::uuid) "
        "   OR (m.sender_id = $2::uuid AND m.recipient_id = $1::uuid) "
        "ORDER BY m.created_at ASC LIMIT $3::int",
        3, (const char *const[]){ user_uuid, other_uuid, lim_str });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "id", cell(res, i, "id"));
        cJSON_AddStringToObject(msg, "sender_id", cell(res, i, "sender_id"));
        cJSON_AddStringToObject(msg, "recipient_id", cell(res, i, "recipient_id"));
        cJSON_AddStringToObject(msg, "sender_name", cell(res, i, "sender_name"));
        cJSON_AddStringToObject(msg, "message", cell(res, i, "message"));
        cJSON_AddStringToObject(msg, "created_at", cell(res, i, "created_at"));
        cJSON_AddItemToArray(arr, msg);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_add_direct_chat_message(const char *sender_uuid, const char *recipient_uuid, const char *message) {
    set_error(DB_API_OK, NULL);
    if (!sender_uuid || !recipient_uuid || !message || !message[0]) {
        set_error(DB_API_ERR_BAD_INPUT, "Missing sender, recipient, or message text");
        return NULL;
    }

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "INSERT INTO chat_messages (sender_id, recipient_id, message) "
        "VALUES ($1::uuid, $2::uuid, $3) "
        "RETURNING id::text AS id, created_at",
        3, (const char *const[]){ sender_uuid, recipient_uuid, message });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_QUERY, "Failed to send direct message");
        return NULL;
    }

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "id", cell(res, 0, "id"));
    cJSON_AddStringToObject(msg, "sender_id", sender_uuid);
    cJSON_AddStringToObject(msg, "recipient_id", recipient_uuid);
    cJSON_AddStringToObject(msg, "message", message);
    cJSON_AddStringToObject(msg, "created_at", cell(res, 0, "created_at"));

    PQclear(res);
    db_disconnect(conn);
    return msg;
}

/* =========================================================================
 * Admin Panel
 * ========================================================================= */

cJSON *db_api_admin_get_users(void) {
    set_error(DB_API_OK, NULL);
    PGconn *conn = db_connect();
    if (!conn) return NULL;

    /* Account administration only: no bank data and no class/treasurer information
     * (the informational 'treasurer' role is hidden from the administrator). */
    PGresult *res = exec_params(conn,
        "SELECT u.id::text AS id, u.email, u.name, u.surname, u.phone, u.is_blocked, u.created_at, "
        "COALESCE(STRING_AGG(r.name, ', ' ORDER BY r.name) FILTER (WHERE r.name <> 'treasurer'), '') AS roles_str "
        "FROM users u "
        "LEFT JOIN users_roles ur ON ur.user_id = u.id "
        "LEFT JOIN roles r ON r.id = ur.role_id "
        "GROUP BY u.id, u.email, u.name, u.surname, u.phone, u.is_blocked, u.created_at "
        "ORDER BY u.created_at ASC",
        0, NULL);
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    int n = PQntuples(res);
    for (int i = 0; i < n; i++) {
        cJSON *u = cJSON_CreateObject();
        cJSON_AddStringToObject(u, "id", cell(res, i, "id"));
        cJSON_AddStringToObject(u, "email", cell(res, i, "email"));
        cJSON_AddStringToObject(u, "name", cell(res, i, "name"));
        cJSON_AddStringToObject(u, "surname", cell(res, i, "surname"));
        cJSON_AddStringToObject(u, "phone", cell(res, i, "phone") ? cell(res, i, "phone") : "");
        const char *ib = cell(res, i, "is_blocked");
        cJSON_AddBoolToObject(u, "is_blocked", ib && (ib[0] == 't' || ib[0] == '1'));
        cJSON_AddStringToObject(u, "roles", cell(res, i, "roles_str") ? cell(res, i, "roles_str") : "");
        cJSON_AddStringToObject(u, "created_at", cell(res, i, "created_at"));
        cJSON_AddItemToArray(arr, u);
    }

    PQclear(res);
    db_disconnect(conn);
    return arr;
}

cJSON *db_api_admin_toggle_block_user(const char *user_uuid) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;

    PGconn *conn = db_connect();
    if (!conn) return NULL;

    PGresult *res = exec_params(conn,
        "UPDATE users SET is_blocked = NOT is_blocked WHERE id = $1::uuid RETURNING id::text AS id, is_blocked",
        1, (const char *const[]){ user_uuid });
    if (!res || PQntuples(res) == 0) {
        if (res) PQclear(res);
        db_disconnect(conn);
        set_error(DB_API_ERR_NOT_FOUND, "User not found");
        return NULL;
    }

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddStringToObject(resp, "id", cell(res, 0, "id"));
    const char *ib = cell(res, 0, "is_blocked");
    bool is_b = ib && (ib[0] == 't' || ib[0] == '1');
    cJSON_AddBoolToObject(resp, "is_blocked", is_b);

    /* If blocked, remove any active sessions */
    if (is_b) {
        PGresult *s_del = exec_params(conn, "DELETE FROM sessions WHERE user_id = $1::uuid", 1, (const char *const[]){ user_uuid });
        if (s_del) PQclear(s_del);
    }

    PQclear(res);
    db_disconnect(conn);
    return resp;
}


/* =========================================================================
 * Membership / administration helpers
 * ========================================================================= */

static bool exists_query(const char *sql, int n, const char *const *vals) {
    PGconn *conn = db_connect();
    if (!conn) return false;
    PGresult *res = exec_params(conn, sql, n, vals);
    bool ok = res && PQntuples(res) > 0;
    if (res) PQclear(res);
    db_disconnect(conn);
    return ok;
}

bool db_api_is_class_member(const char *user_uuid, const char *class_uuid) {
    if (!user_uuid || !class_uuid) return false;
    return exists_query(
        "SELECT 1 FROM classes cl WHERE cl.id::text = $2 AND (cl.treasurer_id::text = $1 OR cl.created_by::text = $1) "
        "UNION ALL "
        "SELECT 1 FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id "
        "WHERE cm.class_id::text = $2 AND cm.status = 'approved' AND ch.parent_id::text = $1",
        2, (const char *const[]){ user_uuid, class_uuid });
}

bool db_api_can_view_collection(const char *user_uuid, const char *collection_uuid) {
    if (!user_uuid || !collection_uuid) return false;
    return exists_query(
        "SELECT 1 FROM collections c JOIN classes cl ON cl.id = c.class_id "
        "WHERE c.id::text = $2 AND (cl.treasurer_id::text = $1 OR cl.created_by::text = $1 OR EXISTS ("
        "  SELECT 1 FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id "
        "  WHERE cm.class_id = c.class_id AND cm.status = 'approved' AND ch.parent_id::text = $1))",
        2, (const char *const[]){ user_uuid, collection_uuid });
}

bool db_api_can_view_child(const char *user_uuid, const char *child_uuid) {
    if (!user_uuid || !child_uuid) return false;
    return exists_query(
        "SELECT 1 FROM children ch WHERE ch.id::text = $2 AND ch.parent_id::text = $1 "
        "UNION ALL "
        "SELECT 1 FROM class_memberships cm JOIN classes cl ON cl.id = cm.class_id "
        "WHERE cm.child_id::text = $2 AND (cl.treasurer_id::text = $1 OR cl.created_by::text = $1)",
        2, (const char *const[]){ user_uuid, child_uuid });
}

cJSON *db_api_get_chat_contacts(const char *user_uuid, bool is_admin) {
    set_error(DB_API_OK, NULL);
    if (!user_uuid) return NULL;
    PGconn *conn = db_connect();
    if (!conn) return NULL;

    /* Administrator <-> every user (account support, no class context);
     * parent/treasurer <-> owner, treasurer and other parents of the classes they belong to,
     * plus the platform administrators. The client filters this list with a search box. */
    PGresult *res = is_admin
        ? exec_params(conn,
            "SELECT u.id::text AS id, u.name || ' ' || u.surname AS name, u.email, u.avatar_url, 'Użytkownik' AS relation "
            "FROM users u WHERE u.id::text <> $1 AND NOT EXISTS ("
            "  SELECT 1 FROM users_roles ur JOIN roles r ON r.id = ur.role_id WHERE ur.user_id = u.id AND r.name = 'admin') "
            "ORDER BY u.surname, u.name",
            1, (const char *const[]){ user_uuid })
        : exec_params(conn,
            "WITH my_classes AS ("
            "  SELECT cl.id FROM classes cl WHERE cl.treasurer_id::text = $1 OR cl.created_by::text = $1 "
            "  UNION SELECT cm.class_id FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id "
            "        WHERE cm.status = 'approved' AND ch.parent_id::text = $1), "
            "people AS ("
            "  SELECT cl.treasurer_id AS uid, 'Skarbnik: ' || cl.name AS relation, 1 AS prio FROM classes cl "
            "        WHERE cl.id IN (SELECT id FROM my_classes) AND cl.treasurer_id IS NOT NULL "
            "  UNION SELECT cl.created_by, 'Założyciel: ' || cl.name, 2 FROM classes cl "
            "        WHERE cl.id IN (SELECT id FROM my_classes) AND cl.created_by IS NOT NULL "
            "  UNION SELECT ch.parent_id, 'Rodzic: ' || cl.name || ' (' || string_agg(ch.first_name, ', ') || ')', 3 "
            "        FROM class_memberships cm JOIN children ch ON ch.id = cm.child_id JOIN classes cl ON cl.id = cm.class_id "
            "        WHERE cm.status = 'approved' AND cm.class_id IN (SELECT id FROM my_classes) "
            "        GROUP BY ch.parent_id, cl.name "
            "  UNION SELECT ur.user_id, 'Administrator', 4 FROM users_roles ur JOIN roles r ON r.id = ur.role_id "
            "        WHERE r.name = 'admin') "
            "SELECT id, name, email, avatar_url, relation FROM ("
            "  SELECT DISTINCT ON (u.id) u.id::text AS id, u.name || ' ' || u.surname AS name, u.surname, u.email, u.avatar_url, p.relation "
            "  FROM people p JOIN users u ON u.id = p.uid WHERE u.id::text <> $1 AND NOT u.is_blocked ORDER BY u.id, p.prio) x "
            "ORDER BY x.surname, x.name",
            1, (const char *const[]){ user_uuid });
    if (!res) { db_disconnect(conn); return NULL; }

    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < PQntuples(res); i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "user_id", cell(res, i, "id"));
        cJSON_AddStringToObject(item, "user_name", cell(res, i, "name"));
        cJSON_AddStringToObject(item, "email", cell(res, i, "email"));
        cJSON_AddStringToObject(item, "avatar_url", cell(res, i, "avatar_url") ? cell(res, i, "avatar_url") : "");
        cJSON_AddStringToObject(item, "relation", cell(res, i, "relation") ? cell(res, i, "relation") : "");
        cJSON_AddItemToArray(arr, item);
    }
    PQclear(res);
    db_disconnect(conn);
    return arr;
}
