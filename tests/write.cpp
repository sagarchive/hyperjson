/**
 * tests/write.cpp — the writer: integers, shortest doubles, string escaping, structure and
 * pretty printing, checked by writing random values and parsing them back.
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_write.hpp"
#include <cassert>
#include <charconv>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <random>
#include <string>
#include <vector>

static int g_passed = 0;
#define RUN_TEST(name, ...) do { __VA_ARGS__; ++g_passed; std::cout << "  [PASS] " << name << "\n"; } while (0)

using namespace hyperjson;

// Parse-back oracle: the events of a document as one string.
struct Events {
    std::string log;
    std::string scratch;
    void on_object_begin() { log += "{"; }
    void on_object_end() { log += "}"; }
    void on_array_begin() { log += "["; }
    void on_array_end() { log += "]"; }
    void on_key(std::string_view k, bool) { log += "k(" + std::string(unescape(k, scratch)) + ")"; }
    void on_string(std::string_view v, bool) { log += "s(" + std::string(unescape(v, scratch)) + ")"; }
    void on_int64(int64_t v, const char*) { log += "i" + std::to_string(v) + ";"; }
    void on_uint64(uint64_t v, const char*) { log += "u" + std::to_string(v) + ";"; }
    void on_double(double v, const char*) { char b[64]; std::snprintf(b, sizeof b, "d%a;", v); log += b; }
    void on_bool(bool v) { log += v ? "T" : "F"; }
    void on_null() { log += "N"; }
};

static uint64_t g_rng = 0x1234567890ABCDEFULL;
static uint64_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return g_rng; }

// A random value, written to the Writer and described as the event log a parser must produce.
static void gen(Writer& w, std::string& ev, int depth, bool valid_utf8_only) {
    const unsigned k = static_cast<unsigned>(rnd() % (depth > 4 ? 7 : 9));
    switch (k) {
        case 0: w.null(); ev += "N"; break;
        case 1: { const bool b = rnd() & 1; w.boolean(b); ev += b ? "T" : "F"; break; }
        case 2: { const int64_t v = static_cast<int64_t>(rnd()) >> (rnd() % 64); w.int64(v); ev += "i" + std::to_string(v) + ";"; break; }
        case 3: { const uint64_t v = rnd() | (1ULL << 63); w.uint64(v); ev += "u" + std::to_string(v) + ";"; break; }
        case 4: {
            uint64_t b = rnd();
            double v;
            std::memcpy(&v, &b, 8);
            if (!std::isfinite(v)) v = 1.5;
            if (v == 0 && !std::signbit(v)) v = 0.0;
            w.real(v);
            char t[64]; std::snprintf(t, sizeof t, "d%a;", v); ev += t;
            break;
        }
        case 5: case 6: {
            std::string s;
            const size_t n = rnd() % 40;
            for (size_t i = 0; i < n; ++i) {
                const unsigned r = static_cast<unsigned>(rnd() % 12);
                if (r < 5) s += static_cast<char>('a' + rnd() % 26);
                else if (r == 5) s += static_cast<char>(rnd() % 0x20);   // control character
                else if (r == 6) s += "\"\\/"[rnd() % 3];
                else if (r == 7) s += "\xc3\xa9";
                else if (r == 8) s += "\xe2\x82\xac";
                else if (r == 9) s += "\xf0\x9f\x98\x80";
                else if (r == 10) s += static_cast<char>(0x20 + rnd() % 0x5f);
                else s += valid_utf8_only ? 'x' : static_cast<char>(rnd());
            }
            w.string(s);
            ev += "s(" + s + ")";
            break;
        }
        case 7: {
            w.begin_array(); ev += "[";
            for (size_t i = 0, n = rnd() % 5; i < n; ++i) gen(w, ev, depth + 1, valid_utf8_only);
            w.end_array(); ev += "]";
            break;
        }
        default: {
            w.begin_object(); ev += "{";
            for (size_t i = 0, n = rnd() % 5; i < n; ++i) {
                const std::string key = "k" + std::to_string(rnd() % 100) + (rnd() % 4 == 0 ? "\n\"" : "");
                w.key(key); ev += "k(" + key + ")";
                gen(w, ev, depth + 1, valid_utf8_only);
            }
            w.end_object(); ev += "}";
        }
    }
}

int main() {
    std::cout << "=== hyperjson writer tests (ISA " << detail::Isa::name << ") ===\n";

    RUN_TEST("1. integers: boundaries and random values match snprintf", {
        char a[64], b[64];
        auto chk_u = [&](uint64_t v) { *detail::write_u64(v, a) = 0; std::snprintf(b, sizeof b, "%" PRIu64, v); assert(std::strcmp(a, b) == 0); };
        auto chk_i = [&](int64_t v) { *detail::write_i64(v, a) = 0; std::snprintf(b, sizeof b, "%" PRId64, v); assert(std::strcmp(a, b) == 0); };
        uint64_t p = 1;
        for (int i = 0; i < 20; ++i) { chk_u(p - 1); chk_u(p); chk_u(p + 1); p *= 10; }
        chk_u(UINT64_MAX); chk_u(0); chk_i(INT64_MIN); chk_i(INT64_MAX); chk_i(-1); chk_i(0);
        for (int i = 0; i < 2000000; ++i) { const uint64_t v = rnd() >> (rnd() % 64); chk_u(v); chk_i(static_cast<int64_t>(v) * ((i & 1) ? -1 : 1)); }
    });

    RUN_TEST("2. doubles: shortest round trip, JSON number grammar, fixed vs exponent forms", {
        auto fmt = [](double v) { char b[96]; *detail::write_double(v, b) = 0; return std::string(b); };
        assert(fmt(0.0) == "0.0" && fmt(-0.0) == "-0.0" && fmt(1.0) == "1.0" && fmt(100.0) == "100.0" && fmt(-2.5) == "-2.5");
        assert(fmt(0.1) == "0.1" && fmt(0.000001) == "0.000001" && fmt(1e-7) == "1e-7" && fmt(1.5e-7) == "1.5e-7");
        assert(fmt(1e20) == "100000000000000000000.0" && fmt(1e21) == "1e21" && fmt(1e22) == "1e22" && fmt(1.7976931348623157e308) == "1.7976931348623157e308");
        assert(fmt(5e-324) == "5e-324" && fmt(123456789012345680000.0) == "123456789012345680000.0" && fmt(0.3) == "0.3");
        assert(fmt(1.0 / 3) == "0.3333333333333333" && fmt(2.0 / 3) == "0.6666666666666666" && fmt(9007199254740993.0) == "9007199254740992.0");
        // every output is valid JSON and round-trips to the same bits
        auto check = [&](double v) {
            if (!std::isfinite(v)) return;
            const std::string s = fmt(v);
            PaddedBuffer buf(s);
            double back = 0;
            assert(detail::parse_double_fast(buf.data(), back) == Error::Ok);
            assert(std::memcmp(&back, &v, 8) == 0);
            char tc[64];
            auto r = std::to_chars(tc, tc + 64, v, std::chars_format::scientific);
            *r.ptr = 0;
            // same significant digits as the standard library's shortest form
            std::string a, c;
            for (const char* q = tc; *q && *q != 'e'; ++q) if (*q != '.') a += *q;
            const std::string tcs(tc);
            size_t ep = tcs.find('e');
            long ex = std::strtol(tc + ep + 1, nullptr, 10);
            (void)ex;
            for (char ch : s) { if (ch == 'e') break; if (ch >= '0' && ch <= '9') c += ch; }
            // strip the leading zeros of "0.000123" and the trailing ".0" / zeros before comparing digit strings
            size_t z = c.find_first_not_of('0'); c = z == std::string::npos ? "" : c.substr(z);
            while (c.size() > a.size() && c.back() == '0') c.pop_back();
            while (a.size() > c.size() && a.back() == '0') a.pop_back();
            assert(a == c);
        };
        auto from_bits = [](uint64_t b) { double v; std::memcpy(&v, &b, 8); return v; };
        for (int i = 0; i < 3000000; ++i) check(from_bits(rnd() & 0x7FFFFFFFFFFFFFFFULL));
        // the rarer paths of the shortest-decimal search
        for (uint64_t bq = 1; bq < 2047; ++bq) check(from_bits(bq << 52));               // powers of two
        for (uint64_t t = 1; t < 200000; ++t) check(from_bits(t));                       // subnormals
        for (int i = 0; i < 200000; ++i) check(from_bits((rnd() % (60ULL << 52))));     // below 1e-306
        for (int i = 0; i < 300000; ++i) {                                               // short decimals
            char d[40];
            std::snprintf(d, sizeof d, "%llue%d", static_cast<unsigned long long>(rnd() % 1000000), static_cast<int>(rnd() % 640) - 330);
            check(std::strtod(d, nullptr));
        }
        // the 8- and 12-decimal shortcut: values with few decimals, their neighbours (which must
        // fall back to the search), and the edges of its range: v * 10^K near 2^50, v near 1000
        for (int i = 0; i < 2000000; ++i) {
            const uint64_t m = rnd() % (1ULL << (1 + rnd() % 52));
            const double v = static_cast<double>(m) / std::pow(10.0, static_cast<int>(rnd() % 16));
            check(v);
            check(std::nextafter(v, 0.0));
            check(std::nextafter(v, 1e300));
        }
        for (int i = 0; i < 1000000; ++i) check(std::ldexp(static_cast<double>(rnd() >> 11), -53 + static_cast<int>(rnd() % 80) - 40));
        for (double v : {1125899906842624.0 / 1e8, 11258999.06842623, 11258999.06842624, 11258999.06842625, 0.5e-8, 1e-8,
                         1.5e-8, 0.99999999, 9.999999999999999e6, 0.30000000000000004, 0.1 + 0.2, 1e-9, 123456.78901234,
                         1000.0, 999.999999999999, 999.9999999999999, 1000.000000000001, 0.0636837780476, 1125.899906842624,
                         1125.8999068426, 1e-12, 1.5e-12, 0.000000000001})
            for (double w : {v, std::nextafter(v, 0.0), std::nextafter(v, 1e300)}) check(w);
    });

    RUN_TEST("3. strings: escaping round-trips, control characters, '/', Unicode escapes", {
        auto wr = [](std::string_view s, WriteOptions o = {}) { Writer w(o); w.string(s); return w.str(); };
        assert(wr("a\"b\\c\n\t\x01") == "\"a\\\"b\\\\c\\n\\t\\u0001\"");
        assert(wr("a/b") == "\"a/b\"" && wr("a/b", {0, false, true}) == "\"a\\/b\"");
        assert(wr("\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80", {0, true}) == "\"\\u00e9\\u20ac\\ud83d\\ude00\"");
        assert(wr("\xff", {0, true}) == "\"\\ufffd\"");           // malformed byte
        assert(wr("\xed\xa0\x80", {0, true}) == "\"\\ufffd\\ufffd\\ufffd\"");  // surrogate encoded in UTF-8
        assert(wr("") == "\"\"");
        std::string scratch;
        for (int it = 0; it < 30000; ++it) {
            std::string s;
            const size_t n = rnd() % 200;
            for (size_t i = 0; i < n; ++i) {
                const unsigned r = static_cast<unsigned>(rnd() % 10);
                switch (r) {
                    case 0: case 1: case 2: case 3: s += static_cast<char>('a' + rnd() % 26); break;
                    case 4: s += "\"\\/\n\t"[rnd() % 5]; break;
                    case 5: s += static_cast<char>(rnd() % 0x20); break;
                    case 6: s += "\xc3\xa9"; break;
                    case 7: s += "\xf0\x9f\x98\x80"; break;
                    case 8: s += "\xe2\x82\xac"; break;
                    default: s += ' ';
                }
            }
            for (int mode = 0; mode < 4; ++mode) {
                WriteOptions o;
                o.escape_unicode = mode & 1;
                o.escape_slash = mode & 2;
                const std::string out = wr(s, o);
                if (o.escape_unicode) for (unsigned char c : out) assert(c < 0x80);
                assert(validate(out) == Error::Ok);
                Events ev;
                assert(parse_sax(out, ev) == Error::Ok);
                assert(ev.log == "s(" + s + ")");
            }
        }
    });

    RUN_TEST("4. structure: commas, colons, nesting, empty containers, raw values", {
        Writer w;
        w.begin_object();
        w.key("a"); w.int64(1);
        w.key("b"); w.begin_array(); w.null(); w.boolean(true); w.string("x"); w.begin_object(); w.end_object(); w.begin_array(); w.end_array(); w.end_array();
        w.key("c"); w.raw("{\"pre\":1}");
        w.key("d"); w.real(2.5);
        w.end_object();
        assert(w.str() == R"({"a":1,"b":[null,true,"x",{},[]],"c":{"pre":1},"d":2.5})");
        assert(w.complete() && w.status() == Error::Ok);
        Writer p(WriteOptions{2});
        p.begin_object();
        p.key("a"); p.begin_array(); p.int64(1); p.begin_object(); p.key("k"); p.string("v"); p.end_object(); p.end_array();
        p.key("e"); p.begin_array(); p.end_array();
        p.key("o"); p.begin_object(); p.end_object();
        p.end_object();
        assert(p.str() == "{\n  \"a\": [\n    1,\n    {\n      \"k\": \"v\"\n    }\n  ],\n  \"e\": [],\n  \"o\": {}\n}");
        Writer top(WriteOptions{0, false, false, false, true});
        top.int64(5);
        top.finish();
        assert(top.str() == "5\n");
        Writer bad;
        bad.real(std::nan(""));
        assert(bad.status() == Error::NumberOverflow);
        Writer ok(WriteOptions{0, false, false, true});
        ok.begin_array(); ok.real(INFINITY); ok.real(1.0); ok.end_array();
        assert(ok.str() == "[null,1.0]" && ok.status() == Error::Ok);
    });

    RUN_TEST("5. random documents: written text parses back to exactly the same events", {
        for (int it = 0; it < 30000; ++it) {
            for (unsigned indent : {0u, 2u}) {
                g_rng ^= static_cast<uint64_t>(it) * 0x9E3779B97F4A7C15ULL;
                g_rng = g_rng ? g_rng : 1;
                WriteOptions o;
                o.indent = indent;
                o.escape_unicode = (it % 3) == 0;
                Writer w(o);
                std::string ev;
                gen(w, ev, 0, true);
                assert(w.status() == Error::Ok && w.complete());
                Events got;
                const Error e = parse_sax(w.view(), got);
                if (e != Error::Ok || got.log != ev) {
                    std::fprintf(stderr, "written: %.*s\nwant:    %s\ngot:     %s\n", int(w.view().size()), w.view().data(), ev.c_str(), got.log.c_str());
                    assert(false);
                }
            }
        }
    });

    RUN_TEST("6. clean_prefix finds the first byte to escape: every byte value at every position", {
        auto check = [](const uint8_t* b, size_t n) {
            auto want = [&](bool slash, bool uni) {
                for (size_t j = 0; j < n; ++j) {
                    const uint8_t c = b[j];
                    if (c < 0x20 || c == '"' || c == '\\' || (slash && c == '/') || (uni && c >= 0x80)) return j;
                }
                return n;
            };
            assert((hyperjson::detail::clean_prefix<false, false>(b, n)) == want(false, false));
            assert((hyperjson::detail::clean_prefix<true, false>(b, n)) == want(true, false));
            assert((hyperjson::detail::clean_prefix<false, true>(b, n)) == want(false, true));
            assert((hyperjson::detail::clean_prefix<true, true>(b, n)) == want(true, true));
        };
        uint8_t buf[64];
        for (int v = 0; v < 256; ++v) {
            for (size_t pos = 0; pos < 24; ++pos) {
                std::memset(buf, 'a', sizeof buf);
                buf[pos] = static_cast<uint8_t>(v);
                for (size_t n = 0; n <= 24; ++n) check(buf, n);
            }
        }
        uint64_t s = 12345;
        for (int r = 0; r < 200000; ++r) {   // mixed bytes: several candidates in one word
            for (auto& c : buf) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; c = static_cast<uint8_t>((s & 3) ? 0x20 + (s >> 8) % 0x5F : s >> 16); }
            check(buf, (s >> 40) % 41);
        }
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
