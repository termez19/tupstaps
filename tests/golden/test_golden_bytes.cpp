// kind bytes, formats (ref/docs/bytes.md): wav24, crc32 and zipStore byte for byte. No tolerances, no known-diffs:
// every case must match exactly.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/bytes.h"
#include "core/json.h"
#include "support/fixtures_bytes.h"
#include "support/fixtures_grid.h"
#include "support/golden.h"

namespace g = tt::test::golden;
namespace tb = tt::test::bytes;
using tt::json::Value;
using tt::test::grid::caseFile;

namespace
{
    std::vector<uint8_t> fromHex (const std::string& hex)
    {
        auto nib = [] (char c) { return c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0'; };
        std::vector<uint8_t> out;
        for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
            out.push_back (static_cast<uint8_t> (nib (hex[i]) * 16 + nib (hex[i + 1])));
        return out;
    }
}

TEST_CASE ("golden bytes: wav24 byte for byte", "[golden][bytes]")
{
    const auto cases = tb::casesWith ("bytes-wav24-");
    if (cases.empty())
        SKIP ("no golden cases of kind bytes");
    REQUIRE (cases.size() == 4);

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const auto x = g::loadF32 (caseFile (c, "input"));
        REQUIRE (x.size() == static_cast<std::size_t> (c.obj ("params").num ("samples")));
        const auto got = tt::wav24 (x, static_cast<uint32_t> (c.obj ("params").num ("sr")));
        tb::expectBytes (id, g::loadBytes (caseFile (c, "result")), got);
    }
}

TEST_CASE ("golden bytes: crc32", "[golden][bytes]")
{
    const auto cases = tb::casesWith ("bytes-crc32");
    if (cases.empty())
        SKIP ("no golden cases of kind bytes");
    REQUIRE (cases.size() == 1);

    const Value in = g::loadJson (caseFile (cases[0], "input"));
    const Value res = g::loadJson (caseFile (cases[0], "result"));
    REQUIRE (in.arr ("cases").size() == 10);
    REQUIRE (res.size() == 10);
    for (std::size_t i = 0; i < res.size(); ++i)
    {
        const auto& want = res.items()[i];
        const auto& input = in.arr ("cases")[i];
        REQUIRE (want.str ("name") == input.str ("name"));
        const auto data = fromHex (input.str ("hex"));
        INFO ("crc32 of " << input.str ("name"));
        CHECK (static_cast<double> (tt::crc32 (data)) == want.num ("crc"));
    }
}

TEST_CASE ("golden bytes: zipStore byte for byte", "[golden][bytes]")
{
    const auto cases = tb::casesWith ("bytes-zip-");
    if (cases.empty())
        SKIP ("no golden cases of kind bytes");
    REQUIRE (cases.size() == 2);

    for (const auto& c : cases)
    {
        const std::string id = c.str ("id");
        const auto& files = c.obj ("params").arr ("files");
        std::vector<tt::ZipFile> zf;
        for (std::size_t i = 0; i < files.size(); ++i)
        {
            const auto data = g::loadBytes (caseFile (c, ("file" + std::to_string (i)).c_str()));
            REQUIRE (data.size() == static_cast<std::size_t> (files[i].num ("size")));
            zf.push_back ({ files[i].str ("name"), std::vector<uint8_t> (data.begin(), data.end()) });
        }
        tb::expectBytes (id, g::loadBytes (caseFile (c, "result")), tt::zipStore (zf));    // the default date
    }
}
