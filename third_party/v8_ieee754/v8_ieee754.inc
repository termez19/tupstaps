// expm1 and tanh of V8, adapted from deps/v8/src/base/ieee754.cc of node v26.15.0 (V8 14.6.202.34).
// Licenses: LICENSE.v8 and LICENSE.fdlibm in this folder. The notice of the original file:
//
// The following is adapted from fdlibm (http://www.netlib.org/fdlibm).
//
// ====================================================
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
//
// Developed at SunSoft, a Sun Microsystems, Inc. business.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
// ====================================================
//
// The original source code covered by the above license above has been
// modified significantly by Google Inc.
// Copyright 2016 the V8 project authors. All rights reserved.
//
// Changes for this project:
//   - only expm1 and tanh are taken, in namespace tt::v8_ieee754; the word macros are inline functions;
//   - the node binary for arm64 is compiled with floating point contraction on: `a * b + c` inside one
//     expression is one fused operation there. This project compiles with -ffp-contract=off, so every such
//     place is an explicit std::fma here, with the original expression in the comment next to it. With them
//     the results match Math.tanh of that node bit for bit (tests/golden/test_golden_libm.cpp); without them
//     3 of 20000 inputs differ.
// This file is included once, by src/core/jsmath.cpp. It needs <cmath>, <cstdint> and <cstring>.

namespace tt::v8_ieee754
{

namespace detail
{
    inline std::uint32_t highWord (double d) noexcept                      // GET_HIGH_WORD
    {
        std::uint64_t bits = 0;
        std::memcpy (&bits, &d, sizeof bits);
        return static_cast<std::uint32_t> (bits >> 32);
    }

    inline std::uint32_t lowWord (double d) noexcept                       // GET_LOW_WORD
    {
        std::uint64_t bits = 0;
        std::memcpy (&bits, &d, sizeof bits);
        return static_cast<std::uint32_t> (bits & 0xFFFFFFFFu);
    }

    inline double insertWords (std::uint32_t hi, std::uint32_t lo) noexcept   // INSERT_WORDS
    {
        const std::uint64_t bits = (static_cast<std::uint64_t> (hi) << 32) | lo;
        double d = 0.0;
        std::memcpy (&d, &bits, sizeof d);
        return d;
    }

    inline double setHighWord (double d, std::uint32_t hi) noexcept        // SET_HIGH_WORD
    {
        return insertWords (hi, lowWord (d));
    }
} // namespace detail

/* expm1(x)
 * Returns exp(x)-1, the exponential of x minus 1.
 * The method and the error analysis are described in the original file.
 */
inline double expm1 (double x) noexcept
{
    static const double
        one = 1.0,
        tiny = 1.0e-300,
        o_threshold = 7.09782712893383973096e+02, /* 0x40862E42, 0xFEFA39EF */
        ln2_hi = 6.93147180369123816490e-01,      /* 0x3FE62E42, 0xFEE00000 */
        ln2_lo = 1.90821492927058770002e-10,      /* 0x3DEA39EF, 0x35793C76 */
        invln2 = 1.44269504088896338700e+00,      /* 0x3FF71547, 0x652B82FE */
        /* Scaled Q's: Qn_here = 2**n * Qn_above, for R(2*z) where z = hxs =
           x*x/2: */
        Q1 = -3.33333333333331316428e-02, /* BFA11111 111110F4 */
        Q2 = 1.58730158725481460165e-03,  /* 3F5A01A0 19FE5585 */
        Q3 = -7.93650757867487942473e-05, /* BF14CE19 9EAADBB7 */
        Q4 = 4.00821782732936239552e-06,  /* 3ED0CFCA 86E65239 */
        Q5 = -2.01099218183624371326e-07; /* BE8AFDB7 6E09C32D */

    static volatile double huge = 1.0e+300;

    double y, hi, lo, c = 0.0, t, e, hxs, hfx, r1, twopk;
    std::int32_t k;
    std::uint32_t hx = detail::highWord (x);
    const std::uint32_t xsb = hx & 0x80000000u; /* sign bit of x */
    hx &= 0x7FFFFFFFu;                          /* high word of |x| */

    /* filter out huge and non-finite argument */
    if (hx >= 0x4043687Au)   /* if |x|>=56*ln2 */
    {
        if (hx >= 0x40862E42u) /* if |x|>=709.78... */
        {
            if (hx >= 0x7FF00000u)
            {
                const std::uint32_t low = detail::lowWord (x);
                if (((hx & 0xFFFFFu) | low) != 0)
                    return x + x; /* NaN */
                return (xsb == 0) ? x : -1.0; /* exp(+-inf)={inf,-1} */
            }
            if (x > o_threshold)
            {
                const double h = huge;
                return h * h; /* overflow */
            }
        }
        if (xsb != 0)            /* x < -56*ln2, return -1.0 with inexact */
        {
            if (x + tiny < 0.0)  /* raise inexact */
                return tiny - one; /* return -1 */
        }
    }

    /* argument reduction */
    if (hx > 0x3FD62E42u)     /* if  |x| > 0.5 ln2 */
    {
        if (hx < 0x3FF0A2B2u) /* and |x| < 1.5 ln2 */
        {
            if (xsb == 0)
            {
                hi = x - ln2_hi;
                lo = ln2_lo;
                k = 1;
            }
            else
            {
                hi = x + ln2_hi;
                lo = -ln2_lo;
                k = -1;
            }
        }
        else
        {
            k = static_cast<std::int32_t> (std::fma (invln2, x, (xsb == 0) ? 0.5 : -0.5));   // invln2 * x + (...)
            t = k;
            hi = std::fma (-t, ln2_hi, x); /* x - t * ln2_hi; t*ln2_hi is exact here */
            lo = t * ln2_lo;
        }
        x = hi - lo;
        c = (hi - x) - lo;
    }
    else if (hx < 0x3C900000u)   /* when |x|<2**-54, return x */
    {
        const double h = huge;
        t = h + x;               /* return x with inexact flags when x!=0 */
        return x - (t - (h + x));
    }
    else
    {
        k = 0;
    }

    /* x is now in primary range */
    hfx = 0.5 * x;
    hxs = x * hfx;
    // r1 = one + hxs * (Q1 + hxs * (Q2 + hxs * (Q3 + hxs * (Q4 + hxs * Q5))));
    r1 = std::fma (hxs, std::fma (hxs, std::fma (hxs, std::fma (hxs, std::fma (hxs, Q5, Q4), Q3), Q2), Q1), one);
    t = std::fma (-r1, hfx, 3.0);                          // t = 3.0 - r1 * hfx;
    e = hxs * ((r1 - t) / std::fma (-x, t, 6.0));          // e = hxs * ((r1 - t) / (6.0 - x * t));
    if (k == 0)
        return x - std::fma (x, e, -hxs);                  // return x - (x * e - hxs); /* c is 0 */

    twopk = detail::insertWords (static_cast<std::uint32_t> (0x3FF00000 + static_cast<std::int32_t> (static_cast<std::uint32_t> (k) << 20)),
                                 0); /* 2^k */
    e = std::fma (x, e - c, -c);                           // e = (x * (e - c) - c);
    e -= hxs;
    if (k == -1)
        return 0.5 * (x - e) - 0.5;                        // the product is exact, fused or not
    if (k == 1)
    {
        if (x < -0.25)
            return -2.0 * (e - (x + 0.5));
        return one + 2.0 * (x - e);                        // the product is exact, fused or not
    }
    if (k <= -2 || k > 56)   /* suffice to return exp(x)-1 */
    {
        y = one - (e - x);
        if (k == 1024)
            y = y * 2.0 * 8.98846567431158e+307;
        else
            y = y * twopk;
        return y - one;
    }
    t = one;
    if (k < 20)
    {
        t = detail::setHighWord (t, static_cast<std::uint32_t> (0x3FF00000 - (0x200000 >> k))); /* t=1-2^-k */
        y = t - (e - x);
        y = y * twopk;
    }
    else
    {
        t = detail::setHighWord (t, static_cast<std::uint32_t> ((0x3FF - k) << 20)); /* 2^-k */
        y = x - (e + t);
        y += one;
        y = y * twopk;
    }
    return y;
}

/* Tanh(x)
 * Return the Hyperbolic Tangent of x
 *
 * Method :
 *                                 x    -x
 *                                e  - e
 *  0. tanh(x) is defined to be -----------
 *                                 x    -x
 *                                e  + e
 *  1. reduce x to non-negative by tanh(-x) = -tanh(x).
 *  2.  0      <= x <  2**-28 : tanh(x) := x with inexact if x != 0
 *                                          -t
 *      2**-28 <= x <  1      : tanh(x) := -----; t = expm1(-2x)
 *                                         t + 2
 *                                               2
 *      1      <= x <  22     : tanh(x) := 1 - -----; t = expm1(2x)
 *                                             t + 2
 *      22     <= x <= INF    : tanh(x) := 1.
 *
 * Special cases:
 *      tanh(NaN) is NaN;
 *      only tanh(0)=0 is exact for finite argument.
 */
inline double tanh (double x) noexcept
{
    static const volatile double tiny = 1.0e-300;
    static const double one = 1.0, two = 2.0, huge = 1.0e300;
    double t, z;

    const std::int32_t jx = static_cast<std::int32_t> (detail::highWord (x));
    const std::int32_t ix = jx & 0x7FFFFFFF;

    /* x is INF or NaN */
    if (ix >= 0x7FF00000)
    {
        if (jx >= 0)
            return one / x + one; /* tanh(+-inf)=+-1 */
        return one / x - one;     /* tanh(NaN) = NaN */
    }

    /* |x| < 22 */
    if (ix < 0x40360000)            /* |x|<22 */
    {
        if (ix < 0x3E300000)        /* |x|<2**-28 */
        {
            if (huge + x > one)
                return x;           /* tanh(tiny) = tiny with inexact */
        }
        if (ix >= 0x3FF00000)       /* |x|>=1  */
        {
            t = expm1 (two * std::fabs (x));
            z = one - two / (t + two);
        }
        else
        {
            t = expm1 (-two * std::fabs (x));
            z = -t / (t + two);
        }
    }
    else                            /* |x| >= 22, return +-1 */
    {
        z = one - tiny;             /* raise inexact flag */
    }
    return (jx >= 0) ? z : -z;
}

} // namespace tt::v8_ieee754
