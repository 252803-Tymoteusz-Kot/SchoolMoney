#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# SchoolMoney - Local TLS certificate generator
#
# Creates a self-signed development certificate for https://localhost in
# backend/.certificates/ (cert.pem + key.pem) when it does not exist yet.
# The directory is git-ignored: private keys are never committed.
# ---------------------------------------------------------------------------

set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CERT_DIR="$PROJECT_ROOT/backend/.certificates"

if [ -f "$CERT_DIR/cert.pem" ] && [ -f "$CERT_DIR/key.pem" ]; then
    exit 0
fi

if ! command -v openssl >/dev/null 2>&1; then
    printf '[schoolmoney][ERROR] openssl not found - cannot generate TLS certificate.\n' >&2
    exit 1
fi

mkdir -p "$CERT_DIR"
printf '[schoolmoney] Generating self-signed TLS certificate in %s...\n' "$CERT_DIR"
openssl req -x509 -newkey rsa:2048 -nodes -sha256 -days 825 \
    -keyout "$CERT_DIR/key.pem" -out "$CERT_DIR/cert.pem" \
    -subj "/CN=localhost" \
    -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" >/dev/null 2>&1
chmod 600 "$CERT_DIR/key.pem"
