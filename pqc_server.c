/* pqc_server.c - host server: ML-KEM-768 key exchange + AES-256-GCM over UDP */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#include <wolfssl/options.h>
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

#define PORT     5000
#define HDR      5
#define T_HELLO  1
#define T_CT     2
#define T_DATA   3
#define T_ACK    4

static void hex(const char *label, const byte *d, int n, int max)
{
    int i;
    printf("    %s (%d bytes): ", label, n);
    for (i = 0; i < n && i < max; i++) printf("%02x", d[i]);
    if (n > max) printf("...");
    printf("\n");
}

int main(void)
{
    static byte rx[2048], tx[2048], pt[512];
    static const byte aad[] = "iot-node-7";
    byte ss[WC_ML_KEM_SS_SZ];
    int have_ss = 0, sock, ret;
    WC_RNG rng;
    MlKemKey key;
    Aes aes;
    struct sockaddr_in addr, peer;
    socklen_t plen;

    wc_InitRng(&rng);

    sock = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind"); return 1;
    }
    printf("[server] listening on UDP %d (ML-KEM-768 + AES-256-GCM)\n", PORT);
    fflush(stdout);

    for (;;) {
        int n, type;
        plen = sizeof(peer);
        n = (int)recvfrom(sock, rx, sizeof(rx), 0, (struct sockaddr *)&peer, &plen);
        if (n < HDR || memcmp(rx, "PQC1", 4) != 0) continue;
        type = rx[4];

        if (type == T_HELLO && n == HDR + WC_ML_KEM_768_PUBLIC_KEY_SIZE) {
            printf("\n[server] <- HELLO from %s:%d\n", inet_ntoa(peer.sin_addr),
                   ntohs(peer.sin_port));
            printf("    algorithm: ML-KEM-768 (FIPS 203)\n");
            hex("client public key", rx + HDR, n - HDR, 32);

            if (wc_MlKemKey_Init(&key, WC_ML_KEM_768, NULL, INVALID_DEVID) != 0) continue;
            ret = wc_MlKemKey_DecodePublicKey(&key, rx + HDR, WC_ML_KEM_768_PUBLIC_KEY_SIZE);
            if (ret == 0)
                ret = wc_MlKemKey_Encapsulate(&key, tx + HDR, ss, &rng);
            wc_MlKemKey_Free(&key);
            if (ret != 0) { printf("    ML-KEM error %d\n", ret); continue; }

            memcpy(tx, "PQC1", 4); tx[4] = T_CT;
            sendto(sock, tx, HDR + WC_ML_KEM_768_CIPHER_TEXT_SIZE, 0,
                   (struct sockaddr *)&peer, plen);
            have_ss = 1;
            printf("[server] -> CT sent\n");
            hex("ciphertext", tx + HDR, WC_ML_KEM_768_CIPHER_TEXT_SIZE, 32);
            hex("shared secret", ss, WC_ML_KEM_SS_SZ, 32);
        }
        else if (type == T_DATA && have_ss && n > HDR + 28) {
            const byte *iv = rx + HDR, *tag = rx + HDR + 12, *ct = rx + HDR + 28;
            int ctlen = n - HDR - 28;
            printf("\n[server] <- DATA (%d bytes encrypted)\n", ctlen);
            hex("IV", iv, 12, 12);
            hex("tag", tag, 16, 16);
            hex("ciphertext", ct, ctlen, 32);

            wc_AesInit(&aes, NULL, INVALID_DEVID);
            wc_AesGcmSetKey(&aes, ss, WC_ML_KEM_SS_SZ);
            ret = wc_AesGcmDecrypt(&aes, pt, ct, ctlen, iv, 12, tag, 16,
                                   aad, sizeof(aad) - 1);
            wc_AesFree(&aes);
            if (ret != 0) { printf("    DECRYPT/AUTH FAILED: %d\n", ret); continue; }
            pt[ctlen] = 0;
            printf("    decrypted + authenticated: \"%s\"\n", (char *)pt);

            memcpy(tx, "PQC1", 4); tx[4] = T_ACK;
            memcpy(tx + HDR, "DECRYPT_OK", 10);
            sendto(sock, tx, HDR + 10, 0, (struct sockaddr *)&peer, plen);
            printf("[server] -> ACK sent\n");
        }
        fflush(stdout);
    }
}
