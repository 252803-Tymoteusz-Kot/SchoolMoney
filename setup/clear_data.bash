#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# SchoolMoney - Local Clear Data
#
# Truncates all tables and re-seeds default roles without dropping tables.
# ---------------------------------------------------------------------------

set -euo pipefail

log() { printf '[schoolmoney][clear-data] %s\n' "$*"; }
err() { printf '[schoolmoney][clear-data][ERROR] %s\n' "$*" >&2; }

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

export DB_NAME="${DB_NAME:-schoolmoney}"
export DB_USER="${DB_USER:-schoolmoney_user}"
export DB_PASSWORD="${DB_PASSWORD:-1234}"
export DB_HOST="${DB_HOST:-localhost}"
export DB_PORT="${DB_PORT:-5432}"
export PGPASSWORD="$DB_PASSWORD"

CLEAR_FILE="$PROJECT_ROOT/database/clear_data.sql"

exec_sql_file() {
    local file="$1"
    if command -v psql >/dev/null 2>&1; then
        psql -h "$DB_HOST" -p "$DB_PORT" -U "$DB_USER" -d "$DB_NAME" -v ON_ERROR_STOP=1 -f "$file" >/dev/null
    elif command -v docker >/dev/null 2>&1 && docker ps --format '{{.Names}}' | grep -q '^schoolmoney-db$'; then
        docker exec -i schoolmoney-db psql -U "$DB_USER" -d "$DB_NAME" -v ON_ERROR_STOP=1 < "$file" >/dev/null
    else
        err "No psql client or schoolmoney-db container found."
        exit 1
    fi
}

log "Clearing data from database '$DB_NAME'..."
if [ -f "$CLEAR_FILE" ]; then
    exec_sql_file "$CLEAR_FILE"
    log "Data cleared successfully."
fi
