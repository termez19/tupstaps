// A small SHA-256 for the tests (FIPS 180-4): the reference writes hashes of the random arrays (ref/docs/session.md).
#pragma once

#include <cstddef>
#include <string>

namespace tt::test {

// Lower case hex of the SHA-256 of n bytes.
std::string sha256Hex(const void* data, std::size_t n);

}  // namespace tt::test
