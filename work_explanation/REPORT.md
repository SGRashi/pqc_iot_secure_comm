# Post-Quantum Secure IoT Communication: Project Report

**Video:** [▶️ Watch Demo](demo_video.mp4)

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

This report covers **two demos** that run on the same simulated chip and the same virtual network cable:

| Demo | Firmware command | What it is | Described in |
|------|------------------|------------|--------------|
| **pqc** (MVP) | `pqcnet` | ML-KEM-768 key exchange over a small custom UDP protocol, then an AES-256-GCM encrypted message | Sections 1 to 5 |
| **dtls** (stretch goal) | `dtlsnet` | A standard **DTLS 1.3** handshake with ML-KEM-768 key exchange and **ML-DSA** mutual authentication, then an encrypted message | Sections 6 and 7 |

**Figure :** the three terminals side by side.

![Figure 1: Terminal 1](../logs/docs/terminal1.png)
![Figure 1: Terminal 2](../logs/docs/terminal2.png)
![Figure 1: Terminal 3](../logs/docs/terminal3.png)
![Figure 1: Script](../logs/docs/terminal_script.png)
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

---

## 6. Stretch goal: DTLS 1.3 with ML-KEM and ML-DSA

### 6.1 Why a second demo?

`pqcnet` proves that a post-quantum key exchange works on a tiny device. But it is a *custom*
protocol, and it leaves three gaps:

1. **Nobody is authenticated.** The client has no way to know that the ciphertext it received came
   from the real server. An attacker sitting on the link could answer the client's HELLO with
   their own ciphertext and the client would happily encrypt its message to the attacker. The
   ML-KEM exchange hides the message from someone who only *listens*; it does not stop someone
   who *impersonates* the server.
2. **It is not a standard.** Only our own `pqc_server` can talk to our own client. Every detail
   (message layout, using the shared secret directly as the AES key, one IV per message) was
   designed by us, and nobody has reviewed it the way a standard protocol is reviewed.
3. **It is fragile.** There are no retransmissions (if one UDP packet is lost the client waits
   about 30 s and gives up), no sequence numbers (a recorded DATA packet could be replayed), and
   only one message can be sent.

The stretch goals of the challenge address exactly this: put the post-quantum key exchange
inside a **standard DTLS 1.3 handshake**, and add a **post-quantum digital signature (ML-DSA)** so
that **both sides verify each other's identity**.

### 6.2 What is DTLS 1.3?

**TLS 1.3** (RFC 8446) is the protocol that protects HTTPS. It runs over TCP, which already
delivers bytes reliably and in order. **DTLS 1.3** (RFC 9147) is the same protocol adapted to run
over **UDP**, which loses, duplicates and reorders packets. IoT devices often use UDP, which is why
DTLS is the natural choice here.

DTLS 1.3 gives the connection, in one standard package:

| Feature | What it does | What `pqcnet` did instead |
|---------|--------------|---------------------------|
| **Handshake** | Both sides agree on keys, algorithms and identities in a fixed, reviewed sequence | Four custom messages |
| **Key schedule** | The key exchange result goes through HKDF together with a hash of every handshake message, giving separate keys for each direction and purpose | The ML-KEM shared secret was used directly as the AES key |
| **Authentication** | Certificates and signatures prove who each side is | None |
| **Reliability** | Acknowledgements and timers resend lost handshake messages; large messages are split into fragments and reassembled | None: a lost packet means a timeout |
| **Record protection** | Every message is encrypted and authenticated with an AEAD cipher, with sequence numbers and a replay window | One AES-256-GCM message with a random IV |
| **Anti-spoofing** | The server can ask the client to prove its address with a cookie | None |
| **Many messages** | After the handshake, any number of messages can be exchanged under the same keys | One message |

The **key exchange itself is the same idea as in `pqcnet`**. In the TLS 1.3 handshake the client
puts its ML-KEM public key in the `key_share` extension of its first message (ClientHello), and the
server answers with the ML-KEM ciphertext in the `key_share` of its reply (ServerHello). That is
`HELLO` and `CT` from `pqcnet`, in standard clothing.

### 6.3 What is ML-DSA?

**ML-DSA** (Module-Lattice-Based Digital Signature Algorithm, standardized as **FIPS 204**,
formerly called **Dilithium**) is the post-quantum **digital signature** algorithm. It is the
signature counterpart of ML-KEM, and both are built on lattice problems that are believed to resist
quantum computers.

The two algorithms do different jobs:

| | ML-KEM (FIPS 203) | ML-DSA (FIPS 204) |
|---|-------------------|-------------------|
| Kind | Key encapsulation: creates a shared secret | Digital signature: signs and verifies |
| Question it answers | "How do we get a secret key that only we two know?" | "Who is really on the other end?" and "Was this really signed by the owner of this key?" |
| What the private key does | Opens the ciphertext | Creates a signature |
| What the public key does | Locks the secret | Checks a signature |
| Used here for | **Confidentiality** (the traffic keys) | **Authentication** (identities) |
| Existing classical equivalent it replaces | ECDH / RSA key exchange | ECDSA / RSA signatures |

ML-DSA has three parameter sets. All values are fixed by the standard:

| Parameter set | Public key | Private key | Signature | Security category |
|---------------|-----------:|------------:|----------:|-------------------|
| ML-DSA-44 | 1312 B | 2560 B | 2420 B | 2 |
| **ML-DSA-65** | **1952 B** | **4032 B** | **3309 B** | **3 (the level of ML-KEM-768)** |
| ML-DSA-87 | 2592 B | 4896 B | 4627 B | 5 |

Compare this with a classical ECDSA P-256 signature, which is only 64 bytes. **Post-quantum
signatures are about 50 times larger**, which is why certificates and handshakes grow so much (see
section 7).

An important detail: ML-DSA is used only to **prove identity**. It does not encrypt anything and
it does not produce the session keys. Those still come from ML-KEM. Because the session keys are
created fresh for every connection, stealing a long-term ML-DSA key later would let an attacker
*impersonate* the device in the future, but it would not reveal what was said in past sessions.

### 6.4 How the handshake works

This is the sequence that `dtlsnet` and the wolfSSL server perform. The first two messages travel in
clear text (and carry the ML-KEM exchange). Everything after the ServerHello is encrypted with
keys derived from the ML-KEM result.

```
 RISC-V client (192.168.1.50)                         Server (192.168.1.100)

 ClientHello ----------------------------------------------------------->
   ML-KEM-768 public key (key_share, 1184 B)
   supported groups, signature algorithms (incl. ML-DSA)
                       (optional: HelloRetryRequest with a cookie)
 <----------------------------------------------------------- ServerHello
                                ML-KEM-768 ciphertext (key_share, 1088 B)
              === both sides now hold the same ML-KEM secret and derive handshake keys ===
 <----------------------------------------------------- EncryptedExtensions
 <------------------------------------------------------ CertificateRequest   (asks for the client's identity)
 <------------------------------------------------------------- Certificate   (server's ML-DSA certificate)
 <------------------------------------------------------- CertificateVerify   (ML-DSA signature over the handshake)
 <------------------------------------------------------------------ Finished
   client verifies the server's certificate against the ML-DSA CA
   client verifies the server's signature  ->  SERVER AUTHENTICATED
 Certificate -------------------------------------------------------------->   (client's ML-DSA certificate)
 CertificateVerify -------------------------------------------------------->   (ML-DSA signature, made on the chip)
 Finished ----------------------------------------------------------------->
                                  server verifies the client's certificate and signature
                                                         ->  CLIENT AUTHENTICATED
              === traffic keys derived; handshake complete ===
 Application data (encrypted records) <---------------------------------->
```

What the authentication messages mean:

| Message | Content | What it proves |
|---------|---------|----------------|
| **Certificate** | The sender's ML-DSA public key, a name, and a signature by the Certificate Authority (CA) | "This public key belongs to this identity, vouched for by the CA that you trust" |
| **CertificateVerify** | An ML-DSA signature, made with the sender's private key, over a hash of the whole handshake so far | "I really own the private key that matches that certificate, and I am part of *this* handshake" (it cannot be replayed from another session) |
| **Finished** | A MAC over the whole handshake | "Nobody changed any handshake message on the way" |

Both directions do this, so the authentication is **mutual**. The server requests it with
`CertificateRequest` and refuses the connection if the client does not present a valid
certificate.

### 6.5 What runs where

You do not implement the protocol yourself. wolfSSL does the whole DTLS 1.3 handshake and the
ML-KEM and ML-DSA mathematics. Our code supplies the device-specific pieces:

| Piece | File | What it does |
|-------|------|--------------|
| DTLS client | `stretch/dtls/firmware/dtls_client.c` | The `dtlsnet` command: brings up the network, loads the identity, runs `wolfSSL_connect`, sends the message, prints progress |
| Network glue | `io_send` / `io_recv` in `dtls_client.c` | wolfSSL asks these two functions to send and receive datagrams; they use LiteX's `udp_send()` and a small queue filled by the UDP receive callback. `io_recv` waits for the timeout that wolfSSL asks for and then reports a timeout, which makes wolfSSL retransmit |
| Embedded identity | `mldsa_certs.h` (generated from `stretch/dtls/certs/`) | The CA certificate, the client certificate and the client private key as C arrays |
| Feature switches | `user_settings_dtls.h` | Turns on DTLS 1.3, ML-KEM, ML-DSA, ECC, SHA-384/512 and certificate parsing; turns off legacy algorithms such as 3DES |
| Operating-system substitutes | `wolf_stubs.c` | Memory allocator (heap in main RAM), `LowResTimer()` seconds counter for DTLS timeouts, and small C library functions the chip lacks |
| ML-KEM and ML-DSA algorithms | wolfSSL: `wc_mlkem.c`, `wc_mldsa.c` | The post-quantum mathematics, compiled into the firmware |
| Server | wolfSSL example server, run by `scripts/demo.sh dtls 2` | DTLS 1.3 with `--pqc ML_KEM_768`; its ML-DSA certificate and key; the CA for checking the client |

### 6.6 Certificates and trust on the chip

Identities in a TLS-style protocol are certificates issued by a Certificate Authority (CA). The
CA's certificate is the **trust anchor**: a device accepts any certificate that the CA has signed.

| Item | Algorithm | Size on the chip |
|------|-----------|-----------------:|
| CA certificate (trust anchor) | ML-DSA-87 | 7608 B |
| Client certificate | ML-DSA-65, signed by the CA | 6973 B |
| Client private key | ML-DSA-65 | 4098 B |

These sizes follow from FIPS 204. For example the client certificate holds a 1952-byte ML-DSA-65
public key and a 4627-byte ML-DSA-87 signature from the CA, plus a few hundred bytes of
certificate fields.

The client is configured to **verify the server** (`WOLFSSL_VERIFY_PEER`) against that CA only. If
the server presented a classical certificate, or one signed by another CA, the handshake would
fail. The server is started with the same CA (`-A`) and requires a client certificate, which makes
the authentication mutual.

### 6.7 The client, step by step

**Narration:**
"Now the stretch goal. I type `dtlsnet`. The client loads its ML-DSA identity and then runs a real
DTLS 1.3 handshake. The key exchange is ML-KEM-768, exactly as before, but now it is part of a
standard protocol. The server proves its identity with an ML-DSA certificate and signature, and the
client proves its own identity the same way. Only then is the encrypted message sent."

**Explanation:** the console lines of `dtlsnet` map to the protocol like this.

| Console output | Meaning |
|----------------|---------|
| `[net] server MAC resolved` | ARP found the server on the link (same as `pqcnet`) |
| `[1/4] loading ML-DSA identity...` and the three sizes | The CA certificate, the client certificate and the client private key were loaded from the firmware image |
| `[2/4] key share ML-KEM-768 selected` | The client will offer an ML-KEM-768 key share in its ClientHello |
| `[3/4] DTLS 1.3 handshake ...` | `wolfSSL_connect` is running: ML-KEM key generation, sending ClientHello, receiving the server's flight, verifying the server's ML-DSA certificate and signature, signing with the client's ML-DSA key, Finished. This is the slow part on the simulated chip |
| `[net] handshake complete`, `protocol: DTLSv1.3`, `cipher: ...` | The handshake succeeded; the protocol version and the negotiated AEAD cipher suite are shown |
| `[auth] server certificate verified against the ML-DSA CA` | The server was authenticated (printed only after `wolfSSL_connect` succeeded with verification switched on) |
| `[auth] client certificate sent, handshake signed with the ML-DSA key` | The client authenticated itself |
| `[4/4] sending application data: My Password is 1234567` | The message goes out as an encrypted DTLS record |
| `[net] <- server reply` | The server's encrypted reply was received and decrypted |
| `SUCCESS: DTLS 1.3 + ML-KEM-768 + mutual ML-DSA authentication complete` | Everything worked |

**Figure :** `dtlsnet` client output.
![Figure: dtlsnet client output](../logs/docs/dtls_client.png)

### 6.8 The server side

The server is wolfSSL's own example server, started by `scripts/demo.sh dtls 2`:

| Option | Meaning |
|--------|---------|
| `-u -v 4` | DTLS (UDP), version 1.3 |
| `-p 5000` | Same UDP port as `pqcnet` |
| `--pqc ML_KEM_768` | Offer only the ML-KEM-768 key share |
| `-c server-cert.pem -k server-key.pem` | The server's ML-DSA certificate and private key |
| `-A ca-cert.pem` | The CA used to verify the client's certificate; because it is given, a client certificate is required |

The server prints the post-quantum KEM in use, accepts the connection, and shows the decrypted
message from the client. A successful handshake on the server side means that the client's
certificate chain and its ML-DSA signature were valid.

**Figure :** the DTLS server terminal.
![Figure: dtls server output](../logs/docs/dtls_server.png)

### 6.9 What the packet capture shows

The capture (`stretch/dtls/logs/dtls.pcap`) is recorded the same way as for `pqcnet`. In Wireshark
use the display filter `dtls` to see only the DTLS packets.

| What to look at | What to expect | What it proves |
|-----------------|----------------|----------------|
| First client datagram (ClientHello, filter `dtls.handshake.type == 1`) | About 1.4 KB; expand the extensions: `supported_groups` and `key_share` carry the ML-KEM group and a **1184-byte** key share; `signature_algorithms` lists ML-DSA | The key exchange is ML-KEM-768, now inside DTLS |
| First server datagram (ServerHello) | About 1.2 KB, containing a **1088-byte** key share | The ML-KEM ciphertext, same size as `CT` in `pqcnet` |
| Everything after the ServerHello | Several more datagrams of about 1.4 KB in each direction, shown as encrypted records | The certificates and ML-DSA signatures. In TLS 1.3 these are encrypted, so the capture shows their *size* but not their content |
| Application data | Small encrypted records; the filter `frame contains "Password"` matches **0 packets** | The message is protected by the DTLS record layer |

Note that because TLS 1.3 encrypts the certificates, the capture alone cannot show the ML-DSA
signatures. The evidence for ML-DSA is: the `signature_algorithms` extension in the ClientHello, the
large encrypted handshake flights, and the fact that the handshake **only succeeds** if the server
and the client both present certificates signed by the ML-DSA CA.

**Figure :** Wireshark view of the DTLS handshake.
![Figure: DTLS handshake in Wireshark](../logs/docs/wireshark_dtls.png)

---

## 7. `pqcnet` versus `dtlsnet`

Both commands run on the same chip, over the same link and port, and both use **ML-KEM-768** to
agree on a secret. They differ in everything around the key exchange.

### 7.1 Side by side

| | `pqcnet` (MVP) | `dtlsnet` (stretch goal) |
|---|----------------|--------------------------|
| **Protocol** | Custom: `PQC1` header + 4 messages | Standard DTLS 1.3 (RFC 9147) |
| **Transport** | UDP | UDP |
| **Key exchange** | ML-KEM-768, raw public key and ciphertext | ML-KEM-768 inside the TLS 1.3 `key_share` extension |
| **Authentication** | **None** | **Mutual**: ML-DSA certificates and signatures in both directions |
| **Protection against an impersonating server** | No | Yes: the server must present a certificate signed by the trusted CA and sign the handshake |
| **Protection against an impersonating client** | No | Yes: the server requires a valid client certificate |
| **How the session key is made** | The ML-KEM shared secret **is** the AES key | The ML-KEM secret is mixed by HKDF with a hash of all handshake messages; separate keys per direction |
| **Message protection** | AES-256-GCM called by our own code, random IV, fixed label as AAD | DTLS record layer: AEAD cipher, sequence numbers, replay window, header protection |
| **Replay protection** | None in the protocol | Yes (record sequence numbers and a replay window) |
| **Lost packets** | Not handled: the client gives up after about 30 s | Handled: acknowledgements, timers and retransmission |
| **Large messages** | Each message must fit one packet (largest is 1189 B) | Large handshake messages are split into fragments and reassembled |
| **Messages after the handshake** | One | Any number |
| **Handshake downgrade / tampering** | Not detected | Detected: the `Finished` messages authenticate the whole handshake |
| **Interoperability** | Only our own `pqc_server` | Any DTLS 1.3 server that supports ML-KEM and ML-DSA |
| **Who designed the protocol** | Us, for this project | IETF, with years of review |
| **Server program** | `bin/pqc/pqc_server` | wolfSSL example server |
| **Post-quantum algorithms** | ML-KEM-768 | ML-KEM-768 **and** ML-DSA (65 for the leaf, 87 for the CA) |
| **Firmware size** | Smaller | `demo.bin` is 318,440 bytes: the DTLS layer, certificate parsing and ML-DSA are included |

### 7.2 What `dtlsnet` adds

1. **Identity.** The device and the server each prove who they are. This closes the
   impersonation gap of `pqcnet`.
2. **A standard, reviewed protocol** with proper key derivation, tamper detection and replay
   protection, instead of a home-made scheme.
3. **Robustness on a real network**: retransmission, fragmentation and many messages per session.
4. **Post-quantum authentication.** Using ML-KEM alone would leave the identity part of the
   handshake protected only by classical signatures such as ECDSA. A large quantum computer could
   forge those, so an attacker could impersonate a server in the future. ML-DSA removes that
   weakness.

### 7.3 What it costs

Post-quantum signatures are large, and everything has to be computed on a very small core. The
numbers below are **approximate**, derived from the standard sizes; replace them with the values
measured in your own capture.

| Item | `pqcnet` | `dtlsnet` (approx.) |
|------|---------:|--------------------:|
| ML-KEM public key sent | 1184 B | 1184 B (inside the ClientHello, about 1.4 KB) |
| ML-KEM ciphertext received | 1088 B | 1088 B (inside the ServerHello, about 1.2 KB) |
| Server certificate | none | about 7 KB |
| Server signature (CertificateVerify) | none | about 3.3 KB |
| Client certificate | none | about 7 KB |
| Client signature (CertificateVerify) | none | about 3.3 KB |
| **Handshake data in total** | **about 2.3 KB** | **roughly 23 KB, about ten times more** |
| Public-key operations on the chip | 1 key generation, 1 decapsulation | the same, plus verifying the server's certificate chain (2 ML-DSA verifications), and 1 ML-DSA signature |
| Time on the simulated chip | about 1.2 s from HELLO to ACK | much longer; the ML-DSA steps dominate (insert your measured time) |

This is the central trade-off of post-quantum security on constrained devices: **ML-KEM is
moderately heavy, ML-DSA is heavier and much larger on the wire, and authentication needs both
certificates and signatures in each direction.** The `pqcnet` demo shows the key exchange in its
simplest form, and the `dtlsnet` demo shows the realistic cost of using it with authentication
and in a standard protocol.

### 7.4 Which one answers which requirement

| Challenge item | Covered by |
|----------------|------------|
| MVP 1: client-server over UDP | `pqcnet`, and also `dtlsnet` |
| MVP 2: post-quantum KEM from wolfSSL | `pqcnet`, and also `dtlsnet` |
| MVP 3: shared secret used to encrypt a message with AES and decrypt it on the server | `pqcnet` (AES-256-GCM in our own code) |
| MVP 4: packet capture proving the key exchange | `pqcnet` (section 5), and `dtlsnet` (section 6.9) |
| Stretch: implement over DTLS 1.3 | `dtlsnet` |
| Stretch: mutual authentication with a PQC signature (ML-DSA) | `dtlsnet` |

---

## 8. Security summary

| Property | `pqcnet` | `dtlsnet` |
|----------|----------|-----------|
| Quantum-resistant key exchange | ML-KEM-768 (lattice-based, FIPS 203) | ML-KEM-768 in the DTLS 1.3 handshake |
| Quantum-resistant authentication | Not provided | ML-DSA certificates and signatures (FIPS 204), both directions |
| Confidentiality of the message | AES-256-GCM, ML-KEM secret as the key | AEAD record protection with keys derived from the ML-KEM secret |
| Integrity and authenticity of the message | GCM authentication tag, checked by the server | AEAD tag per record, plus `Finished` messages covering the whole handshake |
| Secret never sent over the network | Only the public key and the ciphertext are transmitted | Same |
| Fresh key per session | New key pair and new random IV on every run | New ML-KEM key pair on every handshake; new traffic keys |
| Impersonation by an active attacker | **Possible** | Prevented by certificate checks (see limitations below) |
| Replay of recorded messages | Not prevented by the protocol | Prevented by sequence numbers and a replay window |
| Lost or reordered packets | Not handled | Handled by DTLS |

## 9. Limitations (honest notes)

- **Test certificates.** The demo uses wolfSSL's public **test** certificates and keys. They are
  published, so they prove nothing about a real identity. A real deployment needs its own CA and a
  separate certificate and private key for every device.
- **One shared identity.** The server and the client use the same demo certificate and key. The
  protocol steps and the verification are real, but the two sides do not have different identities.
- **No date checking on the chip.** The bare-metal chip has no clock, so certificate validity dates
  are not checked (`NO_ASN_TIME`). A real device would need a trustworthy time source or another way
  to detect expired certificates. There is also no revocation checking.
- **No server name check.** The client checks that the server's certificate was signed by the
  trusted CA, but it does not compare the certificate's name with an expected server name. A
  production client would also pin or check the expected identity.
- **ML-KEM on its own.** The key exchange uses ML-KEM-768 alone. Many real deployments combine a
  post-quantum and a classical key exchange ("hybrid") so that security does not depend on a new
  algorithm alone.
- **The server is an example program.** wolfSSL's example server is meant for testing, not for
  production use.
- **Simulated speed.** The simulated chip runs at about 1 MHz without any hardware acceleration, so
  the ML-DSA operations are slow. A real microcontroller at tens or hundreds of MHz, with or without
  crypto acceleration, would be considerably faster.

---

## 10. Project files

| File | Purpose |
|------|---------|
| `firmware/pqc_client.c` | `pqcnet`: the MVP IoT client |
| `pqc_server.c` | Host server for `pqcnet` |
| `firmware/helloc.c` | Standalone on-device KEM + AES-GCM self-test |
| `firmware/user_settings.h`, `Makefile`, `wolf_stubs.c`, `main.c` | Bare-metal build and integration |
| `stretch/dtls/firmware/dtls_client.c` | `dtlsnet`: the DTLS 1.3 + ML-KEM + ML-DSA client |
| `stretch/dtls/firmware/user_settings_dtls.h` | wolfSSL feature switches for the DTLS build |
| `stretch/dtls/firmware/gen_mldsa_header.py`, `mldsa_certs.h` | Turns the certificates into C arrays embedded in the firmware |
| `stretch/dtls/certs/` | ML-DSA CA, server and client certificates and keys (public test files) |
| `scripts/build_variant.sh`, `make_bins.sh`, `demo.sh` | Build both firmware images and start the three demo terminals |
| `bin/pqc/`, `bin/dtls/` | Finished firmware images, build logs and host servers |
| `logs/pqc/`, `stretch/dtls/logs/` | Console logs, packet captures and screenshots |
| `README.md` | Setup and run instructions |

**Figure :** The directory tree
![Figure 1: Tree](../logs/docs/directory_tree.png)
![Figure 1: Tree](../logs/docs/directory_tree_dtls.png)
