// The jsm functions that are not the system libm: exact ports of what V8 computes.
#include "core/jsmath.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include "../../third_party/v8_ieee754/v8_ieee754.inc"

namespace tt::jsm
{

double tanh (double x) noexcept
{
    return v8_ieee754::tanh (x);
}

} // namespace tt::jsm
