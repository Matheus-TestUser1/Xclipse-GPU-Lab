// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace npu_lab {
struct Shape { unsigned width, height, channels; bool half; };
inline int inputInteger(size_t i, unsigned seed) { return int((i * 13 + seed * 7) % 17) - 8; }
inline int weightInteger(unsigned o, unsigned y, unsigned x, unsigned c) {
    return int((o * 7 + y * 3 + x * 5 + c * 11) % 5) - 2;
}
inline float expected(const Shape& s, unsigned y, unsigned x, unsigned o, unsigned seed) {
    int sum = 16 * (int(o % 5) - 2);
    for (unsigned ky = 0; ky < 3; ++ky) for (unsigned kx = 0; kx < 3; ++kx) {
        int iy = int(y) + int(ky) - 1, ix = int(x) + int(kx) - 1;
        if (iy < 0 || ix < 0 || iy >= int(s.height) || ix >= int(s.width)) continue;
        for (unsigned c = 0; c < 3; ++c)
            sum += inputInteger((size_t(iy) * s.width + unsigned(ix)) * 3 + c, seed) * weightInteger(o, ky, kx, c);
    }
    return float(sum) / 128.0f;
}
inline uint16_t halfBits(float x) { _Float16 h = (_Float16)x; uint16_t u; std::memcpy(&u, &h, 2); return u; }
inline float halfValue(uint16_t u) { _Float16 h; std::memcpy(&h, &u, 2); return float(h); }
inline void store(void* p, size_t i, bool half, float x) {
    if (half) { uint16_t u = halfBits(x); std::memcpy(static_cast<uint8_t*>(p) + i * 2, &u, 2); }
    else std::memcpy(static_cast<uint8_t*>(p) + i * 4, &x, 4);
}
inline float load(const void* p, size_t i, bool half) {
    if (half) { uint16_t u; std::memcpy(&u, static_cast<const uint8_t*>(p) + i * 2, 2); return halfValue(u); }
    float x; std::memcpy(&x, static_cast<const uint8_t*>(p) + i * 4, 4); return x;
}
inline uint64_t hash(const void* p, size_t bytes) {
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < bytes; ++i) { h ^= static_cast<const uint8_t*>(p)[i]; h *= 1099511628211ull; }
    return h;
}
class Guarded {
    static constexpr unsigned GUARD = 16;
    static constexpr uint32_t MAGIC = 0xa5c3f17bu;
    std::vector<uint32_t> words;
    size_t bytes_;
public:
    explicit Guarded(size_t bytes): words(2 * GUARD + (bytes + 3) / 4, MAGIC), bytes_(bytes) {}
    void* data() { return words.data() + GUARD; }
    const void* data() const { return words.data() + GUARD; }
    size_t bytes() const { return bytes_; }
    bool guards() const {
        for (unsigned i = 0; i < GUARD; ++i)
            if (words[i] != MAGIC || words[words.size() - 1 - i] != MAGIC) return false;
        return true;
    }
    void poison(bool half) {
        if (half) { uint16_t u = 0x7e55; for (size_t i = 0; i < bytes_ / 2; ++i) std::memcpy(static_cast<uint8_t*>(data()) + i * 2, &u, 2); }
        else { uint32_t u = 0x7fc0dead; for (size_t i = 0; i < bytes_ / 4; ++i) std::memcpy(static_cast<uint8_t*>(data()) + i * 4, &u, 4); }
    }
};
struct Validation { size_t mismatches = 0, nonfinite = 0; float maxError = 0; bool guards = false, inputIntact = false;
    bool pass() const { return mismatches == 0 && nonfinite == 0 && guards && inputIntact; }
};
inline Validation validate(const Guarded& input, uint64_t inputHash, const Guarded& output,
                           const std::vector<float>& reference, bool half) {
    Validation v; v.guards = input.guards() && output.guards(); v.inputIntact = hash(input.data(), input.bytes()) == inputHash;
    const float tolerance = half ? 0.002f : 0.0001f;
    for (size_t i = 0; i < reference.size(); ++i) {
        float actual = load(output.data(), i, half);
        if (!std::isfinite(actual)) { ++v.nonfinite; ++v.mismatches; continue; }
        float error = std::fabs(actual - reference[i]); v.maxError = std::max(v.maxError, error);
        if (error > tolerance) ++v.mismatches;
    }
    return v;
}
}
