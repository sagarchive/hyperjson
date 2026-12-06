/**
 * Four parsers must agree on what is valid JSON: hyperjson, yyjson, simdjson (DOM) and
 * serde_json (Rust, linked as a static library from fuzz/serde_oracle).
 * Known, deliberate differences are listed in the checks below; anything else aborts.
 */
#include "hyperjson/hyperjson.hpp"
#include "simdjson.h"
#include "yyjson.h"
#include <cstdio>
#include <cstdlib>
#include <string>

extern "C" int serde_json_valid(const uint8_t* ptr, size_t len);

namespace {
[[noreturn]] void fail(const char* what, const std::string& s) {
    std::fprintf(stderr, "MISMATCH: %s\ninput (%zu bytes): %.*s\n", what, s.size(), int(s.size() > 300 ? 300 : s.size()), s.data());
    if (const char* path = std::getenv("HYPERJSON_FUZZ_DUMP")) { if (FILE* f = std::fopen(path, "wb")) { std::fwrite(s.data(), 1, s.size(), f); std::fclose(f); } }
    std::abort();
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    static simdjson::dom::parser sj;
    const std::string s(reinterpret_cast<const char*>(data), size);
    const hyperjson::Error hj_err = hyperjson::validate(s);
    const bool hj = hj_err == hyperjson::Error::Ok;

    yyjson_doc* y = yyjson_read(s.data(), s.size(), 0);
    if (hj != (y != nullptr)) fail(hj ? "hyperjson accepts, yyjson rejects" : "hyperjson rejects, yyjson accepts", s);
    yyjson_doc_free(y);

    // serde_json: same grammar, same UTF-8 and surrogate rules, no recursion limit here.
    const bool serde = serde_json_valid(reinterpret_cast<const uint8_t*>(s.data()), s.size()) != 0;
    // (a number beyond the double range, 1e999: hyperjson and yyjson refuse it, serde_json's ignored-value path does not)
    if (hj != serde && !(!hj && hj_err == hyperjson::Error::NumberOverflow)) {
        fail(hj ? "hyperjson accepts, serde_json rejects" : "hyperjson rejects, serde_json accepts", s);
    }

    // simdjson: whatever it accepts must be valid for us. It additionally refuses integers beyond 64 bits
    // (BIGINT_ERROR) and numbers it cannot represent (NUMBER_ERROR); hyperjson reads those as doubles.
    simdjson::padded_string ps(s);
    simdjson::dom::element e;
    const auto err = sj.parse(ps).get(e);
    // It also skips a leading UTF-8 byte-order mark, which the other three reject (RFC 8259 allows either).
    const bool bom = s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF;
    if (err == simdjson::SUCCESS && !hj && !bom) fail("simdjson accepts, hyperjson rejects", s);
    if (err != simdjson::SUCCESS && hj && err != simdjson::BIGINT_ERROR && err != simdjson::NUMBER_ERROR) {
        std::fprintf(stderr, "simdjson error: %s\n", simdjson::error_message(err));
        fail("hyperjson accepts, simdjson rejects", s);
    }
    return 0;
}
