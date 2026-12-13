/*
 * Stands in for Mbed TLS's include/mbedtls/mbedtls_config.h when this
 * directory comes before the Mbed TLS include directories (-I order), so
 * the Amiga build selects its config without -DMBEDTLS_CONFIG_FILE="..."
 * (quotes are awkward on the AmigaDOS command line).  ports/mbedtls must
 * also be on the include path.
 */
#include "config-amiga.h"
