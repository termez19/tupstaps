// The parser on objects that are big or have repeated keys (the project blob is not trusted: tests/core/test_project_blob.cpp).
#include <chrono>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "core/json.h"

TEST_CASE ("json: an object of 100000 keys is read in linear time", "[json]")
{
    std::string text = "{";
    for (int i = 0; i < 100000; ++i)
    {
        if (i > 0) text += ',';
        text += "\"k" + std::to_string (i) + "\":" + std::to_string (i);
    }
    text += '}';

    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    const tt::json::Value v = tt::json::parse (text, err);
    const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    REQUIRE (err.empty());
    REQUIRE (v.isObject());
    CHECK (v.size() == 100000);
    CHECK (v.members().front().first == "k0");
    CHECK (v.members().back().first == "k99999");
    INFO ("seconds " << sec);
    CHECK (sec < 10.0);   // the search for a duplicate per key took 10 s at this size
}

TEST_CASE ("json: a repeated key keeps its first place and its last value", "[json]")
{
    std::string err;
    const tt::json::Value v = tt::json::parse (R"({"a":1,"b":2,"a":3,"c":4,"b":5,"a":6})", err);
    REQUIRE (err.empty());
    REQUIRE (v.size() == 3);
    CHECK (v.members()[0].first == "a");
    CHECK (v.members()[1].first == "b");
    CHECK (v.members()[2].first == "c");
    CHECK (v.num ("a") == 6.0);
    CHECK (v.num ("b") == 5.0);
    CHECK (v.num ("c") == 4.0);

    const tt::json::Value e = tt::json::parse ("{}", err);
    CHECK (e.isObject());
    CHECK (e.size() == 0);
}
