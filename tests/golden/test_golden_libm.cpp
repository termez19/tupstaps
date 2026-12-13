// kind libm (ref/docs/libm.md): Math.* of V8 against tt::jsm.
// jsm::hypot and jsm::tanh must match bit for bit. For the other functions (the system libm) the test reports
// the share of inputs that differ and requires at most 1 ulp.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/jsmath.h"
#include "support/golden.h"

namespace g = tt::test::golden;
namespace jsm = tt::jsm;

namespace
{
    // Distance in units of the last place: 0 for the same bits.
    int64_t ulpDistance (double a, double b) noexcept
    {
        if (a != a || b != b)
            return (a != a && b != b) ? 0 : INT64_MAX;
        int64_t ia = 0, ib = 0;
        std::memcpy (&ia, &a, sizeof ia);
        std::memcpy (&ib, &b, sizeof ib);
        if ((ia < 0) != (ib < 0))
            return (a == 0.0 && b == 0.0) ? 1 : INT64_MAX;
        return ia > ib ? ia - ib : ib - ia;
    }

    // The value of the C++ port for the tuple at `in`. Returns false for a function name the test does not know.
    bool compute (const std::string& fn, const double* in, double& out)
    {
        const double x = in[0];
        if (fn == "hypot2")      out = jsm::hypot (in[0], in[1]);
        else if (fn == "hypot5") out = jsm::hypot (std::span<const double> (in, 5));
        else if (fn == "log1p")  out = jsm::log1p (x);
        else if (fn == "log10")  out = jsm::log10 (x);
        else if (fn == "exp")    out = jsm::exp (x);
        else if (fn == "tanh")   out = jsm::tanh (x);
        else if (fn == "log")    out = jsm::log (x);
        else if (fn == "log2")   out = jsm::log2 (x);
        else if (fn == "sin")    out = jsm::sin (x);
        else if (fn == "cos")    out = jsm::cos (x);
        else if (fn == "pow2")   out = jsm::pow (2.0, x / 12.0);
        else if (fn == "pow10")  out = jsm::pow (10.0, x / 20.0);
        else return false;
        return true;
    }
} // namespace

TEST_CASE("golden libm: jsm matches Math of V8 (hypot and tanh exactly, the rest within 1 ulp)", "[golden][libm]")
{
    const auto list = g::cases ("libm");
    if (list.empty())
        SKIP ("no golden cases of kind libm");

    for (const auto& c : list)
    {
        const std::string id = c.str ("id");
        const auto& params = c.obj ("params");
        const std::string fn = params.str ("fn");
        const auto arity = static_cast<std::size_t> (params.num ("arity"));
        const auto count = static_cast<std::size_t> (params.num ("count"));
        const auto in = g::loadF64 (g::goldenDir() / c.obj ("files").str ("in"));
        const auto ref = g::loadF64 (g::goldenDir() / c.obj ("files").str ("out"));
        INFO ("case " << id);
        REQUIRE (arity >= 1);
        REQUIRE (in.size() == count * arity);
        REQUIRE (ref.size() == count);

        std::size_t differ = 0, firstBad = count;
        int64_t maxUlp = 0;
        bool known = true;
        for (std::size_t i = 0; i < count && known; i++)
        {
            double got = 0.0;
            known = compute (fn, in.data() + i * arity, got);
            const int64_t u = ulpDistance (got, ref[i]);
            if (u != 0)
            {
                differ++;
                if (firstBad == count)
                    firstBad = i;
            }
            if (u > maxUlp)
                maxUlp = u;
        }
        if (! known)
        {
            FAIL_CHECK ("unknown libm function in the golden data: " << fn);
            continue;
        }

        // The report: one line per function, also on success (ctest keeps it in LastTest.log).
        std::printf ("libm %-7s differ %5zu of %zu (%.3f%%), max %lld ulp\n", fn.c_str(), differ, count,
                     100.0 * static_cast<double> (differ) / static_cast<double> (count), static_cast<long long> (maxUlp));

        // hypot is V8's own algorithm, tanh is the port of V8's code: both must match bit for bit.
        const bool exact = fn == "hypot2" || fn == "hypot5" || fn == "tanh";
        const bool ok = exact ? differ == 0 : maxUlp <= 1;
        if (ok)
            continue;
        if (g::isKnownDiff ("libm", id))
        {
            WARN ("known diff " << id << ": " << differ << " inputs differ, max " << maxUlp << " ulp");
            std::printf ("WARN known-diff libm %s\n", id.c_str());
            continue;
        }
        FAIL_CHECK (id << ": " << differ << " of " << count << " inputs differ, max " << maxUlp << " ulp, first at index "
                       << firstBad << (exact ? " (must match exactly)" : " (limit 1 ulp)"));
    }
    std::fflush (stdout);
}

// Values of Math.tanh from node v26.15.0 (V8 14.6.202.34) outside the range of the golden inputs ([-6, 6]):
// every branch of the port (third_party/v8_ieee754) is walked once.
TEST_CASE("libm: jsm::tanh is the tanh of V8 on the special values and in every branch", "[libm]")
{
    struct Pair { double x, want; };
    const Pair pairs[] = {
        { 0.3, 0.29131261245159090 },                 // expm1 without reduction (k = 0)
        { 1.0, 0.76159415595576485 },                 // k = 3
        { -2.5, -0.98661429815143031 },
        { 0.9999, 0.76155215532299980 },              // negative argument of expm1, k <= -2
        { 0.00001, 0.0000099999999996666679 },
        { -0.05, -0.049958374957879977 },
        { 5.5, 0.99996659715630376 },                 // k < 20
        { 8.0, 0.99999977492967584 },                 // 20 <= k <= 56
        { 10.0, 0.99999999587769273 },
        { 15.0, 0.99999999999981282 },
        { 20.0, 1.0 },                                // k > 56
        { 21.9, 1.0 },
    };
    for (const auto& p : pairs)
    {
        INFO ("x = " << p.x);
        CHECK (jsm::tanh (p.x) == p.want);
        CHECK (jsm::tanh (-p.x) == -p.want);          // odd
    }

    const double inf = std::numeric_limits<double>::infinity();
    CHECK (jsm::tanh (0.0) == 0.0);
    CHECK_FALSE (std::signbit (jsm::tanh (0.0)));
    CHECK (std::signbit (jsm::tanh (-0.0)));
    CHECK (jsm::tanh (1e-10) == 1e-10);               // |x| < 2^-28 returns x
    CHECK (jsm::tanh (-1e-300) == -1e-300);
    CHECK (jsm::tanh (22.0) == 1.0);
    CHECK (jsm::tanh (-700.0) == -1.0);
    CHECK (jsm::tanh (inf) == 1.0);
    CHECK (jsm::tanh (-inf) == -1.0);
    CHECK (std::isnan (jsm::tanh (std::numeric_limits<double>::quiet_NaN())));
}
