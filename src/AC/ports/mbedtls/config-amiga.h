/*
 * config-amiga.h - Mbed TLS (TLS layer) configuration for AmigaOS built
 * with AC.  Lightweight: TLS 1.2 with pre-shared keys and AES-CCM, as
 * mbedtls/configs/config-ccm-psk-tls1_2.h, without MBEDTLS_NET_C (that
 * module needs BSD sockets as Unix or Windows provide them; an Amiga
 * bsdsocket.library transport is supplied by the application through
 * mbedtls_ssl_set_bio()).
 *
 * Use with:
 *   -DMBEDTLS_CONFIG_FILE="config-amiga.h"
 *   -DTF_PSA_CRYPTO_CONFIG_FILE="crypto-config-amiga.h"
 */
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_SRV_C
#define MBEDTLS_SSL_TLS_C

#define MBEDTLS_KEY_EXCHANGE_PSK_ENABLED
#define MBEDTLS_SSL_PROTO_TLS1_2

#define MBEDTLS_SSL_CIPHERSUITES                        \
    MBEDTLS_TLS_PSK_WITH_AES_256_CCM_8,             \
    MBEDTLS_TLS_PSK_WITH_AES_128_CCM_8

/* Small records: memory is precious on a stock Amiga. */
#define MBEDTLS_SSL_IN_CONTENT_LEN              1024
#define MBEDTLS_SSL_OUT_CONTENT_LEN             1024

#define MBEDTLS_PSK_MAX_LEN    16
