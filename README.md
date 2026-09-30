# Post-Quantum Secure IoT Communication (ML-KEM-768 + AES-256-GCM)

A bare-metal RISC-V IoT client (LiteX + VexRiscv, simulated with Verilator) performs an
**ML-KEM-768 (FIPS 203)** key exchange with a host server over UDP, using
**wolfSSL / wolfCrypt**. The resulting 32-byte shared secret is used as an
**AES-256-GCM** key to encrypt a sensor message, which the server decrypts and
authenticates. A packet capture proves the exchange used ML-KEM.

 Demo video: `<link or demo_video.mp4>`

## Architecture

```
  Simulated RISC-V SoC (litex_sim)                      Host PC
  IoT client (firmware, pqc_client.c)                   Server (pqc_server.c)
  192.168.1.50 : 6000                                   192.168.1.100 : 5000
          |                                                     |
          |---- 1. HELLO: ML-KEM-768 public key (1184 B) ------>|
          |                                   server encapsulates -> shared secret
          |<--- 2. CT: ML-KEM ciphertext (1088 B) --------------|
   client decapsulates -> same shared secret                    |
          |---- 3. DATA: IV | tag | AES-256-GCM ciphertext ---->|
          |                                   server decrypts + verifies tag
          |<--- 4. ACK: "DECRYPT_OK" ---------------------------|
          `------------------ virtual cable: tap0 -------------'
```

## Packet format

Every UDP payload is `"PQC1"` (4 bytes) + type (1 byte) + payload.

| # | Direction        | Type | Payload                                   | UDP payload size |
|---|------------------|------|-------------------------------------------|------------------|
| 1 | client -> server | 0x01 HELLO | ML-KEM-768 public key               | 1189 B |
| 2 | server -> client | 0x02 CT    | ML-KEM-768 ciphertext               | 1093 B |
| 3 | client -> server | 0x03 DATA  | IV (12) + GCM tag (16) + ciphertext | 72 B   |
| 4 | server -> client | 0x04 ACK   | `DECRYPT_OK`                        | 15 B   |

The `PQC1` marker makes the handshake easy to spot in a capture. The AES key is the
32-byte ML-KEM shared secret; the associated data is the string `iot-node-7`.

## Repository layout

```
.
├── README.md
├── pqc_server.c              host server (ML-KEM encapsulate, AES-GCM decrypt)
├── csr.json                  SoC register map used by litex_sim
├── firmware/                 copy into litex/litex/soc/software/demo/
│   ├── pqc_client.c          IoT client: ML-KEM keygen/decapsulate, AES-GCM, UDP
│   ├── helloc.c              on-device KEM + AES-GCM self-test (no network)
│   ├── main.c                LiteX demo console with the pqcnet / helloc commands
│   ├── wolf_stubs.c          minimal memcmp/malloc/free for bare metal
│   ├── user_settings.h       wolfSSL bare-metal configuration (ML-KEM, AES-GCM)
│   └── Makefile              builds wolfCrypt sources directly into the firmware
└── logs/
    ├── client.log            console output of the RISC-V client
    ├── server.log            console output of the host server
    ├── pqc_handshake.pcap    packet capture of the exchange (open in Wireshark)
    ├── pcap_summary.txt      text dump of the capture
    └── wireshark.png         screenshot of the capture
```

## Prerequisites

1. Follow https://github.com/QTrino-Labs-Pvt-Ltd/Constraint_Env_Sim to install LiteX,
   Verilator and the RISC-V toolchain, and activate the `litex-env` virtualenv
   (`source litex-env/bin/activate`) in the terminal you use for `litex_sim` and builds.
2. Clone wolfSSL next to your LiteX checkout (this project used `<wolfSSL version / commit>`).
3. `tcpdump` (and optionally Wireshark), and `sudo` rights for the tap interface.

The paths below assume a workspace `~/pqc_workspace` containing `litex/`, `wolfssl/` and
`csr.json`. Adjust them if yours differs.

## Build and run

### 1. Host server (wolfSSL with ML-KEM)

ML-KEM is enabled by default in wolfSSL. Install a host build to a separate prefix:

```bash
cd ~/pqc_workspace/wolfssl
./configure --enable-cryptonly --prefix=$HOME/wolf-host
make -j$(nproc) && make install

cd ~/pqc_workspace
gcc -Wall -o pqc_server pqc_server.c -I$HOME/wolf-host/include \
    -L$HOME/wolf-host/lib -lwolfssl -Wl,-rpath,$HOME/wolf-host/lib
```

### 2. Firmware (RISC-V client)

Copy everything in `firmware/` into `litex/litex/soc/software/demo/`, then edit the
`WOLF_DIR` line in its `Makefile` to point at your wolfSSL checkout. wolfCrypt is compiled
into the firmware with the same `user_settings.h`, so no prebuilt library is linked.

```bash
cd ~/pqc_workspace
litex_bare_metal_demo --build-path=build/sim
```

This produces `demo/demo.bin`. (Do not delete `crt0.o` from the build folder when cleaning.)

### 3. Virtual network (once per boot)

```bash
sudo ip tuntap add dev tap0 mode tap user $USER
sudo ip addr add 192.168.1.100/24 dev tap0
sudo ip link set tap0 up
```

`tap0` shows `NO-CARRIER` until the simulator starts; that is normal.

### 4. Run the demo (three terminals)

```bash
# Terminal 1: packet capture
sudo tcpdump -i tap0 -w pqc_handshake.pcap "udp port 5000 or arp"

# Terminal 2: server
./pqc_server 2>&1 | tee server.log

# Terminal 3: simulated RISC-V SoC with Ethernet
litex_sim --csr-json csr.json --cpu-type=vexriscv --cpu-variant=full \
  --integrated-main-ram-size=0x06400000 --integrated-sram-size=0x80000 \
  --with-ethernet --local-ip 192.168.1.50 --remote-ip 192.168.1.100 \
  --ram-init=demo/demo.bin 2>&1 | tee client.log
```

At the `litex-demo-app>` prompt in Terminal 3, type:

- `pqcnet`  runs the full network client (key exchange + encrypted message)
- `helloc`  runs the on-device self-test (KEM + AES-GCM, no network)

ML-KEM is slow on a 1 MHz simulated CPU; the exchange takes a few seconds of real time.
Stop `tcpdump` with Ctrl+C afterwards. Keep `--integrated-sram-size=0x80000`: the firmware
needs the larger SRAM.

## Expected output

Client (Terminal 3):

```
[net] server MAC resolved
[1/4] Generating ML-KEM-768 key pair...
[net] -> HELLO sent (algorithm: ML-KEM-768, FIPS 203)
[net] <- CT received
[3/4] Decapsulating shared secret...
[4/4] Encrypting message with AES-256-GCM...
[net] -> DATA sent
[net] <- ACK: server decrypted and authenticated the message
SUCCESS: PQC key exchange + encrypted message complete
```

Server (Terminal 2):

```
[server] <- HELLO ...   algorithm: ML-KEM-768 (FIPS 203)
[server] -> CT sent
[server] <- DATA (39 bytes encrypted)
    decrypted + authenticated: "Temp=27.5C,Humidity=61% (IoT sensor #7)"
[server] -> ACK sent
```

## Evidence that the exchange used ML-KEM

`logs/pqc_handshake.pcap` (view with `wireshark` or `tcpdump -nn -r`) contains, in order:
ARP, HELLO (1189 B), CT (1093 B), DATA (72 B), ACK (15 B). The two large packets are the
ML-KEM-768 public key (1184 B) and ciphertext (1088 B) plus the 5-byte header. These sizes
are specific to ML-KEM-768. `client.log` and `server.log` show the same 32-byte shared
secret on both sides, and the server successfully authenticates the AES-GCM tag, which is
only possible with the same key.

## Design notes

- **KEM:** ML-KEM-768 via wolfCrypt (`wc_MlKemKey_*`), the NIST-standardized Kyber variant.
  The client generates the key pair and the server encapsulates, as in a TLS 1.3 key share.
- **Symmetric layer:** AES-256-GCM (`wc_AesGcm*`) with a fresh random 96-bit IV per message
  and the node id as associated data.
- **Bare-metal integration:** wolfCrypt sources are compiled straight into the LiteX demo
  with a trimmed `user_settings.h`. Keys and buffers are `static` to keep them off the small
  stack, and `wolf_stubs.c` provides `memcmp`/`malloc`/`free` because the LiteX libc lacks them.
- **Transport:** LiteX `libliteeth` UDP over the simulator's Ethernet PHY, bridged to the
  host through a Linux `tap0` interface. Every message fits in one UDP datagram.

## Limitations

- The RNG is a timer-seeded xorshift generator for simulation only. It is **not**
  cryptographically secure. A real device must use a hardware TRNG.
- Transport is plain UDP with a custom message format. There is no retransmission, and the
  peers do not authenticate each other.
- The stretch goals (DTLS/TLS 1.3 integration and ML-DSA mutual authentication) are not
  implemented. A natural next step is to run the same ML-KEM exchange inside a wolfSSL
  DTLS 1.3 handshake and sign it with ML-DSA.

## Troubleshooting

| Symptom | Fix |
|---|---|
| `litex_sim: command not found` | Activate `litex-env` in that terminal. With sudo use `sudo env "PATH=$PATH" litex_sim ...`. |
| `ARP resolve failed` | Check `ip addr show tap0` (UP, 192.168.1.100) and that the simulator uses the `--with-ethernet` flags. |
| `Timeout waiting for CT` | Start `./pqc_server` first; allow UDP 5000 (`sudo ufw allow 5000/udp`). |
| `.bss will not fit in region sram` | Start the simulator with `--integrated-sram-size=0x80000` and rebuild. |
| `No rule to make target 'crt0.o'` | Keep the `crt0.o` rule in the Makefile; don't `rm` all `.o` files. |
