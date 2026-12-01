#ifndef SECURITY_H
#define SECURITY_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* Pure-C FIPS 180-4 SHA-256 + salted key-stretched password hashing (10,000 rounds). */
void sha256_hash(const uint8_t *data, size_t len, uint8_t out_digest[32]);
void sec_hash_password(const char *password, char *out_stored, size_t out_sz);
bool sec_verify_password(const char *password, const char *stored_hash);

#endif /* SECURITY_H */

