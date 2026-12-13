/*
 * crypto-config-amitls.h - TF-PSA-Crypto configuration for amitls.library
 * built with AC, matching config-amitls.h.
 *
 * Platform functions amitls.library supplies (mbedtls_port/), since a
 * shared library has no C run-time library:
 *   calloc(), free()                 exec AllocVec() / FreeVec()
 *   memcmp(), strlen(), snprintf()   ... (atls_libc.c)
 *   mbedtls_platform_get_entropy()   MBEDTLS_PSA_DRIVER_GET_ENTROPY
 *   mbedtls_ms_time()                MBEDTLS_PLATFORM_MS_TIME_ALT
 *   time(), mbedtls_platform_gmtime_r()   certificate validity dates
 */
#ifndef PSA_CRYPTO_CONFIG_H
#define PSA_CRYPTO_CONFIG_H

/* Key exchange and signatures */
#define PSA_WANT_ALG_ECDH                       1
#define PSA_WANT_ALG_ECDSA                      1
#define PSA_WANT_ALG_RSA_PKCS1V15_SIGN          1
#define PSA_WANT_ALG_RSA_PSS                    1
#define PSA_WANT_ECC_MONTGOMERY_255             1
#define PSA_WANT_ECC_SECP_R1_256                1
#define PSA_WANT_ECC_SECP_R1_384                1
#define PSA_WANT_KEY_TYPE_ECC_PUBLIC_KEY        1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_BASIC    1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_IMPORT   1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_EXPORT   1
#define PSA_WANT_KEY_TYPE_ECC_KEY_PAIR_GENERATE 1
#define PSA_WANT_KEY_TYPE_RSA_PUBLIC_KEY        1
/* Mbed TLS 4 requires RSA key-pair support for ECDHE-RSA (client certs). */
#define PSA_WANT_KEY_TYPE_RSA_KEY_PAIR_BASIC    1
#define PSA_WANT_KEY_TYPE_RSA_KEY_PAIR_IMPORT   1

/* Record protection */
#define PSA_WANT_ALG_GCM                        1
#define PSA_WANT_ALG_CHACHA20_POLY1305          1
#define PSA_WANT_KEY_TYPE_AES                   1
#define PSA_WANT_KEY_TYPE_CHACHA20              1

/* Hashes and key derivation (TLS 1.2 PRF, TLS 1.3 HKDF) */
/*
 * SHA-1 only so the X.509 parser accepts the SHA-1-signed roots still in
 * the Mozilla bundle (DigiCert Global Root CA, ...): a root's own
 * signature is never checked, and the default verify profile and TLS
 * signature algorithms still reject SHA-1 signatures in a chain.
 */
#define PSA_WANT_ALG_SHA_1                      1
#define PSA_WANT_ALG_SHA_256                    1
#define PSA_WANT_ALG_SHA_384                    1
#define PSA_WANT_ALG_SHA_512                    1
#define PSA_WANT_ALG_HMAC                       1
#define PSA_WANT_ALG_TLS12_PRF                  1
#define PSA_WANT_ALG_HKDF_EXTRACT               1
#define PSA_WANT_ALG_HKDF_EXPAND                1
#define PSA_WANT_KEY_TYPE_HMAC                  1
#define PSA_WANT_KEY_TYPE_DERIVE                1

#define MBEDTLS_PSA_CRYPTO_C
#define MBEDTLS_CTR_DRBG_C
#define MBEDTLS_MD_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_PEM_PARSE_C

/* No /dev/urandom or getrandom(): the library supplies entropy. */
#define MBEDTLS_PSA_DRIVER_GET_ENTROPY

#define MBEDTLS_PLATFORM_C
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_MS_TIME_ALT
#define MBEDTLS_PLATFORM_GMTIME_R_ALT

/* 68000: tables in the code hunk, the NIST curve fast reductions. */
#define MBEDTLS_AES_ROM_TABLES
#define MBEDTLS_ECP_NIST_OPTIM

#endif /* PSA_CRYPTO_CONFIG_H */
