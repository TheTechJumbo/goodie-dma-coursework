#ifndef RNG_H
#define RNG_H

#include <stdint.h>

/* SplitMix64 traverses all 64-bit states with an odd increment. Starting
 * streams 2^48 apart keeps them at least that many draws apart as well. */
static inline uint64_t rng_seed(uint64_t seed, unsigned stream)
{
    return seed + ((uint64_t)stream << 48);
}

/* Discard a short tail before reducing modulo bound to avoid bias. */
static inline uint64_t rng_draw(uint64_t *state, uint64_t bound)
{
    uint64_t value;
    do {
        *state += UINT64_C(0x9e3779b97f4a7c15);
        value = *state;
        value = (value ^ (value >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
        value = (value ^ (value >> 27)) * UINT64_C(0x94d049bb133111eb);
        value ^= value >> 31;
    } while (value < -bound % bound);
    return value % bound;
}

#endif
