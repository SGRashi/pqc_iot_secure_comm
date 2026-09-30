# Post-Quantum Secure IoT Communication: Project Report

**Team:** `<team name / members>`
**Event:** Inter IIT InfoSec Internal Hackathon
**Video:** `<link or demo_video.mp4>`

This report is the written version of the 2-minute demo video. Each section matches one
part of the video: a short **Narration** (what is said), an **Explanation** (what is
happening and why), and a screenshot placeholder (**Figure**) to fill in.


## 1. Introduction

**Narration:**
"This project shows post-quantum secure communication between a bare-metal RISC-V IoT
device and a server. The two sides agree on a secret key using ML-KEM-768, a quantum-resistant
key exchange standardized by NIST, and then use that key to send an AES-encrypted message."

**Explanation:**
Today's key exchanges (RSA, elliptic-curve Diffie-Hellman) can be broken by a large quantum
computer. Attackers can record encrypted traffic now and decrypt it later. ML-KEM (formerly
Kyber, standardized as FIPS 203) is designed to resist quantum attacks. The challenge is that
it is heavy for tiny IoT devices, so this project runs it on a simulated bare-metal RISC-V
chip with no operating system.

| Item | Choice |
|------|--------|
| Key exchange (KEM) | ML-KEM-768 (FIPS 203) |
| Cryptography library | wolfSSL / wolfCrypt |
| Symmetric encryption | AES-256-GCM |
| Client (IoT device) | LiteX SoC with VexRiscv RISC-V CPU, simulated with Verilator, bare-metal firmware |
| Server | C program on the host PC |
| Transport | UDP over a virtual Ethernet link (`tap0`) |
| Evidence | Packet capture (`tcpdump`, viewed in Wireshark) and console logs |

**Figure :** the three terminals side by side.

![Figure 1: Terminal 1](../logs/docs/terminal1.png)
![Figure 1: Terminal 2](../logs/docs/terminal2.png)
![Figure 1: Terminal 3](../logs/docs/terminal3.png)

---

## 2. System setup

**Narration:**
"On the left, tcpdump records the network traffic. In the middle, the server is listening on
UDP port 5000. On the right, the simulated RISC-V chip boots and gets ready to run the client."

**Explanation:**
Three programs run at the same time. The simulated chip and the PC are connected by a virtual
network cable (`tap0`), so the packets between them can be captured like real network traffic.

| Terminal | Program | Role |
|----------|---------|------|
| 1 | `tcpdump -i tap0 -w pqc_handshake.pcap` | Records every packet on the link (the evidence) |
| 2 | `./pqc_server` | Server: encapsulates the shared secret, decrypts the message |
| 3 | `litex_sim ... --ram-init=demo/demo.bin` | Simulated RISC-V SoC running the client firmware |

| Address | Owner |
|---------|-------|
| 192.168.1.50 : 6000 | RISC-V client (simulated IoT device) |
| 192.168.1.100 : 5000 | Server on the host PC |

```
RISC-V client (192.168.1.50)  <--- tap0 virtual cable --->  Server (192.168.1.100)
                                        |
                                    tcpdump records here
```

---

## 3. The key exchange, on the client

**Narration:**
"I type `pqcnet` at the prompt. The client first resolves the server's address, then generates
an ML-KEM key pair and sends the public key to the server. The server replies with a ciphertext.
The client decapsulates it and obtains the shared secret. It then encrypts a short secret message ("My Password is 1234567") with
AES-256-GCM using that secret, sends it, and receives an acknowledgement from the server."

**Explanation:** the protocol has four messages. Each fits in one UDP packet, and every packet
starts with the marker `PQC1` and a type byte.

| Step | Direction | Message | Content | What happens |
|------|-----------|---------|---------|--------------|
| 1 | client -> server | HELLO (0x01) | ML-KEM-768 public key, 1184 B | Client generates a key pair and shares the public half |
| 2 | server -> client | CT (0x02) | ML-KEM ciphertext, 1088 B | Server encapsulates: creates a random secret and encrypts it to the public key |
| 3 | client | (local) | shared secret, 32 B | Client decapsulates the ciphertext with its private key and gets the same secret |
| 4 | client -> server | DATA (0x03) | IV (12) + tag (16) + ciphertext (22) | Client encrypts the message `My Password is 1234567` (22 bytes) with AES-256-GCM, using the shared secret as the key |
| 5 | server -> client | ACK (0x04) | `DECRYPT_OK` | Server decrypted and verified the message |

How the client's console lines map to those steps:

| Console output | Meaning |
|----------------|---------|
| `[net] server MAC resolved` | ARP found the server on the link |
| `[1/4] Generating ML-KEM-768 key pair...` | Key generation on the RISC-V core |
| `[net] -> HELLO sent (algorithm: ML-KEM-768, FIPS 203)` | Public key sent (step 1) |
| `[net] <- CT received` | Ciphertext arrived (step 2) |
| `[3/4] Decapsulating shared secret...` | Client recovers the secret (step 3) |
| `[4/4] Encrypting message with AES-256-GCM...` | Message encrypted with the shared key |
| `[net] -> DATA sent` | Encrypted message sent (step 4) |
| `SUCCESS: PQC key exchange + encrypted message complete` | ACK received (step 5) |

**Figure :** client output.
![Figure 1: Client output](../logs/docs/client.png)

---

## 4. The server side

**Narration:**
"On the server, we see the same exchange from the other side. It received the public key, created
the ciphertext, and computed the same shared secret. It then received the encrypted message,
verified the authentication tag, and decrypted it back to the original message, My Password is 1234567."

**Explanation:**
AES-GCM is authenticated encryption. Decryption succeeds only if the key is the same on both
sides and the message was not modified. Seeing the original text on the server therefore proves
both sides derived an identical secret without it ever being sent over the network.

| Server output | Meaning |
|---------------|---------|
| `<- HELLO` and `algorithm: ML-KEM-768 (FIPS 203)` | Received the client's public key |
| `-> CT sent`, `shared secret: ...` | Encapsulated and answered; the secret matches the client's |
| `<- DATA (22 bytes encrypted)` | Received the AES-GCM message |
| `decrypted + authenticated: "My Password is 1234567"` | Tag verified and plaintext recovered |
| `-> ACK sent` | Confirmation returned to the client |

**Figure :** the server terminal.
![Figure 1: Server output](../logs/docs/server.png)

---

## 5. Packet capture: proof of the PQC exchange

**Narration:**
"Here is the packet capture. After the address lookup, the client sends a 1189-byte packet. That
is the 1184-byte ML-KEM-768 public key plus a 5-byte header. The server answers with 1093 bytes,
which is the 1088-byte ML-KEM ciphertext. Those sizes are specific to ML-KEM-768, which proves the
key exchange used the post-quantum algorithm. After that, only a small encrypted message and an
acknowledgement are exchanged."

**Explanation:** the capture (Figure 5) contains 7 packets. Wireshark's *Length* column is the
whole Ethernet frame, which is the UDP payload (*Len*) plus 42 bytes of Ethernet, IP and UDP headers
(for example 1189 + 42 = 1231). Packets 1-2 set up the link, packets 3-6 are the actual PQC exchange,
and packet 7 is unrelated background traffic.

### Why the packet lengths are larger than the raw cryptographic data

The ML-KEM sizes are fixed by the standard (public key 1184 B, ciphertext 1088 B), but the sizes
shown in Wireshark are larger because each message is wrapped in extra headers on its way onto
the network. Two different columns in Wireshark measure two different things:

- **`Len=` in the Info column** is the UDP payload: the data our program sends
  (crypto data + our 5-byte header).
- **The `Length` column** is the whole Ethernet frame on the wire (UDP payload + 42 bytes of network headers).

| Layer | Added by | Size | Purpose |
|-------|----------|-----:|---------|
| Cryptographic data | wolfCrypt | 1184 / 1088 / 50 / 10 B | Public key, ML-KEM ciphertext, IV + tag + AES-GCM ciphertext, or `DECRYPT_OK` |
| Protocol header (`PQC1` + type) | our own code | 5 B | Identifies our protocol and the message type |
| UDP header | network stack | 8 B | Source and destination ports, length, checksum |
| IPv4 header | network stack | 20 B | Source and destination IP addresses, protocol number |
| Ethernet header | network stack | 14 B | Source and destination MAC addresses, next-protocol type |

Worked example for the ML-KEM ciphertext (packet 4):

```
1088   ML-KEM-768 ciphertext
+  5   PQC1 header               ->  1093  =  UDP payload  (Len=1093)
+  8   UDP header
+ 20   IPv4 header
+ 14   Ethernet header           ->  1135  =  frame on the wire  (Length column)
```

The same calculation for every packet of the exchange:

| Packet | Crypto data (B) | + our header (5) = `Len` | + network headers (42) = `Length` |
|--------|----------------:|-------------------------:|----------------------------------:|
| HELLO (public key) | 1184 | 1189 | 1231 |
| CT (ciphertext) | 1088 | 1093 | 1135 |
| DATA (IV 12 + tag 16 + ciphertext 22) | 50 | 55 | 97 |
| ACK (`DECRYPT_OK`) | 10 | 15 | 57 |

The 42 bytes of network headers are added automatically (by LiteX's `libliteeth` on the RISC-V
client and by Linux on the host); only the 5-byte header is our own. The cryptographic data
itself is never modified: it is exactly 1184 and 1088 bytes, which is why subtracting our 5-byte
header from `Len` recovers the ML-KEM-768 sizes.

### Packet-by-packet explanation

| No. | Time (s) | Source -> Destination | Protocol | Length (frame) | Info | What it is and what it proves |
|----:|---------:|-----------------------|----------|---------------:|------|-------------------------------|
| 1 | 0.000 | RISC-V client `10:e2:d5:00:00:01` -> broadcast | ARP | 60 | Who has 192.168.1.100? Tell 192.168.1.50 | **Address lookup.** The client knows the server's IP but not its MAC, so it asks everyone on the link. The bytes show the target IP `c0 a8 01 64` (192.168.1.100) and the sender IP `c0 a8 01 32` (192.168.1.50). |
| 2 | 0.000 | Server `tap0` `aa:b6:24:69:77:21` -> client | ARP | 42 | 192.168.1.100 is at aa:b6:24:69:77:21 | **Address reply.** The server answers with its MAC. The client prints `server MAC resolved` and can now send UDP packets. |
| 3 | 0.671 | 192.168.1.50:6000 -> 192.168.1.100:5000 | UDP | 1231 | Len=1189 | **HELLO (message 1).** 5-byte header + the **1184-byte ML-KEM-768 public key**. The 0.67 s gap after ARP is the time the RISC-V core spent generating the key pair. |
| 4 | 0.674 | 192.168.1.100:5000 -> 192.168.1.50:6000 | UDP | 1135 | Len=1093 | **CT (message 2).** 5-byte header + the **1088-byte ML-KEM-768 ciphertext**. It follows HELLO by only 3 ms because the PC server encapsulates very quickly. It carries the shared secret in encrypted form. |
| 5 | 1.853 | 192.168.1.50:6000 -> 192.168.1.100:5000 | UDP | 97 | Len=55 | **DATA (message 3).** 5-byte header + IV (12) + GCM tag (16) + **22-byte AES-256-GCM ciphertext** of the message `My Password is 1234567`. The 1.18 s gap after packet 4 is the RISC-V core decapsulating the secret and encrypting the message. |
| 6 | 1.853 | 192.168.1.100:5000 -> 192.168.1.50:6000 | UDP | 57 | Len=15 | **ACK (message 4).** 5-byte header + `DECRYPT_OK`. It arrives about 0.1 ms after DATA: the server decrypted the message and verified the tag, which shows both sides held the same secret. |
| 7 | 5.905 | Server `tap0` -> RISC-V client (unicast) | ARP | 42 | Who has 192.168.1.50? Tell 192.168.1.100 | **Background traffic, not part of the protocol.** About 5 s after the last packet, Linux re-checks that the client is still on the link by sending an ARP probe. Nobody answers because the client firmware stopped servicing the network when `pqcnet` finished. Whether this packet is captured depends on when `tcpdump` is stopped (stop it right after the ACK and the capture has only 6 packets). Harmless. |

Summary of the exchange (packets 3-6):

| Phase | Packets | Bytes of UDP payload | Time |
|-------|---------|---------------------:|------|
| Key exchange (ML-KEM-768) | 3 and 4 | 1189 + 1093 = 2282 | HELLO at 0.67 s, CT 3 ms later |
| Encrypted message (AES-256-GCM) | 5 and 6 | 55 + 15 = 70 | DATA at 1.85 s, ACK 0.1 ms later |
| Whole exchange, HELLO to ACK | 3 to 6 | 2352 | about 1.2 s of real time |

The post-quantum key exchange accounts for about 97% of the bytes sent. That is the price of
quantum resistance and the reason it matters on constrained devices.

**The message never appears in plain text on the network.** Applying the Wireshark display filter
`frame contains "Password"` matches **0 packets**, even though the server prints the decrypted text
`My Password is 1234567`. Only the 22-byte AES-GCM ciphertext (plus the IV and tag) is sent, so the
content is hidden. Its length is not hidden: an observer can still see that the encrypted message is
22 bytes long, as with any standard encryption.

| ML-KEM parameter set | Public key | Ciphertext | Shared secret |
|----------------------|-----------:|-----------:|--------------:|
| ML-KEM-512 | 800 B | 768 B | 32 B |
| **ML-KEM-768 (used)** | **1184 B** | **1088 B** | **32 B** |
| ML-KEM-1024 | 1568 B | 1568 B | 32 B |

The captured sizes (1184 and 1088) match only ML-KEM-768.

**Figure :** Wireshark packet list (6 packets: ARP, HELLO, CT, DATA, ACK).
![Figure 1: Wireshark packets](../logs/docs/wireshark.png)



**Figure :** the filter `frame contains "Password"` matches no packets, so the plaintext is never sent in the clear.
![Figure 1: No plaintext on the wire](../logs/docs/wireshark_filter.png)

---

## 6. Security summary

| Property | How it is achieved |
|----------|--------------------|
| Quantum-resistant key exchange | ML-KEM-768 (lattice-based, FIPS 203) |
| Confidentiality of the message | AES-256-GCM using the ML-KEM shared secret as the key |
| Integrity and authenticity of the message | GCM authentication tag, verified by the server before accepting the data |
| Secret never sent over the network | Only the public key and the ML-KEM ciphertext are transmitted |
| Fresh key per session | A new key pair and a new random IV are generated on every run |

---


**Project files:**

| File | Purpose |
|------|---------|
| `firmware/pqc_client.c` | IoT client firmware |
| `pqc_server.c` | Host server |
| `firmware/helloc.c` | Standalone on-device KEM + AES-GCM self-test |
| `firmware/user_settings.h`, `Makefile`, `wolf_stubs.c`, `main.c` | Bare-metal build and integration |
| `logs/` | Console logs, packet capture, screenshots |
| `README.md` | Setup and run instructions |

**Figure :** The directory tree
![Figure 1: Tree](../logs/docs/directory_tree.png)
