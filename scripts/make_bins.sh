#!/bin/bash
# Rebuilds both firmware variants. Embeds the client certs for the DTLS one.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
D=$ROOT/stretch/dtls
python3 $D/firmware/gen_mldsa_header.py $D/certs/ca-cert.pem $D/certs/client-cert.pem \
        $D/certs/client-key.pem $D/firmware/mldsa_certs.h
$ROOT/scripts/build_variant.sh pqc
$ROOT/scripts/build_variant.sh dtls
ls -la $ROOT/bin/pqc $ROOT/bin/dtls
