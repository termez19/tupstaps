#pragma once

// JS number semantics for the literal port of the reference code (ref/js/, proto/dsp.js).
// Transcendentals go through tt::jsm so there is one switch point if a different libm is ever needed.

#include <cmath>
#include <cstdint>
#include <limits>
#include <span>

namespace tt
{

// Math.round: floor(x + 0.5) without the rounding error of x + 0.5 (0.49999999999999994 gives 0, as in JS).
// std::round differs on negative halves (round(-2.5) = -3, Math.round(-2.5) = -2). -0 is kept for x in [-0.5, -0].
inline double jsRound (double x) noexcept
{
    if (! std::isfinite (x))
        return x;

    double r = std::floor (x);
    if (x - r >= 0.5)
        r += 1.0;
    if (r == 0.0 && std::signbit (x))
        return -0.0;
    return r;
}

// Math.max / Math.min of two numbers: NaN if either is NaN, and +0 is greater than -0.
inline double jsMax (double a, double b) noexcept
{
    if (a != a || b != b)
        return std::numeric_limits<double>::quiet_NaN();
    if (a == 0.0 && b == 0.0)
        return std::signbit (a) ? b : a;
    return a > b ? a : b;
}

inline double jsMin (double a, double b) noexcept
{
    if (a != a || b != b)
        return std::numeric_limits<double>::quiet_NaN();
    if (a == 0.0 && b == 0.0)
        return std::signbit (a) ? a : b;
    return a < b ? a : b;
}

// Math.imul: 32-bit wrapping multiply, signed result.
inline int32_t imul (uint32_t a, uint32_t b) noexcept
{
    return static_cast<int32_t> (a * b);
}

// x >>> 0: ToUint32, wraps modulo 2^32 after truncation.
inline uint32_t toU32 (double x) noexcept
{
    if (! std::isfinite (x))
        return 0;

    const double t = std::trunc (x);
    const double m = std::fmod (t, 4294967296.0);
    return static_cast<uint32_t> (m < 0.0 ? m + 4294967296.0 : m);
}

// x | 0: ToInt32.
inline int32_t toI32 (double x) noexcept
{
    return static_cast<int32_t> (toU32 (x));
}

// Float32Array store: round to the nearest float.
inline float f32 (double x) noexcept
{
    return static_cast<float> (x);
}

namespace jsm
{
    inline double sin (double x) noexcept   { return std::sin (x); }
    inline double cos (double x) noexcept   { return std::cos (x); }
    inline double tan (double x) noexcept   { return std::tan (x); }
    inline double exp (double x) noexcept   { return std::exp (x); }
    inline double log (double x) noexcept   { return std::log (x); }
    inline double log1p (double x) noexcept { return std::log1p (x); }
    inline double log2 (double x) noexcept  { return std::log2 (x); }
    inline double log10 (double x) noexcept { return std::log10 (x); }
    inline double pow (double x, double y) noexcept { return std::pow (x, y); }
    // Math.tanh: the system tanh is up to 2 ulp away from V8, so this one is the port of V8's own
    // (third_party/v8_ieee754, defined in jsmath.cpp). It matches bit for bit.
    double tanh (double x) noexcept;
    inline double sqrt (double x) noexcept  { return std::sqrt (x); }

    // Math.hypot(...values) as V8 computes it: take |v|, find the max, divide each by the max,
    // add the squares in order with Kahan compensation, return sqrt(sum) * max. 0 when max is 0.
    // (Infinity and NaN handling of the spec is not needed by the port: inputs are finite.)
    inline double hypot (std::span<const double> values) noexcept
    {
        double max = 0.0;
        for (const double v : values)
        {
            const double a = std::fabs (v);
            if (a > max)
                max = a;
        }
        if (max == 0.0)
            return 0.0;

        double sum = 0.0;
        double compensation = 0.0;
        for (const double v : values)
        {
            const double n = std::fabs (v) / max;
            const double summand = n * n - compensation;
            const double preliminary = sum + summand;
            compensation = (preliminary - sum) - summand;
            sum = preliminary;
        }
        return std::sqrt (sum) * max;
    }

    // Math.hypot(a, b): the same algorithm for two values.
    inline double hypot (double a, double b) noexcept
    {
        const double v[2] { a, b };
        return hypot (std::span<const double> (v));
    }
} // namespace jsm

} // namespace tt
