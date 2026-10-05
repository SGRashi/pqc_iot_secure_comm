#!/bin/bash
# usage: demo.sh pqc|dtls 1|2|3     1 = capture   2 = server   3 = RISC-V simulator
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WS=~/pqc_workspace
MODE=$1; T=$2
[ "$MODE" = pqc ] || [ "$MODE" = dtls ] || { echo "usage: $0 pqc|dtls 1|2|3"; exit 1; }
if [ "$MODE" = pqc ]; then LOGS=$ROOT/logs/pqc; else LOGS=$ROOT/stretch/dtls/logs; fi
CERTS=$ROOT/stretch/dtls/certs
mkdir -p "$LOGS"

case $T in
1) ip link show tap0 >/dev/null 2>&1 || echo "WARNING: tap0 not found"
   sudo tcpdump -i tap0 -w "$LOGS/$MODE.pcap" "udp port 5000 or arp or icmp" ;;
2) if [ "$MODE" = pqc ]; then
       "$ROOT/bin/pqc/pqc_server" 2>&1 | tee "$LOGS/server.log"
   else
       cd $WS/wolfssl-dtls
       "$ROOT/bin/dtls/wolf_dtls_server" -b -u -v 4 -p 5000 --pqc ML_KEM_768 \
           -A "$CERTS/ca-cert.pem" -c "$CERTS/server-cert.pem" -k "$CERTS/server-key.pem" \
           2>&1 | tee "$LOGS/server.log"
   fi ;;
3) cd $WS && source litex-env/bin/activate
   echo "[sim] type at the prompt: $([ $MODE = pqc ] && echo pqcnet || echo dtlsnet)"
   litex_sim --csr-json csr.json --cpu-type=vexriscv --cpu-variant=full \
     --integrated-main-ram-size=0x06400000 --integrated-sram-size=0x80000 \
     --with-ethernet --local-ip 192.168.1.50 --remote-ip 192.168.1.100 \
     --ram-init="$ROOT/bin/$MODE/demo.bin" 2>&1 | tee "$LOGS/client.log" ;;
*) echo "usage: $0 pqc|dtls 1|2|3"; exit 1 ;;
esac
