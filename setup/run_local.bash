#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# SchoolMoney - Local Application Runner
#
# Launches the compiled backend application binary (schoolmoney_app) locally.
# Defaults to HTTPS on port 8443 and HTTP redirect on port 8080.
# ---------------------------------------------------------------------------

set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="$PROJECT_ROOT/schoolmoney_app"

if [ ! -f "$BIN" ]; then
    printf '[schoolmoney][ERROR] Binary %s not found. Building backend first...\n' "$BIN" >&2
    if command -v docker >/dev/null 2>&1; then
        docker run --rm -v "$PROJECT_ROOT:/app" -w /app schoolmoney-builder bash -c "
            cmake -S backend/cmake -B backend/cmake/build -G Ninja && cmake --build backend/cmake/build
        "
    else
        cmake --build "$PROJECT_ROOT/backend/cmake/build"
    fi
fi

export SCHOOLMONEY_SERVER_PORT="${SCHOOLMONEY_SERVER_PORT:-8443}"
export SCHOOLMONEY_HTTP_REDIRECT_PORT="${SCHOOLMONEY_HTTP_REDIRECT_PORT:-8080}"
export DB_NAME="${DB_NAME:-schoolmoney}"
export DB_USER="${DB_USER:-schoolmoney_user}"
export DB_PASSWORD="${DB_PASSWORD:-1234}"
export DB_HOST="${DB_HOST:-localhost}"
export DB_PORT="${DB_PORT:-5432}"

# Ensure database is accessible
if ! systemctl is-active --quiet postgresql && command -v docker >/dev/null 2>&1; then
    if docker ps -a --format '{{.Names}}' | grep -q '^schoolmoney-db$'; then
        if ! docker ps --format '{{.Names}}' | grep -q '^schoolmoney-db$'; then
            printf '[schoolmoney] Starting PostgreSQL database container (schoolmoney-db)...\n'
            docker start schoolmoney-db >/dev/null
            sleep 1
        fi
    fi
fi

cd "$PROJECT_ROOT"
"$PROJECT_ROOT/setup/gen_cert.bash"
printf '[schoolmoney] Starting SchoolMoney server on https://localhost:%s (HTTP redirect on http://localhost:%s)...\n' \
    "$SCHOOLMONEY_SERVER_PORT" "$SCHOOLMONEY_HTTP_REDIRECT_PORT"

# Check if required shared libraries are present natively on the host
HAS_MISSING_LIBS=0
if command -v ldd >/dev/null 2>&1; then
    if ldd "$BIN" 2>&1 | grep -q "not found"; then
        HAS_MISSING_LIBS=1
    fi
fi

if [ "$HAS_MISSING_LIBS" -eq 1 ] && command -v docker >/dev/null 2>&1; then
    printf '[schoolmoney] Running inside Debian 13 runtime container (schoolmoney-builder)...\n'
    exec docker run --rm -it --network host --security-opt seccomp=unconfined \
        -e SCHOOLMONEY_SERVER_PORT="$SCHOOLMONEY_SERVER_PORT" \
        -e SCHOOLMONEY_HTTP_REDIRECT_PORT="$SCHOOLMONEY_HTTP_REDIRECT_PORT" \
        -e DB_NAME="$DB_NAME" \
        -e DB_USER="$DB_USER" \
        -e DB_PASSWORD="$DB_PASSWORD" \
        -e DB_HOST="$DB_HOST" \
        -e DB_PORT="$DB_PORT" \
        -v "$PROJECT_ROOT:/app" \
        -w /app \
        schoolmoney-builder ./schoolmoney_app
else
    exec "$BIN"
fi
