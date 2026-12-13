/*
 * config-amitls.h - Mbed TLS (TLS layer) configuration for amitls.library
 * built with AC: a TLS 1.2 + 1.3 client for real HTTPS servers.
 *
 * Key exchange: ECDHE (X25519, P-256, P-384) with ECDSA or RSA
 * certificates.  Ciphers: AES-GCM and ChaCha20-Poly1305 (AEAD only).
 * Certificates: X.509 chains checked against a PEM CA bundle, with the
 * host name (SNI and subjectAltName).
 *
 * Not built: the server side, renegotiation, DTLS, CBC suites, PSK and
 * session tickets, MBEDTLS_NET_C (amitls drives bsdsocket.library through
 * mbedtls_ssl_set_bio()), file I/O.
 *
 * Use with crypto-config-amitls.h.
 */
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_PROTO_TLS1_3

#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_EPHEMERAL_ENABLED
/* Some middleboxes drop TLS 1.3 without the compatibility-mode records. */
#define MBEDTLS_SSL_TLS1_3_COMPATIBILITY_MODE

#define MBEDTLS_SSL_SERVER_NAME_INDICATION
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_ALPN
/* TlsGetPeerCert() reports the server certificate after the handshake. */
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE

#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_RSASSA_PSS_SUPPORT

/*
 * Servers may send full 16K records, so the input buffer must hold one.
 * What we send is small (HTTP requests), so the output buffer is 4K.
 */
#define MBEDTLS_SSL_IN_CONTENT_LEN              16384
#define MBEDTLS_SSL_OUT_CONTENT_LEN             4096
