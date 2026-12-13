/*
 * crypto-config-amiga.h - TF-PSA-Crypto configuration for AmigaOS built
 * with AC, matching config-amiga.h: AES-CCM, SHA-256, the TLS 1.2 PRF and
 * PSK-to-master-secret, CTR_DRBG.
 *
 * Platform hooks the application (or amiga_platform.c) provides:
 *   mbedtls_platform_get_entropy()  - MBEDTLS_PSA_DRIVER_GET_ENTROPY
 *   mbedtls_ms_time()               - MBEDTLS_PLATFORM_MS_TIME_ALT
 */
#ifndef PSA_CRYPTO_CONFIG_H
#define PSA_CRYPTO_CONFIG_H

#define PSA_WANT_ALG_CCM                        1
#define PSA_WANT_ALG_SHA_256                    1
#define PSA_WANT_ALG_TLS12_PRF                  1
#define PSA_WANT_ALG_TLS12_PSK_TO_MS            1
#define PSA_WANT_KEY_TYPE_AES                   1

#define MBEDTLS_PSA_CRYPTO_C
#define MBEDTLS_CTR_DRBG_C

/* No /dev/urandom or getrandom(): the platform supplies entropy. */
#define MBEDTLS_PSA_DRIVER_GET_ENTROPY

#define MBEDTLS_PLATFORM_C
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_PLATFORM_MS_TIME_ALT

/* Tables in ROM (code) rather than built in RAM at start-up. */
#define MBEDTLS_AES_ROM_TABLES

/* The *_self_test() functions, run by scripts/mbedtls_selftest.py. */
#define MBEDTLS_SELF_TEST

#endif /* PSA_CRYPTO_CONFIG_H */
