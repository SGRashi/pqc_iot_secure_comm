#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <generated/csr.h>
#include <libliteeth/udp.h>

#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/types.h>
#include <wolfssl/wolfcrypt/error-crypt.h>
#include <wolfssl/wolfcrypt/random.h>
#include <wolfssl/wolfcrypt/wc_mlkem.h>
#include <wolfssl/wolfcrypt/aes.h>

#ifndef WC_ML_KEM_768_PUBLIC_KEY_SIZE
#define WC_ML_KEM_768_PUBLIC_KEY_SIZE   1184
#endif
#ifndef WC_ML_KEM_768_CIPHER_TEXT_SIZE
#define WC_ML_KEM_768_CIPHER_TEXT_SIZE  1088
#endif
#ifndef WC_ML_KEM_SS_SZ
#define WC_ML_KEM_SS_SZ                 32
#endif

extern void seed_rng(void);

#define IP4(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
#define CLIENT_IP     IP4(192,168,1,50)
#define SERVER_IP     IP4(192,168,1,100)
#define CLIENT_PORT   6000
#define SERVER_PORT   5000

#define HDR      5
#define T_HELLO  1
#define T_CT     2
#define T_DATA   3
#define T_ACK    4

#define TIMEOUT_TICKS 30000000u   /* ~30 s at 1 MHz sys_clk */

static WC_RNG   rng;
static MlKemKey key;
static Aes      aes;
static byte     pub_key[WC_ML_KEM_768_PUBLIC_KEY_SIZE];
static byte     ss[WC_ML_KEM_SS_SZ];
static byte     iv[12];
static byte     tag[16];
static byte     ctbuf[64];
static byte     data_payload[12 + 16 + 64];

/* receive state, filled by the UDP callback */
static volatile int      rx_type;
static volatile uint32_t rx_len;
static byte              rx_buf[1200];

static void rx_cb(uint32_t src_ip, uint16_t src_port, uint16_t dst_port,
                  void *data, uint32_t length)
{
    const byte *p = (const byte *)data;
    (void)src_ip; (void)src_port;
    if (dst_port != CLIENT_PORT || length < HDR || (length - HDR) > sizeof(rx_buf))
        return;
    if (memcmp(p, "PQC1", 4) != 0)
        return;
    memcpy(rx_buf, p + HDR, length - HDR);
    rx_len  = length - HDR;
    rx_type = p[4];
}

static uint32_t ticks_now(void)
{
    timer0_update_value_write(1);
    return timer0_value_read();          /* down counter started in main() */
}

static int wait_for(int type)
{
    uint32_t start = ticks_now();
    while (rx_type != type) {
        udp_service();
        if ((uint32_t)(start - ticks_now()) > TIMEOUT_TICKS)
            return -1;
    }
    return 0;
}

static void send_packet(int type, const byte *payload, uint32_t len)
{
    byte *tx = (byte *)udp_get_tx_buffer();
    memcpy(tx, "PQC1", 4);
    tx[4] = (byte)type;
    memcpy(tx + HDR, payload, len);
    udp_send(CLIENT_PORT, SERVER_PORT, HDR + len);
}

static void hex(const char *label, const byte *d, unsigned n, unsigned max)
{
    unsigned i;
    printf("      %s (%u bytes): ", label, n);
    for (i = 0; i < n && i < max; i++) printf("%02x", d[i]);
    if (n > max) printf("...");
    printf("\n");
}

void pqc_client(void)
{
    static const byte mac[6] = {0x10, 0xe2, 0xd5, 0x00, 0x00, 0x01};
    static const byte aad[]  = "iot-node-7";
    static const char msg[]  = "My Password is 1234567";
    uint32_t msglen = (uint32_t)(sizeof(msg) - 1);
    int ret, i;

    seed_rng();
    printf("\n=== [PQC IoT Client: ML-KEM-768 + AES-256-GCM over UDP] ===\n");

    if (wc_InitRng(&rng) != 0) { printf("RNG init failed\n"); return; }
    if (wc_MlKemKey_Init(&key, WC_ML_KEM_768, NULL, INVALID_DEVID) != 0) {
        printf("Key init failed\n"); wc_FreeRng(&rng); return;
    }

    /* network up */
    printf("[net] local %d.%d.%d.%d:%d -> server 192.168.1.100:%d\n",
           192, 168, 1, 50, CLIENT_PORT, SERVER_PORT);
    eth_init();
    udp_start(mac, CLIENT_IP);
    for (i = 0; i < 5; i++)
        if (udp_arp_resolve(SERVER_IP)) break;
    if (i == 5) { printf("[net] ARP resolve failed (is tap0 up and the server running?)\n"); goto done; }
    udp_set_callback(rx_cb);
    printf("[net] server MAC resolved\n");

    /* [1] client key pair -> HELLO */
    printf("[1/4] Generating ML-KEM-768 key pair...\n");
    ret = wc_MlKemKey_MakeKey(&key, &rng);
    if (ret != 0) { printf("MakeKey failed: %d\n", ret); goto done; }
    ret = wc_MlKemKey_EncodePublicKey(&key, pub_key, sizeof(pub_key));
    if (ret != 0) { printf("EncodePublicKey failed: %d\n", ret); goto done; }

    rx_type = 0;
    send_packet(T_HELLO, pub_key, sizeof(pub_key));
    printf("[net] -> HELLO sent (algorithm: ML-KEM-768, FIPS 203)\n");
    hex("public key", pub_key, sizeof(pub_key), 32);

    /* [2] wait for ciphertext */
    printf("[2/4] Waiting for server ciphertext...\n");
    if (wait_for(T_CT) != 0) { printf("Timeout waiting for CT\n"); goto done; }
    if (rx_len != WC_ML_KEM_768_CIPHER_TEXT_SIZE) {
        printf("Bad CT length: %u\n", (unsigned)rx_len); goto done;
    }
    printf("[net] <- CT received\n");
    hex("ciphertext", rx_buf, (unsigned)rx_len, 32);

    /* [3] decapsulate */
    printf("[3/4] Decapsulating shared secret...\n");
    ret = wc_MlKemKey_Decapsulate(&key, ss, rx_buf, WC_ML_KEM_768_CIPHER_TEXT_SIZE);
    if (ret != 0) { printf("Decapsulate failed: %d\n", ret); goto done; }
    hex("shared secret", ss, sizeof(ss), 32);

    /* [4] encrypt and send */
    printf("[4/4] Encrypting message with AES-256-GCM...\n");
    if (wc_RNG_GenerateBlock(&rng, iv, sizeof(iv)) != 0) goto done;
    if (wc_AesInit(&aes, NULL, INVALID_DEVID) != 0) goto done;
    ret = wc_AesGcmSetKey(&aes, ss, sizeof(ss));
    if (ret == 0)
        ret = wc_AesGcmEncrypt(&aes, ctbuf, (const byte *)msg, msglen,
                               iv, sizeof(iv), tag, sizeof(tag),
                               aad, sizeof(aad) - 1);
    wc_AesFree(&aes);
    if (ret != 0) { printf("Encrypt failed: %d\n", ret); goto done; }

    memcpy(data_payload, iv, 12);
    memcpy(data_payload + 12, tag, 16);
    memcpy(data_payload + 28, ctbuf, msglen);

    printf("      plaintext: %s\n", msg);
    hex("ciphertext", ctbuf, msglen, 32);
    rx_type = 0;
    send_packet(T_DATA, data_payload, 28 + msglen);
    printf("[net] -> DATA sent\n");

    if (wait_for(T_ACK) != 0) { printf("Timeout waiting for ACK\n"); goto done; }
    if (rx_len == 10 && memcmp(rx_buf, "DECRYPT_OK", 10) == 0)
        printf("[net] <- ACK: server decrypted and authenticated the message\n"
               "SUCCESS: PQC key exchange + encrypted message complete\n");
    else
        printf("Unexpected ACK\n");

done:
    udp_set_callback(NULL);
    wc_MlKemKey_Free(&key);
    wc_FreeRng(&rng);
    printf("===========================================================\n");
}
