// Mersenne Twister MT19937 (Matsumoto and Nishimura, 1998): the generator behind the random module.
#include "vx.h"

namespace vx {

/** Fills the state from a key of any length, the way the authors describe it (init_by_array). */
void Twister::seed(const uint32_t* key, size_t len) {
    s[0] = 19650218u;
    for (uint32_t k = 1; k < N; k++) s[k] = 1812433253u * (s[k - 1] ^ s[k - 1] >> 30) + k;
    uint32_t a = 1;
    size_t j = 0;
    auto mixed = [&](uint32_t f) { return s[a] ^ (s[a - 1] ^ s[a - 1] >> 30) * f; };
    auto step = [&] { if (++a >= N) { s[0] = s[N - 1]; a = 1; } };
    for (size_t k = std::max<size_t>(N, len); k > 0; k--) {
        s[a] = mixed(1664525u) + (len ? key[j] : 0) + (uint32_t)j;
        step();
        if (++j >= len) j = 0;
    }
    for (uint32_t k = N - 1; k > 0; k--) {
        s[a] = mixed(1566083941u) - a;
        step();
    }
    s[0] = 0x80000000u;
    i = N;
}

void Twister::refill() {
    for (uint32_t k = 0; k < N; k++) {
        const uint32_t y = (s[k] & 0x80000000u) | (s[(k + 1) % N] & 0x7fffffffu);
        s[k] = s[(k + 397) % N] ^ y >> 1 ^ (y & 1 ? 0x9908b0dfu : 0u);
    }
    i = 0;
}

}  // namespace vx
