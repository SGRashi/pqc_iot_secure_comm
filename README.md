# Post-Quantum Secure IoT Communication

A bare-metal RISC-V IoT client (LiteX + Verilator simulator) talks to a host server over a virtual
Ethernet cable, using post-quantum cryptography from wolfSSL. Two demos are included:

| Demo | Firmware command | Server | What it shows |
|---|---|---|---|
| **pqc** (MVP) | `pqcnet` | `pqc_server` (this repo) | ML-KEM-768 key exchange over a small custom UDP protocol, then an AES-256-GCM encrypted message |
| **dtls** (stretch) | `dtlsnet` | wolfSSL example server | Standard **DTLS 1.3** handshake with ML-KEM-768 key exchange and **ML-DSA** mutual authentication, then one encrypted message |

**To understand the project, its results and the packet analysis, read
[`work_explanation/REPORT.md`](work_explanation/REPORT.md).** This file only covers how to set up,
build and run it, using the helper scripts in `scripts/`.

---

## 0. How the folders are organised

You work with **two** folders. Keep them separate:

| Folder | Variable | What it holds |
|---|---|---|
| `~/pqc_iot_secure_comm` | `REPO` | **This repository**: source code, certificates, scripts, finished binaries (`bin/`), logs. It is small and is what you commit. |
| `~/pqc_workspace` | `WS` | **Build material**: the LiteX simulator, the RISC-V toolchain, the Python virtual environment, wolfSSL sources, and the simulator build output. It is large and is never committed. |

You never edit files inside `WS` by hand. The build script copies the firmware from the repo into
`WS`, compiles it there, and copies the finished `demo.bin` back into `REPO/bin/`.

Main parts of the repo:

```
pqc_iot_secure_comm/
├── README.md
├── pqc_server.c            host server for the pqc demo (built with `make`)
├── firmware/               firmware shared by both demos (main.c, pqc_client.c, user_settings.h, Makefile, ...)
├── stretch/dtls/
│   ├── firmware/           DTLS-only firmware (dtls_client.c, user_settings_dtls.h, mldsa_certs.h, ...)
│   ├── certs/              ML-DSA CA, server and client certificates and keys
│   └── logs/               results of the dtls run
├── scripts/                build_variant.sh, make_bins.sh, demo.sh  (explained in section 7)
├── bin/
│   ├── pqc/                demo.bin, demo.elf, build.log, pqc_server
│   └── dtls/               demo.bin, demo.elf, build.log, wolf_dtls_server
├── logs/pqc/               results of the pqc run
└── work_explanation/       REPORT.md
```

---

## 1. Copy the repository

```bash
cd ~
git clone <this-repo-url> pqc_iot_secure_comm
chmod +x ~/pqc_iot_secure_comm/scripts/*.sh
```

In **every new terminal** set these two shortcuts (the scripts use them):

```bash
export WS=~/pqc_workspace
export REPO=~/pqc_iot_secure_comm
```

## 2. Install system packages

```bash
sudo apt update
sudo apt install -y build-essential autoconf automake libtool git python3-venv \
                    tcpdump libevent-dev libjson-c-dev verilator
```

## 3. Create the workspace (LiteX, toolchain, wolfSSL)

Everything in this step happens in **`~/pqc_workspace`**, not in the repo.

The simulator and the RISC-V toolchain come from
https://github.com/QTrino-Labs-Pvt-Ltd/Constraint_Env_Sim (read its README for details).

```bash
mkdir -p $WS && cd $WS

# LiteX + toolchain. The virtual environment keeps LiteX away from your system Python.
git clone https://github.com/QTrino-Labs-Pvt-Ltd/Constraint_Env_Sim.git
cp Constraint_Env_Sim/litex_setup.py .
python3 -m venv litex-env
source litex-env/bin/activate
chmod +x litex_setup.py
./litex_setup.py --init --install
pip3 install meson ninja
sudo ./litex_setup.py --gcc=riscv
```

The scripts expect `litex/` and `litex-env/` **directly inside the workspace**. Check:

```bash
ls $WS            # must list: litex  litex-env  (plus the pythondata-* and lite* folders)
```

If you put them somewhere else, set `export WS=<that folder>` and also edit the `WS=` line at
the top of `scripts/demo.sh` (it is fixed to `~/pqc_workspace`).

The commands `litex_sim` and `litex_bare_metal_demo` exist only inside the virtual environment.
**Activate it in every terminal that runs them:** `source $WS/litex-env/bin/activate` (the prompt
then starts with `(litex-env)`). The scripts do this for you.

### wolfSSL (two copies)

wolfSSL is used three ways, so there are two source folders in the workspace:

```bash
cd $WS
git clone https://github.com/wolfSSL/wolfssl.git
cd wolfssl
git checkout <wolfSSL commit hash>

# (a) host build for pqc_server: crypto only, installed to ~/wolf-host
./autogen.sh
./configure --enable-cryptonly --prefix=$HOME/wolf-host
make -j$(nproc) && make install

# (b) a second copy for the DTLS server, built with DTLS 1.3 + ML-KEM + ML-DSA
cd $WS
git clone $WS/wolfssl wolfssl-dtls          # same commit as above
cd wolfssl-dtls
./autogen.sh
./configure --enable-dtls --enable-dtls13 --enable-mlkem --enable-tls-mlkem-standalone \
            --enable-mldsa --enable-examples
make -j$(nproc)
```

The firmware does not use these builds: it compiles wolfSSL's source files for RISC-V from
`$WS/wolfssl` (see `WOLF_DIR` in `scripts/build_variant.sh`).

## 4. Build the two host servers

```bash
# pqc demo server
cd $REPO
make                                           # builds ./pqc_server
mkdir -p bin/pqc bin/dtls
ls bin/pqc/pqc_server || cp pqc_server bin/pqc/    # demo.sh expects it in bin/pqc/

# dtls demo server = wolfSSL's example server, copied under the name demo.sh expects
cp $WS/wolfssl-dtls/examples/server/server $REPO/bin/dtls/wolf_dtls_server
```

Check the DTLS server supports what we need (you should see `--pqc` and `-u` in the output):

```bash
$REPO/bin/dtls/wolf_dtls_server -? 2>&1 | grep -i -e "--pqc" -e " -u "
```

## 5. Generate the simulated chip once

`build_variant.sh` compiles the firmware against files that LiteX generates for the simulated
SoC (`build/sim/software/...`). Create them once, from the workspace:

```bash
cd $WS && source litex-env/bin/activate
litex_sim --soc-json csr.json --cpu-type=vexriscv --cpu-variant=full \
  --integrated-main-ram-size=0x06400000 --integrated-sram-size=0x80000 \
  --with-ethernet --local-ip 192.168.1.50 --remote-ip 192.168.1.100
```

The first run takes several minutes. When the simulator starts and the BIOS boot messages appear,
press **Ctrl+C**. Then check:

```bash
ls $WS/build/sim/software/include/generated/variables.mak
```

Do not delete `$WS/build/sim/software` afterwards: the build needs it.

> Some LiteX versions call the option `--csr-json` and newer ones `--soc-json`. Check yours with
> `litex_sim --help | grep -o -e "--soc-json" -e "--csr-json"` and use the one it prints.
> `scripts/demo.sh` passes this option too, so change it there if needed.

## 6. Create the virtual network cable (once per boot)

The simulated chip (192.168.1.50) and the host server (192.168.1.100) are connected through a
virtual network interface called `tap0`, so `tcpdump` can record the packets like real traffic.

```bash
sudo ip tuntap add dev tap0 mode tap user $USER
sudo ip addr add 192.168.1.100/24 dev tap0
sudo ip link set tap0 up
ip addr show tap0                     # should show 192.168.1.100/24 and state UP
```

`tap0` disappears when you reboot, so repeat this after every restart.

---

## 7. What each script does

All scripts live in `scripts/` and can be run from any directory.

### `scripts/build_variant.sh pqc|dtls`

Builds **one** firmware image and saves it as `bin/<variant>/demo.bin`.

1. Copies the shared firmware (`firmware/`) into LiteX's demo folder (`$WS/litex/litex/soc/software/demo`). For `dtls` it also copies `stretch/dtls/firmware/` (the DTLS client, DTLS settings, embedded certificates). Before copying it removes the DTLS files left from earlier runs, so the two variants cannot leak into each other.
2. For `dtls` it makes sure wolfSSL's `user_settings.h` includes the DTLS options (a one-time edit).
3. Deletes old object files and any old image, so a **stale `demo.bin` can never pass as a fresh build**.
4. Runs `litex_bare_metal_demo` (with `DTLS=1` for the dtls variant). This compiles the firmware and wolfSSL for RISC-V.
5. Checks the result. It fails with the error lines if the log has errors (undefined reference, memory overflow, ...), if no `demo.bin` appeared, or, for `dtls`, if `dtlsnet` is missing from the image or the image is too small (meaning the DTLS layer was not built).
6. Copies `demo.bin`, `demo.elf` and `build.log` into `bin/<variant>/`.

Optional: `WS=<folder>` and `WOLF_DIR=<folder>` can be set to override the workspace and wolfSSL locations.

### `scripts/make_bins.sh`

Rebuilds **both** firmware images in one go. It first turns the certificates in
`stretch/dtls/certs/` (CA certificate, client certificate, client key) into the C header
`stretch/dtls/firmware/mldsa_certs.h`, so the chip carries its own identity, then runs
`build_variant.sh pqc` and `build_variant.sh dtls`, and lists `bin/pqc` and `bin/dtls`.

### `scripts/demo.sh pqc|dtls 1|2|3`

Starts one of the three terminals for a demo. Each demo needs three terminals, started in order:

| Terminal | What it runs |
|---|---|
| `1` | `tcpdump` on `tap0`, saving the packets to `<logs>/<mode>.pcap` (filter: UDP port 5000, ARP, ICMP). Start it first so the ARP exchange is recorded. Asks for your sudo password. |
| `2` | The server: `bin/pqc/pqc_server` for `pqc`, or wolfSSL's example server (`bin/dtls/wolf_dtls_server`, DTLS 1.3, ML-KEM-768, ML-DSA certificates, client certificate required) for `dtls`. Output goes to `<logs>/server.log`. |
| `3` | The simulated RISC-V chip, loaded with `bin/<mode>/demo.bin`, with the output saved to `<logs>/client.log`. It tells you which command to type at the prompt. |

Log folders: `logs/pqc/` for `pqc`, `stretch/dtls/logs/` for `dtls`.

Both servers listen on UDP port 5000, so **run only one demo at a time**.

---

## 8. Build and run

### Build both firmware images

```bash
$REPO/scripts/make_bins.sh
```

You should see `[build] pqc OK -> bin/pqc/demo.bin` and `[build] dtls OK -> bin/dtls/demo.bin`.
Each build recompiles all of wolfSSL, so it takes a few minutes. To rebuild just one:

```bash
$REPO/scripts/build_variant.sh pqc
$REPO/scripts/build_variant.sh dtls
```

If a build fails, the script prints the error lines and the path of the full log
(`bin/<variant>/build.log`).

### Run the pqc demo (MVP)

Open three terminals, set `WS` and `REPO` in each, and run in this order:

```bash
$REPO/scripts/demo.sh pqc 1      # terminal 1: packet capture
$REPO/scripts/demo.sh pqc 2      # terminal 2: server
$REPO/scripts/demo.sh pqc 3      # terminal 3: RISC-V chip
```

When the `litex-demo-app>` prompt appears in terminal 3, type:

```
pqcnet
```

The client prints `SUCCESS: PQC key exchange + encrypted message complete` and the server prints
`decrypted + authenticated`. Then stop `tcpdump` (Ctrl+C in terminal 1) and the simulator
(Ctrl+C in terminal 3).

Results: `logs/pqc/client.log`, `logs/pqc/server.log`, `logs/pqc/pqc.pcap`.

### Run the dtls demo (DTLS 1.3 + ML-KEM + ML-DSA)

Stop the pqc server first (same port), then:

```bash
$REPO/scripts/demo.sh dtls 1     # terminal 1: packet capture
$REPO/scripts/demo.sh dtls 2     # terminal 2: wolfSSL DTLS 1.3 server
$REPO/scripts/demo.sh dtls 3     # terminal 3: RISC-V chip
```

At the `litex-demo-app>` prompt type:

```
dtlsnet
```

The handshake runs in plain C on a simulated core of about 1 MHz, with ML-DSA signatures and
2 to 7 KB certificates, so it can take a long time. Wait for it. The client prints, in order:
loading of the ML-DSA identity, the ML-KEM-768 key share, the DTLS 1.3 handshake, the protocol
and cipher that were negotiated, the two `[auth]` lines (server certificate verified, client
certificate sent), and finally
`SUCCESS: DTLS 1.3 + ML-KEM-768 + mutual ML-DSA authentication complete`. The server shows the
connection and the decrypted message. Stop `tcpdump` and the simulator afterwards.

Results: `stretch/dtls/logs/client.log`, `stretch/dtls/logs/server.log`,
`stretch/dtls/logs/dtls.pcap` (open with Wireshark, or
`tcpdump -nn -r stretch/dtls/logs/dtls.pcap`).

### The ML-DSA certificates

`stretch/dtls/certs/` holds `ca-cert.pem`, `server-cert.pem`, `server-key.pem`, `client-cert.pem`
and `client-key.pem`. These are wolfSSL's public **test** certificates and keys (an ML-DSA-87 CA
and an ML-DSA-65 leaf signed by it), good for a demo and **not for real use**. To recreate them
from your wolfSSL checkout:

```bash
C=$WS/wolfssl/certs/mldsa
D=$REPO/stretch/dtls/certs
cp $C/mldsa87-ca-cert.pem        $D/ca-cert.pem
cp $C/mldsa65-leaf87ca-cert.pem  $D/server-cert.pem
cp $C/mldsa65-leaf87ca-key.pem   $D/server-key.pem
cp $C/mldsa65-leaf87ca-cert.pem  $D/client-cert.pem
cp $C/mldsa65-leaf87ca-key.pem   $D/client-key.pem
```

Server and client share one identity here. After changing certificates, run
`scripts/make_bins.sh` again so the chip gets the new ones.

---

## 9. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `ARP resolve failed` on the chip | `tap0` is missing or down. Repeat section 6, then start the simulator. |
| `pqcnet` prints `Timeout waiting for CT` | The wrong server is on port 5000. `pqcnet` only works with `pqc_server`; `dtlsnet` only works with the wolfSSL server. Stop the other one. |
| `litex_sim: error: unrecognized arguments: --csr-json` | Your LiteX calls it `--soc-json`. Edit `scripts/demo.sh` (and use it in section 5). |
| `No rule to make target ... variables.mak` | The simulated SoC was never generated, or `$WS/build/sim/software` was deleted. Repeat section 5. |
| Build reports `demo.bin` missing or errors | Read the lines the script prints and `bin/<variant>/build.log`. |
| The chip prints an old program (for example "stage 1") | You ran an old image. Always run the scripts, which delete stale images, and start `demo.sh` again after every rebuild (the simulator reads `demo.bin` only when it starts). |
| `litex_sim: command not found` | The virtual environment is not active: `source $WS/litex-env/bin/activate`. |
| `tap0` is gone after a reboot | Repeat section 6. |
| `dtlsnet` shows nothing for a long time | The ML-DSA operations are slow on the simulated core. Check with `tcpdump` whether packets are flowing before assuming it is stuck. |
