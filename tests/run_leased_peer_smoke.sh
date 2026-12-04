#!/usr/bin/env bash
set -euo pipefail
[[ $# -eq 1 ]] || { echo "Usage: $0 PATH_TO_TEST_BINARY" >&2; exit 2; }
umask 077
certs=$(mktemp -d)
trap 'rm -f -- "$certs"/*; rmdir -- "$certs"' EXIT

openssl req -x509 -newkey rsa:2048 -nodes -sha256 -days 1 -subj /CN=rc-api-test-ca \
  -keyout "$certs/ca.key" -out "$certs/ca.pem" 2>"$certs/openssl.log"
for peer in operator robot; do
  if [[ "$peer" == operator ]]; then name=localhost; use=serverAuth
  else name=robot-001; use=clientAuth; fi
  printf 'subjectAltName=DNS:%s\nextendedKeyUsage=%s\n' "$name" "$use" > "$certs/$peer.ext"
  openssl req -new -newkey rsa:2048 -nodes -subj "/CN=$name" \
    -keyout "$certs/$peer.key" -out "$certs/$peer.csr" 2>>"$certs/openssl.log"
  openssl x509 -req -in "$certs/$peer.csr" -CA "$certs/ca.pem" -CAkey "$certs/ca.key" \
    -CAcreateserial -days 1 -sha256 -extfile "$certs/$peer.ext" -out "$certs/$peer.pem" 2>>"$certs/openssl.log"
done
timeout 20 "$1" "$certs"
