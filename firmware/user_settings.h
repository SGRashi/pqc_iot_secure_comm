#ifndef USER_SETTINGS_H
#define USER_SETTINGS_H

/* ---- platform: bare-metal RISC-V, no OS, no sockets, no files ---- */
#define WOLFCRYPT_ONLY
#define SINGLE_THREADED
#define WOLFSSL_NO_SOCK
#define NO_FILESYSTEM
#define NO_WRITEV
#define NO_DEV_RANDOM
#define NO_ASN_TIME
#define NO_SIG_WRAPPER
#define WOLFSSL_SMALL_STACK

/* ---- post-quantum KEM: ML-KEM (Kyber) ---- */
#define WOLFSSL_EXPERIMENTAL_SETTINGS
#define WOLFSSL_HAVE_MLKEM
#define WOLFSSL_WC_MLKEM
#define WOLFSSL_SHA3
#define WOLFSSL_SHAKE128
#define WOLFSSL_SHAKE256

/* ---- symmetric crypto for the encrypted payload ---- */
#define HAVE_AESGCM
#define WOLFSSL_SHA256
#define GCM_SMALL
#define NO_INLINE

/* ---- RNG: use our own generator (defined in helloc.c) ---- */
#define WC_NO_HASHDRBG
#define CUSTOM_RAND_GENERATE_BLOCK  my_rng_gen
extern int my_rng_gen(unsigned char* output, unsigned int sz);

/* ---- remove unused algorithms to save code size ---- */
#define NO_RSA
#define NO_DH
#define NO_DSA
#define NO_RC4
#define NO_MD5
#define NO_SHA
#define NO_PSK
#define NO_PWDBASED
#define NO_OLD_TLS

#endif /* USER_SETTINGS_H */
