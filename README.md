# Post-Quantum Secure IoT Communication (ML-KEM-768 + AES-256-GCM)

A bare-metal RISC-V IoT client (LiteX simulator) and a host server perform an ML-KEM-768 key
exchange over UDP using wolfSSL, then exchange an AES-256-GCM encrypted message.

**To understand the project, its results and the packet analysis, read
[`work_explanation/REPORT.md`](work_explanation/REPORT.md).** This file only covers how to start it.

## 1. Clone the QTrino environment repository

The LiteX + Verilator simulator and the RISC-V toolchain come from
https://github.com/QTrino-Labs-Pvt-Ltd/Constraint_Env_Sim (read its README for the details).
Install the system packages and clone it:

```bash
sudo apt update
sudo apt install -y build-essential autoconf automake libtool git python3-venv \
                    tcpdump libevent-dev libjson-c-dev verilator

mkdir -p ~/pqc_workspace && cd ~/pqc_workspace
git clone https://github.com/QTrino-Labs-Pvt-Ltd/Constraint_Env_Sim.git
```

## 2. Python virtual environment, LiteX and the RISC-V toolchain

A virtual environment (`litex-env`) keeps LiteX and its Python packages separate from your
system Python, so they cannot conflict with other packages and nothing needs `sudo pip`.
The commands `litex_sim` and `litex_bare_metal_demo` exist only inside it, so **activate it in
every terminal that uses them** (the prompt then starts with `(litex-env)`).

```bash
cd ~/pqc_workspace/Constraint_Env_Sim
python3 -m venv litex-env
source litex-env/bin/activate
chmod +x litex_setup.py
./litex_setup.py --init --install
pip3 install meson ninja
sudo ./litex_setup.py --gcc=riscv
```

## 3. Clone this repository and build the server

wolfSSL is needed by both the server (installed build) and the firmware (compiled from source).

```bash
cd ~/pqc_workspace
git clone https://github.com/wolfSSL/wolfssl.git
git clone <this-repo-url> pqc_iot_secure_comm

cd wolfssl
git checkout <wolfSSL commit hash>
./autogen.sh
./configure --enable-cryptonly --prefix=$HOME/wolf-host
make -j$(nproc) && make install

cd ~/pqc_workspace/pqc_iot_secure_comm
make                               # builds ./pqc_server
```

## 4. Build the client firmware

Set these three shortcuts in **every new terminal** from here on:

```bash
export WS=~/pqc_workspace
export SIM=$WS/Constraint_Env_Sim
export REPO=$WS/pqc_iot_secure_comm
```

Generate the simulated SoC with Ethernet once (wait for the `litex>` prompt, then press
Ctrl+C; the first run takes several minutes), copy the firmware into the LiteX demo folder,
and build it:

```bash
cd $SIM && source litex-env/bin/activate

litex_sim --csr-json csr.json --cpu-type=vexriscv --cpu-variant=full --integrated-main-ram-size=0x06400000 --integrated-sram-size=0x80000 --with-ethernet --local-ip 192.168.1.50 --remote-ip 192.168.1.100 --ram-init=demo/demo.bin 2>&1 | tee client.log

DEMO=$(python3 -c "import litex, os; print(os.path.join(os.path.dirname(litex.__file__), 'soc/software/demo'))")
cp $REPO/firmware/* "$DEMO"/

export WOLF_DIR=$WS/wolfssl
litex_bare_metal_demo --build-path=build/sim
ls demo/demo.bin                   # firmware image
```

## 5. Create the virtual network cable (once per boot)

```bash
sudo ip tuntap add dev tap0 mode tap user $USER
sudo ip addr add 192.168.1.100/24 dev tap0
sudo ip link set tap0 up
```

## 6. Run the demo (three terminals, in this order)

Set the three shortcuts (`WS`, `SIM`, `REPO`) in each terminal first. Everything is saved in the
`logs/` folder of this repository.

**Terminal 1: packet capture** (start first so the ARP exchange is recorded)

```bash
sudo tcpdump -i tap0 -w $REPO/logs/pqc_handshake.pcap "udp port 5000 or arp"
```

**Terminal 2: server**

```bash
cd $REPO
./pqc_server 2>&1 | tee logs/server.log
```

**Terminal 3: RISC-V client** (needs the virtual environment)

```bash
cd $SIM && source litex-env/bin/activate
litex_sim --csr-json csr.json --cpu-type=vexriscv --cpu-variant=full --integrated-main-ram-size=0x06400000 --integrated-sram-size=0x80000 --with-ethernet --local-ip 192.168.1.50 --remote-ip 192.168.1.100 --ram-init=demo/demo.bin 2>&1 | tee client.litex_sim --csr-json csr.json --cpu-type=vexriscv --cpu-variant=full --integrated-main-ram-size=0x06400000 --integrated-sram-size=0x80000 --with-ethernet --local-ip 192.168.1.50 --remote-ip 192.168.1.100 --ram-init=demo/demo.bin 2>&1 | tee $REPO/logs/client.log
```

When the `litex-demo-app>` prompt appears in Terminal 3, type:

```
pqcnet
```

The client prints `SUCCESS: PQC key exchange + encrypted message complete` and the server prints
`decrypted + authenticated`. Then stop `tcpdump` (Ctrl+C in Terminal 1) and the simulator
(Ctrl+C in Terminal 3).

Results: `logs/client.log`, `logs/server.log`, `logs/pqc_handshake.pcap`
(open with Wireshark or `tcpdump -nn -r logs/pqc_handshake.pcap`).
