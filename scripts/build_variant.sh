#!/bin/bash
# usage: build_variant.sh pqc|dtls   -> bin/<variant>/demo.bin
set -e
V=$1
[ "$V" = pqc ] || [ "$V" = dtls ] || { echo "usage: $0 pqc|dtls"; exit 1; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WS=${WS:-$HOME/pqc_workspace}
DEMO=$WS/litex/litex/soc/software/demo
export WOLF_DIR=${WOLF_DIR:-$WS/wolfssl}

# start from a clean source copy so the variants cannot leak into each other
rm -f $DEMO/dtls_client.c $DEMO/dtls_stubs.c $DEMO/user_settings_dtls.h $DEMO/mldsa_certs.h
cp $ROOT/firmware/Makefile $ROOT/firmware/*.mk $ROOT/firmware/*.c $ROOT/firmware/*.h $DEMO/ 2>/dev/null || \
cp $ROOT/firmware/Makefile $ROOT/firmware/*.mk $ROOT/firmware/*.c $DEMO/
if [ "$V" = dtls ]; then
    cp $ROOT/stretch/dtls/firmware/*.c $ROOT/stretch/dtls/firmware/*.h $DEMO/
    # wolfSSL's user_settings.h must pull in the DTLS options when PQC_DTLS is set (one time)
    US=$WOLF_DIR/user_settings.h
    grep -q PQC_DTLS $US || printf '\n#ifdef PQC_DTLS\n#include "user_settings_dtls.h"\n#endif\n' >> $US
fi

# a stale image must never be mistaken for a fresh build
mkdir -p $ROOT/bin/$V
rm -f $ROOT/bin/$V/demo.bin $ROOT/bin/$V/demo.elf
cd $WS
source litex-env/bin/activate
rm -f demo/*.o demo/*.d demo/demo.elf demo/demo.bin

LOG=$ROOT/bin/$V/build.log
echo "[build] $V ..."
if [ "$V" = dtls ]; then DTLS=1 litex_bare_metal_demo --build-path=build/sim > $LOG 2>&1 || true
else litex_bare_metal_demo --build-path=build/sim > $LOG 2>&1 || true; fi

ERR="undefined reference|multiple definition|error:|fatal error|overflowed|No rule to make target"
if [ ! -f demo/demo.bin ] || grep -Eq "$ERR" $LOG; then
    echo "[build] $V FAILED:"; grep -En "$ERR" $LOG | head -20; echo "(full log: $LOG)"; exit 1
fi
# make sure the image really is the requested variant
if [ "$V" = dtls ]; then
    grep -aq dtlsnet demo/demo.bin || { echo "[build] dtls FAILED: 'dtlsnet' is not in demo.bin (DTLS=1 was not applied)"; exit 1; }
    [ $(stat -c %s demo/demo.bin) -gt 300000 ] || { echo "[build] dtls FAILED: demo.bin is too small, wolfSSL protocol layer missing"; exit 1; }
fi
cp demo/demo.bin $ROOT/bin/$V/demo.bin
cp demo/demo.elf $ROOT/bin/$V/demo.elf
echo "[build] $V OK -> bin/$V/demo.bin ($(stat -c %s demo/demo.bin) bytes)"
