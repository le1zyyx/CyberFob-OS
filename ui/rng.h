/* Cryptographic randomness: the hardware TRNG on the board, a seeded xorshift in the simulator. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void rng_fill(void *buf, size_t n);
uint32_t rng_u32(void);
/* A readable password of 4..24: no look-alikes, at least one of each kind asked for; nothing asked: letters. */
void rng_password(char *out, int len, bool letters, bool digits, bool symbols);
/* A PIN of 4..8 digits, uniformly distributed, no leading-zero surprises. */
void rng_pin(char *out, int len);
