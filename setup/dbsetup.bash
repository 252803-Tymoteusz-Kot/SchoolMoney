#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# SchoolMoney - Local Database Setup (dbsetup = clear + migrate + seed)
#
# Sets up the local PostgreSQL database for SchoolMoney:
#   1. Applies all migrations from database/migrations/
#   2. Loads the initial demo seed data from database/seeds/seed.sql
#
# Connection parameters can be overridden via environment variables:
#   DB_HOST, DB_PORT, DB_NAME, DB_USER, DB_PASSWORD
# ---------------------------------------------------------------------------

set -euo pipefail

log() { printf '[schoolmoney][setup] %s\n' "$*"; }
err() { printf '[schoolmoney][setup][ERROR] %s\n' "$*" >&2; }

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

export DB_NAME="${DB_NAME:-schoolmoney}"
export DB_USER="${DB_USER:-schoolmoney_user}"
export DB_PASSWORD="${DB_PASSWORD:-1234}"
export DB_HOST="${DB_HOST:-localhost}"
export DB_PORT="${DB_PORT:-5432}"
export PGPASSWORD="$DB_PASSWORD"

MIGRATIONS_DIR="$PROJECT_ROOT/database/migrations"
SEEDS_FILE="$PROJECT_ROOT/database/seeds/seed.sql"

log "Starting local database setup for '$DB_NAME' on $DB_HOST:$DB_PORT (user: $DB_USER)..."

# Ensure PostgreSQL container is running if docker is available and no local postgres service
if ! command -v psql >/dev/null 2>&1 && command -v docker >/dev/null 2>&1; then
    if ! docker ps --format '{{.Names}}' | grep -q '^schoolmoney-db$'; then
        if docker ps -a --format '{{.Names}}' | grep -q '^schoolmoney-db$'; then
            log "Starting existing schoolmoney-db container..."
            docker start schoolmoney-db >/dev/null
        else
            log "Launching new schoolmoney-db container on port $DB_PORT..."
            docker run -d --name schoolmoney-db \
                -e POSTGRES_DB="$DB_NAME" \
                -e POSTGRES_USER="$DB_USER" \
                -e POSTGRES_PASSWORD="$DB_PASSWORD" \
                -p "$DB_PORT:5432" postgres:17-alpine >/dev/null
            sleep 2
        fi
    fi
fi

# Ensure database and user exist if native postgres and sudo are available
if command -v sudo >/dev/null 2>&1 && sudo -n true 2>/dev/null && command -v psql >/dev/null 2>&1; then
    sudo -u postgres psql -qtAc "SELECT 1 FROM pg_roles WHERE rolname='$DB_USER'" | grep -q 1 || \
        sudo -u postgres psql -c "CREATE USER \"$DB_USER\" WITH PASSWORD '$DB_PASSWORD' CREATEDB"
    sudo -u postgres psql -qtAc "SELECT 1 FROM pg_database WHERE datname='$DB_NAME'" | grep -q 1 || \
        sudo -u postgres createdb -O "$DB_USER" "$DB_NAME"
fi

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

log "Applying migrations..."
shopt -s nullglob
for file in "$MIGRATIONS_DIR"/*.sql; do
    log "  -> Applying $(basename "$file")"
    exec_sql_file "$file"
done
shopt -u nullglob

if [ -f "$SEEDS_FILE" ]; then
    log "Loading seed data from $(basename "$SEEDS_FILE")..."
    exec_sql_file "$SEEDS_FILE"
    log "Seed data loaded successfully."
fi

log "Local database setup completed successfully!"
