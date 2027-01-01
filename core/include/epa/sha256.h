#ifndef EPA_SHA256_H
#define EPA_SHA256_H

#include <stddef.h>

#define EPA_SHA256_HEX_SIZE 65

/* SHA-256 (FIPS 180-4) of a buffer, as a lowercase hex string. */
void epa_sha256_hex(const void *data, size_t size, char hex[EPA_SHA256_HEX_SIZE]);

#endif
