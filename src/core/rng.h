#pragma once

// mulberry32, literally proto/dsp.js:21-29 (function rng(seed)). Every draw order must match the JS.

#include <cstdint>

#include "core/jsmath.h"

namespace tt
{

class Rng
{
public:
    Rng() = default;
    explicit Rng (uint32_t seed) noexcept : a_ (seed) {}

    // let a = seed >>> 0; ... returns ((t ^ (t >>> 14)) >>> 0) / 4294967296   (dsp.js:22-28)
    double operator()() noexcept
    {
        a_ = a_ + 0x6D2B79F5u;                                       // a = (a + 0x6D2B79F5) | 0
        uint32_t t = static_cast<uint32_t> (imul (a_ ^ (a_ >> 15), 1u | a_));
        t = static_cast<uint32_t> (static_cast<uint32_t> (t + static_cast<uint32_t> (imul (t ^ (t >> 7), 61u | t))) ^ t);
        return static_cast<double> (t ^ (t >> 14)) / 4294967296.0;
    }

    uint32_t state() const noexcept { return a_; }
    void setState (uint32_t s) noexcept { a_ = s; }

private:
    uint32_t a_ = 0;
};

} // namespace tt
