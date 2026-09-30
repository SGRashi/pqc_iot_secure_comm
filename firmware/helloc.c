#include <stdio.h>
#include <string.h>
#include <generated/csr.h>

#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/types.h>
#include <wolfssl/wolfcrypt/error-crypt.h>
#include <wolfssl/wolfcrypt/random.h>
#include <wolfssl/wolfcrypt/wc_mlkem.h>
#include <wolfssl/wolfcrypt/aes.h>

/* Fallback sizes for ML-KEM-768 (FIPS 203) in case a macro name differs */
#ifndef WC_ML_KEM_768_PUBLIC_KEY_SIZE
#define WC_ML_KEM_768_PUBLIC_KEY_SIZE   1184
#endif
#ifndef WC_ML_KEM_768_CIPHER_TEXT_SIZE
#define WC_ML_KEM_768_CIPHER_TEXT_SIZE  1088
#endif
#ifndef WC_ML_KEM_SS_SZ
#define WC_ML_KEM_SS_SZ                 32
#endif

/* Simulation-only RNG (xorshift32). NOT cryptographically secure.
 * Wired in through CUSTOM_RAND_GENERATE_BLOCK in user_settings.h. */
static unsigned int rng_state = 0x1234ABCDu;
void seed_rng(void)
{
    timer0_update_value_write(1);                     /* latch current count */
    rng_state ^= (unsigned int)timer0_value_read();
    if (rng_state == 0) rng_state = 1;
}
int my_rng_gen(unsigned char* output, unsigned int sz)
{
    unsigned int i;
    for (i = 0; i < sz; i++) {
        rng_state ^= rng_state << 13;
        rng_state ^= rng_state >> 17;
        rng_state ^= rng_state << 5;
        output[i] = (unsigned char)(rng_state & 0xFF);
    }
    return 0;
}

/* Keys are large; keep them off the small bare-metal stack. */
static WC_RNG   rng;
static MlKemKey server_key;
static MlKemKey client_key;
static byte     pub_key[WC_ML_KEM_768_PUBLIC_KEY_SIZE];
static byte     ciphertext[WC_ML_KEM_768_CIPHER_TEXT_SIZE];
static byte     client_ss[WC_ML_KEM_SS_SZ];
static byte     server_ss[WC_ML_KEM_SS_SZ];

static void print_hex(const char* label, const byte* d, unsigned int n)
{
    unsigned int i;
    printf("      %s: ", label);
    for (i = 0; i < n; i++)
        printf("%02x", d[i]);
    printf("\n");
}

/* Client encrypts with its shared secret, server decrypts with its own. */
static Aes     aes_c, aes_s;
static byte    iv[12];
static byte    tag[16];
static byte    enc[64];
static byte    dec[64];

static int secure_message_demo(const byte* c_key, const byte* s_key)
{
    static const byte msg[] = "Temp=27.5C,Humidity=61% (IoT sensor #7)";
    static const byte aad[] = "iot-node-7";
    int ret;

    printf("\n[MSG] AES-256-GCM secure message\n");

    ret = wc_InitRng(&rng);
    if (ret != 0) return ret;
    ret = wc_RNG_GenerateBlock(&rng, iv, sizeof(iv));
    if (ret != 0) return ret;

    /* client: encrypt */
    wc_AesInit(&aes_c, NULL, INVALID_DEVID);
    ret = wc_AesGcmSetKey(&aes_c, c_key, 32);
    if (ret != 0) return ret;
    ret = wc_AesGcmEncrypt(&aes_c, enc, msg, sizeof(msg), iv, sizeof(iv),
                           tag, sizeof(tag), aad, sizeof(aad) - 1);
    if (ret != 0) { printf("      Encrypt failed: %d\n", ret); return ret; }

    printf("      Plaintext : %s\n", (const char*)msg);
    print_hex("IV        ", iv, sizeof(iv));
    print_hex("Ciphertext", enc, sizeof(msg));
    print_hex("Auth tag  ", tag, sizeof(tag));

    /* server: decrypt + verify tag */
    wc_AesInit(&aes_s, NULL, INVALID_DEVID);
    ret = wc_AesGcmSetKey(&aes_s, s_key, 32);
    if (ret != 0) return ret;
    ret = wc_AesGcmDecrypt(&aes_s, dec, enc, sizeof(msg), iv, sizeof(iv),
                           tag, sizeof(tag), aad, sizeof(aad) - 1);
    if (ret != 0) { printf("      Decrypt/auth FAILED: %d\n", ret); return ret; }

    printf("      Decrypted : %s\n", (const char*)dec);
    if (memcmp(msg, dec, sizeof(msg)) == 0)
        printf("[MSG] SUCCESS: message decrypted and authenticated\n");

    wc_AesFree(&aes_c);
    wc_AesFree(&aes_s);
    wc_FreeRng(&rng);
    return 0;
}
void helloc(void);
void helloc(void)
{
    int ret;
    seed_rng();

    printf("\n=== [PQC IoT Secure Communication Demo] ===\n\n");

    memset(client_ss, 0, sizeof(client_ss));
    memset(server_ss, 0, sizeof(server_ss));

    ret = wc_InitRng(&rng);
    if (ret != 0) { printf("wc_InitRng failed: %d\n", ret); return; }

    ret = wc_MlKemKey_Init(&server_key, WC_ML_KEM_768, NULL, INVALID_DEVID);
    if (ret != 0) { printf("Server key init failed: %d\n", ret); return; }

    ret = wc_MlKemKey_Init(&client_key, WC_ML_KEM_768, NULL, INVALID_DEVID);
    if (ret != 0) { printf("Client key init failed: %d\n", ret); return; }

    /* [1/4] Server generates keypair and exports the public key */
    printf("[1/4] Generating ML-KEM-768 Keys...\n");
    ret = wc_MlKemKey_MakeKey(&server_key, &rng);
    if (ret != 0) { printf("MakeKey failed: %d\n", ret); return; }

    ret = wc_MlKemKey_EncodePublicKey(&server_key, pub_key, sizeof(pub_key));
    if (ret != 0) { printf("EncodePublicKey failed: %d\n", ret); return; }
    printf("      -> Public Key: %u bytes\n", (unsigned)sizeof(pub_key));

    /* [2/4] Client imports the public key and encapsulates */
    printf("[2/4] Encapsulating Shared Secret...\n");
    ret = wc_MlKemKey_DecodePublicKey(&client_key, pub_key, sizeof(pub_key));
    if (ret != 0) { printf("DecodePublicKey failed: %d\n", ret); return; }

    ret = wc_MlKemKey_Encapsulate(&client_key, ciphertext, client_ss, &rng);
    if (ret != 0) { printf("Encapsulate failed: %d\n", ret); return; }
    printf("      -> Ciphertext: %u bytes\n", (unsigned)sizeof(ciphertext));

    /* [3/4] Server decapsulates */
    printf("[3/4] Decapsulating Shared Secret...\n");
    ret = wc_MlKemKey_Decapsulate(&server_key, server_ss, ciphertext,
                                  sizeof(ciphertext));
    if (ret != 0) { printf("Decapsulate failed: %d\n", ret); return; }

    print_hex("Client SS", client_ss, sizeof(client_ss));
    print_hex("Server SS", server_ss, sizeof(server_ss));

    /* [4/4] Compare */
    if (memcmp(client_ss, server_ss, WC_ML_KEM_SS_SZ) == 0) {
        printf("[4/4] SUCCESS: PQC Shared Secrets Match!\n");
        wc_FreeRng(&rng);                       /* free before re-init inside the demo */
        secure_message_demo(client_ss, server_ss);
    } else {
        printf("[4/4] ERROR: Mismatch!\n");
        wc_FreeRng(&rng);
    }

    wc_MlKemKey_Free(&server_key);
    wc_MlKemKey_Free(&client_key);
    printf("\n===========================================\n");
}
