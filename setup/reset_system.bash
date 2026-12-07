#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# SchoolMoney - System Reset (undo bootstrap.bash on Arch Linux / pacman)
#
# Brings the machine back to the state from before ./bootstrap.bash:
#   1. stops the running server, drops the SchoolMoney database and role
#   2. stops/disables PostgreSQL and removes its data directory if it holds
#      nothing but SchoolMoney (other databases => data directory is kept)
#   3. removes libjwt (AUR package, or the /usr/local source build)
#   4. removes the pacman packages listed in bootstrap.bash (read from that
#      file, so both stay in sync) with `pacman -Rns`, skipping packages that
#      something else on the system still depends on and core system packages
#   5. removes Bun installed by the bootstrap (~/.bun + its PATH lines)
#   6. removes project build artifacts (backend build, binary, node_modules,
#      frontend build, TLS certificate, generated docs/spec, logs)
#
# Usage: ./setup/reset_system.bash [--dry-run] [--yes] [--keep-project-files]
#   --dry-run              print what would be done, change nothing
#   --yes                  do not ask for confirmation
#   --keep-project-files   skip step 6
# ---------------------------------------------------------------------------

set -euo pipefail

log()  { printf '[schoolmoney][reset-system] %s\n' "$*"; }
warn() { printf '[schoolmoney][reset-system][WARN] %s\n' "$*" >&2; }
err()  { printf '[schoolmoney][reset-system][ERROR] %s\n' "$*" >&2; }

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DB_NAME="${DB_NAME:-schoolmoney}"
DB_USER="${DB_USER:-schoolmoney_user}"
PG_DATA="/var/lib/postgres/data"

DRY_RUN=0
ASSUME_YES=0
KEEP_PROJECT=0
for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY_RUN=1 ;;
        --yes|-y) ASSUME_YES=1 ;;
        --keep-project-files) KEEP_PROJECT=1 ;;
        -h|--help) sed -n '2,24p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) err "Unknown option: $arg"; exit 2 ;;
    esac
done

# Packages that bootstrap.bash lists but which belong to a normal Arch installation:
# removing them could break the system (or other software), so they are never removed.
PROTECTED_PACKAGES=(base-devel openssl curl git tar gzip ca-certificates)

SUDO_CMD=""
if [ "$(id -u)" -ne 0 ]; then
    if command -v sudo >/dev/null 2>&1; then SUDO_CMD="sudo"; else err "Run as root or install sudo."; exit 1; fi
fi

# run <command...> : executes, or only prints in --dry-run mode
run() {
    if [ "$DRY_RUN" -eq 1 ]; then printf '  [dry-run] %s\n' "$*"; else "$@"; fi
}

if ! command -v pacman >/dev/null 2>&1; then
    err "pacman not found - this script resets an Arch Linux installation prepared by bootstrap.bash."
    exit 1
fi

# --- Package list taken from bootstrap.bash ---------------------------------
mapfile -t BOOTSTRAP_PACKAGES < <(
    sed -n '/ARCH_PACKAGES=(/,/)/p' "$PROJECT_ROOT/bootstrap.bash" | sed '1d;$d' | tr -d ' \t\r' | grep -v '^$'
)
if [ "${#BOOTSTRAP_PACKAGES[@]}" -eq 0 ]; then
    err "Could not read ARCH_PACKAGES from bootstrap.bash"
    exit 1
fi

is_protected() { local p; for p in "${PROTECTED_PACKAGES[@]}"; do [ "$p" = "$1" ] && return 0; done; return 1; }
is_installed() { pacman -Qq "$1" >/dev/null 2>&1; }

CANDIDATES=()
for pkg in "${BOOTSTRAP_PACKAGES[@]}"; do
    is_protected "$pkg" && continue
    is_installed "$pkg" && CANDIDATES+=("$pkg")
done
# libjwt installed from the AUR (paru/yay) is a regular pacman package
is_installed libjwt && CANDIDATES+=(libjwt)

# Keep only packages whose reverse dependencies are all being removed as well,
# otherwise `pacman -Rns` would abort the whole transaction.
required_by() { pacman -Qi "$1" 2>/dev/null | sed -n 's/^Required By *: //p' | tr -s ' ' '\n' | grep -v '^None$' | grep -v '^$' || true; }
in_list() { local x="$1"; shift; local p; for p in "$@"; do [ "$p" = "$x" ] && return 0; done; return 1; }

REMOVE=("${CANDIDATES[@]}")
KEPT=()
changed=1
while [ "$changed" -eq 1 ]; do
    changed=0
    next=()
    for pkg in "${REMOVE[@]}"; do
        blocker=""
        while read -r dep; do
            [ -z "$dep" ] && continue
            if ! in_list "$dep" "${REMOVE[@]}"; then blocker="$dep"; break; fi
        done < <(required_by "$pkg")
        if [ -n "$blocker" ]; then
            KEPT+=("$pkg (wymagany przez: $blocker)")
            changed=1
        else
            next+=("$pkg")
        fi
    done
    REMOVE=("${next[@]+"${next[@]}"}")
done

# --- PostgreSQL state -----------------------------------------------------
PG_ACTIVE=0
if command -v systemctl >/dev/null 2>&1 && systemctl is-active --quiet postgresql 2>/dev/null; then PG_ACTIVE=1; fi
OTHER_DBS=""
if [ "$PG_ACTIVE" -eq 1 ] && command -v psql >/dev/null 2>&1; then
    OTHER_DBS="$($SUDO_CMD -u postgres psql -qtAc \
        "SELECT string_agg(datname, ', ') FROM pg_database WHERE NOT datistemplate AND datname NOT IN ('postgres', '$DB_NAME')" 2>/dev/null || true)"
fi
PURGE_PG_DATA=0
if in_list postgresql "${REMOVE[@]+"${REMOVE[@]}"}" && [ -z "$OTHER_DBS" ]; then PURGE_PG_DATA=1; fi

LIBJWT_SOURCE_BUILD=0
if ! is_installed libjwt && compgen -G "/usr/local/lib/libjwt*" >/dev/null; then LIBJWT_SOURCE_BUILD=1; fi

BUN_DIR="$HOME/.bun"

# --- Plan -----------------------------------------------------------------
echo "================================================================="
echo "=== SchoolMoney - reset systemu do stanu sprzed bootstrap.bash ==="
echo "================================================================="
echo " Baza danych      : DROP DATABASE $DB_NAME, DROP ROLE $DB_USER"
if [ "$PURGE_PG_DATA" -eq 1 ]; then
    echo " PostgreSQL       : stop + disable, usunięcie $PG_DATA"
elif [ -n "$OTHER_DBS" ]; then
    echo " PostgreSQL       : katalog danych ZACHOWANY (inne bazy: $OTHER_DBS)"
else
    echo " PostgreSQL       : katalog danych zachowany (pakiet postgresql nie jest usuwany)"
fi
[ "$LIBJWT_SOURCE_BUILD" -eq 1 ] && echo " libjwt           : usunięcie buildu ze źródeł z /usr/local"
echo " pacman -Rns      : ${REMOVE[*]:-(brak pakietów do usunięcia)}"
for k in "${KEPT[@]+"${KEPT[@]}"}"; do echo " pozostawiony     : $k"; done
echo " chronione        : ${PROTECTED_PACKAGES[*]} (część zwykłej instalacji Arch)"
[ -d "$BUN_DIR" ] && echo " Bun              : usunięcie $BUN_DIR i wpisów PATH z ~/.bashrc, ~/.zshrc, ~/.profile"
[ "$KEEP_PROJECT" -eq 0 ] && echo " Projekt          : build backendu, binarka, node_modules, frontend/build, certyfikat TLS, logi"
echo " Uwaga            : aktualizacji systemu wykonanej przez 'pacman -Syu' nie da się cofnąć."
echo "-----------------------------------------------------------------"

if [ "$DRY_RUN" -eq 0 ] && [ "$ASSUME_YES" -eq 0 ]; then
    read -r -p "Kontynuować? Operacji nie można cofnąć. [t/N] " answer
    case "$answer" in t|T|tak|TAK|y|Y|yes) ;; *) log "Przerwano."; exit 0 ;; esac
fi

# --- 1. server + database --------------------------------------------------
log "Zatrzymywanie serwera SchoolMoney (jeśli działa)..."
if pgrep -x schoolmoney_app >/dev/null 2>&1; then run pkill -x schoolmoney_app || true; fi

if [ "$PG_ACTIVE" -eq 1 ] && command -v psql >/dev/null 2>&1; then
    log "Usuwanie bazy '$DB_NAME' i roli '$DB_USER'..."
    run $SUDO_CMD -u postgres psql -v ON_ERROR_STOP=0 -qc "DROP DATABASE IF EXISTS \"$DB_NAME\" WITH (FORCE)"
    run $SUDO_CMD -u postgres psql -v ON_ERROR_STOP=0 -qc "DROP ROLE IF EXISTS \"$DB_USER\""
else
    warn "PostgreSQL nie działa - pomijam usuwanie bazy i roli."
fi

# --- 2. PostgreSQL service + data -------------------------------------------
if in_list postgresql "${REMOVE[@]+"${REMOVE[@]}"}"; then
    log "Zatrzymywanie i wyłączanie usługi postgresql..."
    run $SUDO_CMD systemctl disable --now postgresql || true
    if [ "$PURGE_PG_DATA" -eq 1 ] && [ -d "$PG_DATA" ]; then
        log "Usuwanie katalogu danych $PG_DATA..."
        run $SUDO_CMD rm -rf "$PG_DATA"
    fi
fi

# --- 3. libjwt built from source ---------------------------------------------
if [ "$LIBJWT_SOURCE_BUILD" -eq 1 ]; then
    log "Usuwanie libjwt zbudowanego ze źródeł..."
    run $SUDO_CMD rm -rf /usr/local/lib/libjwt* /usr/local/include/jwt.h /usr/local/lib/pkgconfig/libjwt.pc \
        /usr/local/lib/cmake/LibJWT /etc/ld.so.conf.d/schoolmoney-usr-local.conf
    run $SUDO_CMD ldconfig
fi

# --- 4. pacman packages ------------------------------------------------------
if [ "${#REMOVE[@]}" -gt 0 ]; then
    log "Usuwanie pakietów: ${REMOVE[*]}"
    run $SUDO_CMD pacman -Rns --noconfirm "${REMOVE[@]}"
else
    log "Brak pakietów do usunięcia przez pacman."
fi

# --- 5. Bun -----------------------------------------------------------------
if [ -d "$BUN_DIR" ]; then
    log "Usuwanie Bun ($BUN_DIR)..."
    run rm -rf "$BUN_DIR"
    for rc in "$HOME/.bashrc" "$HOME/.zshrc" "$HOME/.profile"; do
        [ -f "$rc" ] || continue
        if grep -q 'BUN_INSTALL\|\.bun/bin' "$rc"; then
            log "  usuwanie wpisów Bun z $rc"
            run sed -i '/^# bun$/d;/BUN_INSTALL/d;/\.bun\/bin/d' "$rc"
        fi
    done
fi

# --- 6. project artifacts ------------------------------------------------------
if [ "$KEEP_PROJECT" -eq 0 ]; then
    log "Usuwanie artefaktów projektu..."
    run rm -rf \
        "$PROJECT_ROOT/backend/cmake/build" \
        "$PROJECT_ROOT/schoolmoney_app" \
        "$PROJECT_ROOT/server.log" \
        "$PROJECT_ROOT/backend/.certificates" \
        "$PROJECT_ROOT/backend/doxygen/generated_docs" \
        "$PROJECT_ROOT/frontend/node_modules" \
        "$PROJECT_ROOT/frontend/build"
fi

echo "-----------------------------------------------------------------"
log "Gotowe. System przywrócony do stanu sprzed bootstrap.bash."
log "Ponowna instalacja: ./bootstrap.bash"
