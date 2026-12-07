#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# SchoolMoney - Local Database Reset (dbreset = drop schema + migrate + seed)
#
# Completely drops public schema, re-applies migrations, and loads seed data.
# ---------------------------------------------------------------------------

set -euo pipefail

log() { printf '[schoolmoney][reset] %s\n' "$*"; }
err() { printf '[schoolmoney][reset][ERROR] %s\n' "$*" >&2; }

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

export DB_NAME="${DB_NAME:-schoolmoney}"
export DB_USER="${DB_USER:-schoolmoney_user}"
export DB_PASSWORD="${DB_PASSWORD:-1234}"
export DB_HOST="${DB_HOST:-localhost}"
export DB_PORT="${DB_PORT:-5432}"
export PGPASSWORD="$DB_PASSWORD"

RESET_FILE="$PROJECT_ROOT/database/reset.sql"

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

log "Resetting database schema for '$DB_NAME'..."
if [ -f "$RESET_FILE" ]; then
    exec_sql_file "$RESET_FILE"
fi

log "Running dbsetup to re-apply migrations and seed data..."
exec "$PROJECT_ROOT/setup/dbsetup.bash"
