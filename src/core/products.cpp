#include "core/products.h"

#include <utility>

#include "core/state.h"
#include "core/styles.h"
#include "core/pattern.h"

namespace tt
{

namespace
{
    void setMix (Products& P, MixResult&& m, bool fast)
    {
        P.mix = std::make_shared<const std::vector<float>> (std::move (m.out));
        P.peak = m.peak;
        P.fast = fast;
    }
}

// index.html:330-333
Products computeProducts (const State& S, const RSet& R, std::span<const Slice> slices, const Rhythm* rhythm, double sr,
                          bool fast)
{
    Products P;
    P.pools = pools (slices, S);
    P.pat = buildPattern (S, R, P.pools, styleTables (S.style, rhythm));
    P.stems = std::make_shared<const Stems> (renderStems (P.pat, sr, S, slices));
    setMix (P, mix (*P.stems, S, sr, fast), fast);
    return P;
}

// index.html:345
void remix (Products& P, const State& S, double sr, bool fast)
{
    if (P.stems == nullptr)
        return;
    setMix (P, mix (*P.stems, S, sr, fast), fast);
}

// index.html:356-359
void fullQuality (Products& P, const State& S, double sr)
{
    if (P.fast)
        remix (P, S, sr, false);
}

} // namespace tt
