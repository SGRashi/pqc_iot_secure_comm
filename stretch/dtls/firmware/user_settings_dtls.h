/* user_settings_dtls.h
 *
 * Extra wolfSSL settings for the DTLS 1.3 firmware build ("make DTLS=1").
 * Included from user_settings.h when PQC_DTLS is defined. It turns the crypto-only
 * MVP configuration into a DTLS 1.3 client with ML-KEM-768 key exchange and
 * ML-DSA authentication. Options follow wolfSSL's examples/configs/user_settings_dtls13.h
 * and user_settings_pq.h.
 */
#ifndef USER_SETTINGS_DTLS_H
#define USER_SETTINGS_DTLS_H

/* the MVP settings are crypto-only; DTLS needs the protocol layer */
#undef  WOLFCRYPT_ONLY
#undef  NO_SIG_WRAPPER

/* platform: bare metal, our own network I/O callbacks, our own tick source */
#define WOLFSSL_USER_IO
#define WOLFSSL_IGNORE_FILE_WARN
#define NO_WOLFSSL_SERVER           /* the firmware is a client only */
#define NO_SESSION_CACHE
#define USER_TICKS                  /* we provide LowResTimer() in wolf_stubs.c */

/* protocol: DTLS 1.3 only */
#define WOLFSSL_TLS13
#define WOLFSSL_DTLS
#define WOLFSSL_DTLS13
#define WOLFSSL_NO_TLS12
#define HAVE_TLS_EXTENSIONS
#define HAVE_SUPPORTED_CURVES
#define HAVE_HKDF
#define NO_DES3
#define NO_RC4
#define NO_MD4
#define NO_DSA
#define NO_PSK

/* post-quantum: ML-KEM (already enabled in user_settings.h) and ML-DSA */
#define WOLFSSL_HAVE_MLDSA

/* big-number math and ECC, as in wolfSSL's example configs */
#define WOLFSSL_SP_MATH_ALL
#define HAVE_ECC
#define ECC_USER_CURVES
#define HAVE_ECC256
#define ECC_SHAMIR
#define TFM_TIMING_RESISTANT
#define ECC_TIMING_RESISTANT

/* hashes and certificate parsing */
#define WOLFSSL_SHA384
#define WOLFSSL_SHA512
#define WOLFSSL_ASN_TEMPLATE

/* no clock on bare metal; keep big ML-DSA buffers off the stack; drop legacy ciphers */
#define NO_ASN_TIME
#ifndef WOLFSSL_SMALL_STACK
#define WOLFSSL_SMALL_STACK
#endif
#define NO_DES3
#define NO_RC4
#define NO_MD4
#define NO_DSA
#define NO_PSK
#define WOLFSSL_DTLS_MTU           /* enables wolfSSL_dtls_set_mtu() */

#define WOLFSSL_USE_ALIGN

/* fast AES-GCM: bit-serial GCM_SMALL costs ~7 ms per byte on the 1 MHz core */
#undef  GCM_SMALL
#define GCM_TABLE_4BIT

#endif /* USER_SETTINGS_DTLS_H */
