#!/bin/bash
# Builds wolfSSL's example DTLS 1.3 server (ML-KEM + ML-DSA) from ~/pqc_workspace/wolfssl-dtls
# and copies it to bin/dtls/wolf_dtls_server.
set -e
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
cd ~/pqc_workspace/wolfssl-dtls
make distclean 2>/dev/null || true
./configure --disable-shared --enable-static --enable-dtls --enable-dtls13 \
  --enable-mlkem --enable-dilithium --enable-experimental
make -j4
file examples/server/server
cp examples/server/server $ROOT/bin/dtls/wolf_dtls_server
