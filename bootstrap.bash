#!/usr/bin/env bash
set -euo pipefail

# ---------------------------------------------------------------------------
# SchoolMoney - Project Bootstrap Script
# Provisions a local development environment on Arch Linux (pacman):
#   - Installs C23 build toolchain and libraries (CMake, Ninja, GCC, OpenSSL, liburing, libpq, cJSON, libjwt)
#   - Configures local PostgreSQL database, role and applies schema + seeds
#   - Installs Bun package manager and builds the Svelte 5 frontend
#   - Configures and compiles the SchoolMoney backend binary
# ---------------------------------------------------------------------------

log() { printf '[schoolmoney][bootstrap] %s\n' "$*"; }
err() { printf '[schoolmoney][bootstrap][ERROR] %s\n' "$*" >&2; }

require_cmd() {
    if ! command -v "$1" >/dev/null 2>&1; then
        err "Required command not found: $1"
        exit 1
    fi
}

# --- Database configuration (override via environment) ---------------------
export DB_NAME="${DB_NAME:-schoolmoney}"
export DB_USER="${DB_USER:-schoolmoney_user}"
export DB_PASSWORD="${DB_PASSWORD:-1234}"
export DB_HOST="${DB_HOST:-localhost}"
export DB_PORT="${DB_PORT:-5432}"
export PGPASSWORD="$DB_PASSWORD"
SKIP_SEED="${SKIP_SEED:-0}"

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MIGRATIONS_DIR="$PROJECT_ROOT/database/migrations"
SEEDS_FILE="$PROJECT_ROOT/database/seeds/seed.sql"

echo "================================================================="
echo "=== Starting SchoolMoney Environment Bootstrap                ==="
echo "================================================================="

SUDO_CMD=""
if [ "$(id -u)" -ne 0 ] && command -v sudo >/dev/null 2>&1; then
    SUDO_CMD="sudo"
fi

install_libjwt_from_source() {
    log "Building libjwt from source into /usr/local..."
    local tmp_dir
    tmp_dir="$(mktemp -d)"
    git clone --depth 1 --branch v1.17.2 https://github.com/benmcollins/libjwt.git "$tmp_dir/libjwt"
    cmake -S "$tmp_dir/libjwt" -B "$tmp_dir/libjwt/build" -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr/local \
        -DBUILD_SHARED_LIBS=ON \
        -DENABLE_TESTS=OFF
    cmake --build "$tmp_dir/libjwt/build"
    $SUDO_CMD cmake --install "$tmp_dir/libjwt/build"
    echo "/usr/local/lib" | $SUDO_CMD tee /etc/ld.so.conf.d/schoolmoney-usr-local.conf >/dev/null
    $SUDO_CMD ldconfig
    rm -rf "$tmp_dir"
}

if command -v pacman >/dev/null 2>&1; then
    log "Detected Arch Linux (pacman). Installing system packages and C23 dependencies..."
    ARCH_PACKAGES=(
        base-devel
        clang
        cmake
        doxygen
        ninja
        openssl
        cjson
        postgresql-libs
        postgresql
        liburing
        curl
        git
        tar
        gzip
        ca-certificates
        bun
    )
    $SUDO_CMD pacman -Syu --needed --noconfirm "${ARCH_PACKAGES[@]}"

    # Ensure libjwt is available (AUR package or source build)
    if ! pkg-config --exists libjwt 2>/dev/null && [ ! -f /usr/include/jwt.h ] && [ ! -f /usr/local/include/jwt.h ]; then
        if command -v paru >/dev/null 2>&1; then
            log "Installing libjwt from AUR using paru..."
            paru -S --needed --noconfirm libjwt
        elif command -v yay >/dev/null 2>&1; then
            log "Installing libjwt from AUR using yay..."
            yay -S --needed --noconfirm libjwt
        else
            install_libjwt_from_source
        fi
    fi

    # Initialize PostgreSQL data directory on Arch if not yet initialized
    if ! $SUDO_CMD test -f /var/lib/postgres/data/PG_VERSION; then
        log "Initializing PostgreSQL data directory in /var/lib/postgres/data..."
        $SUDO_CMD install -d -o postgres -g postgres -m 700 /var/lib/postgres/data
        $SUDO_CMD -u postgres initdb --locale=C.UTF-8 --encoding=UTF8 -D /var/lib/postgres/data
    fi

    log "Starting and enabling PostgreSQL systemd service..."
    $SUDO_CMD systemctl enable --now postgresql

else
    err "Unsupported distribution. Only Arch Linux (pacman) is supported by this bootstrap script."
    exit 1
fi

# --- Configure PostgreSQL Role & Database ----------------------------------
if command -v psql >/dev/null 2>&1; then
    if ! $SUDO_CMD -u postgres psql -qtAc "SELECT 1 FROM pg_roles WHERE rolname='$DB_USER'" | grep -q 1; then
        log "Creating PostgreSQL user $DB_USER..."
        $SUDO_CMD -u postgres psql -c "CREATE USER \"$DB_USER\" WITH PASSWORD '$DB_PASSWORD' CREATEDB"
    else
        $SUDO_CMD -u postgres psql -c "ALTER USER \"$DB_USER\" WITH PASSWORD '$DB_PASSWORD'"
    fi

    if ! $SUDO_CMD -u postgres psql -qtAc "SELECT 1 FROM pg_database WHERE datname='$DB_NAME'" | grep -q 1; then
        log "Creating PostgreSQL database $DB_NAME..."
        $SUDO_CMD -u postgres createdb -O "$DB_USER" "$DB_NAME"
    fi
fi

# --- Apply Database Schema (using setup script) ----------------------------
if [ -f "$PROJECT_ROOT/setup/dbsetup.bash" ] && [ -d "$MIGRATIONS_DIR" ]; then
    log "Running local database migrations and seed data setup..."
    "$PROJECT_ROOT/setup/dbsetup.bash"
else
    log "Skipping database migrations (database/migrations directory not found)."
fi

# --- Frontend Package Manager (Bun) ----------------------------------------
BUN_PATH="$HOME/.bun/bin"
if ! command -v bun >/dev/null 2>&1; then
    if [ -x "$BUN_PATH/bun" ]; then
        export PATH="$BUN_PATH:$PATH"
    else
        log "Bun not found. Installing Bun for current user..."
        curl -fsSL https://bun.sh/install | bash
        export PATH="$BUN_PATH:$PATH"
    fi
fi
log "Bun version: $(bun --version)"

# --- Install & Build Frontend ---------------------------------------------
if [ -d "$PROJECT_ROOT/frontend" ]; then
    log "Installing frontend dependencies..."
    (cd "$PROJECT_ROOT/frontend" && bun install)
    log "Building Svelte 5 frontend bundle..."
    (cd "$PROJECT_ROOT/frontend" && bun run build)
fi

# --- Generate Doxygen Code Documentation -----------------------------------
if command -v doxygen >/dev/null 2>&1 && [ -f "$PROJECT_ROOT/backend/doxygen/Doxyfile" ]; then
    log "Generating Doxygen documentation for C23 backend..."
    (cd "$PROJECT_ROOT/backend/doxygen" && doxygen Doxyfile >/dev/null 2>&1 || true)
fi

# --- Build Backend --------------------------------------------------------
CMAKE_DIR="$PROJECT_ROOT/backend/cmake"
BUILD_DIR="$CMAKE_DIR/build"

if [ ! -f "$CMAKE_DIR/CMakeLists.txt" ]; then
    err "Missing $CMAKE_DIR/CMakeLists.txt! Make sure the 'backend/' directory is present in $PROJECT_ROOT."
    exit 1
fi

# Clean stale CMakeCache if it references stale non-Arch paths
if [ -f "$BUILD_DIR/CMakeCache.txt" ] && grep -qE '/usr/include/(x86_64-linux-gnu|postgresql)' "$BUILD_DIR/CMakeCache.txt"; then
    log "Removing stale CMake build cache..."
    rm -rf "$BUILD_DIR"
fi

if command -v cmake >/dev/null 2>&1; then
    GENERATOR_ARGS=()
    if command -v ninja >/dev/null 2>&1; then
        GENERATOR_ARGS=(-G Ninja)
    fi

    log "Configuring C23 backend with CMake..."
    cmake -S "$CMAKE_DIR" -B "$BUILD_DIR" "${GENERATOR_ARGS[@]}" \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCMAKE_PREFIX_PATH="/usr;/usr/local"

    log "Compiling backend executable..."
    cmake --build "$BUILD_DIR" -j"$(nproc)"

    if command -v doxygen >/dev/null 2>&1 && [ -f "$PROJECT_ROOT/backend/doxygen/Doxyfile" ]; then
        log "Generating Doxygen documentation..."
        (cd "$PROJECT_ROOT/backend/doxygen" && doxygen Doxyfile >/dev/null 2>&1 || true)
    fi
elif command -v docker >/dev/null 2>&1 && docker images --format '{{.Repository}}' | grep -q '^schoolmoney-builder$'; then
    log "Building backend executable inside schoolmoney-builder container..."
    docker run --rm -v "$PROJECT_ROOT:/app" -w /app schoolmoney-builder bash -c "
        cmake -S backend/cmake -B backend/cmake/build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON &&
        cmake --build backend/cmake/build
    "
else
    err "Neither native CMake nor 'schoolmoney-builder' Docker image is available."
    exit 1
fi

echo "-----------------------------------------------------------------"
echo "=== SchoolMoney Bootstrap Completed Successfully! ==="
echo "  - Database: '$DB_NAME' on $DB_HOST:$DB_PORT (user: $DB_USER)"
echo "  - Frontend: built to frontend/build"
echo "  - Backend : compiled to schoolmoney_app"
echo "  - Run App : ./setup/run_local.bash or VS Code task 'Run Locally'"
echo "-----------------------------------------------------------------"