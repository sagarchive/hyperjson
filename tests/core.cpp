/**
 * tests/core.cpp — Exhaustive RFC 8259 & RFC 3629 UTF-8 Correctness Suite
 *
 * Build & run:
 *   make test   (build/test_core)
 */

#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_dom.hpp"
#if defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#define HJ_HAVE_MMAP 1
#endif
#include <functional>
#include <iostream>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

static int g_passed = 0;

#define RUN_TEST(name, ...) do { \
    __VA_ARGS__; \
    ++g_passed; \
    std::cout << "  [PASS] " << name << "\n"; \
} while (0)

int main() {
    std::cout << "=== hyperjson Exhaustive RFC 8259 & UTF-8 Test Suite ===\n";
    std::cout << "ISA: " << hyperjson::detail::Isa::name
              << (HYPERJSON_HAS_VBMI2 ? " + VBMI2" : "") << "\n\n";

    hyperjson::Parser parser;

    RUN_TEST("1. Odd backslash escape across 64-byte boundary (\\\\\\\")", {
        std::string pad(58, 'a');
        std::string j = "{\"k\":\"" + pad + "\\\\\\\"still_in_string\",\"v\":123456789012345}";
        hyperjson::PaddedBuffer buf(j);
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        assert(cur.find_field("v") == hyperjson::Error::Ok);
        uint64_t val = 0;
        assert(cur.read_u64(val) == hyperjson::Error::Ok && val == 123456789012345ULL);
    });

    RUN_TEST("2. Even backslash escape across 64-byte boundary (\\\\\\\\\")", {
        std::string pad(56, 'b');
        std::string j = "{\"k\":\"" + pad + "\\\\\\\\\",\"v\":42}";
        hyperjson::PaddedBuffer buf(j);
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        assert(cur.find_field("v") == hyperjson::Error::Ok);
        uint64_t val = 0;
        assert(cur.read_u64(val) == hyperjson::Error::Ok && val == 42ULL);
    });

    RUN_TEST("3. Escapes crossing 256-byte superblock boundary", {
        std::string pad(250, 'x');
        std::string j = "{\"s\":\"" + pad + "\\\\\\\"ok\",\"n\":999}";
        hyperjson::PaddedBuffer buf(j);
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        assert(cur.find_field("n") == hyperjson::Error::Ok);
        uint64_t val = 0;
        assert(cur.read_u64(val) == hyperjson::Error::Ok && val == 999ULL);
    });

    RUN_TEST("4. Reject unclosed string", {
        hyperjson::PaddedBuffer buf("{\"a\":\"unterminated");
        assert(parser.scan(buf) == hyperjson::Error::UnclosedString);
    });

    RUN_TEST("5. Reject unescaped control chars (0x00..0x1F) inside strings", {
        hyperjson::PaddedBuffer b1("{\"a\":\"hello\nworld\"}");
        assert(parser.scan(b1) == hyperjson::Error::UnescapedControlChar);
        hyperjson::PaddedBuffer b2("{\"a\":\"tab\there\"}");
        assert(parser.scan(b2) == hyperjson::Error::UnescapedControlChar);
        std::string nul = "{\"a\":\"x"; nul.push_back('\0'); nul += "\"}";
        hyperjson::PaddedBuffer b3(nul);
        assert(parser.scan(b3) == hyperjson::Error::UnescapedControlChar);
        // a control byte right after a backslash is still a control byte (both stage-1 paths agree)
        std::string esc_nul = "[\"\\"; esc_nul.push_back('\0'); esc_nul += "E\"]";
        hyperjson::Document dn;
        assert(dn.parse(esc_nul) == hyperjson::Error::UnescapedControlChar);
        // strings with escapes and multi-byte UTF-8 next to the quotes, numbers ending at each delimiter
        hyperjson::Document dv;
        assert(dv.parse("[\"\\\"\xc3\xa9\",\"\xe3\x81\x82\",\"\xf0\x9f\x98\x80\",1,-2.5e3 ,3\t,4\n,5\r]") == hyperjson::Error::Ok);
        assert(dv.root().size() == 8 && dv.root()[0].as_string() == "\"\xc3\xa9");
        assert(dv.parse("[\"\xe3\x81\"]") == hyperjson::Error::InvalidUtf8);  // truncated right before the quote
        assert(dv.parse("[\"a\\\xc3\xa9\"]") == hyperjson::Error::InvalidSyntax);
    });

    RUN_TEST("6. Valid 2/3/4-byte UTF-8 including 64-byte boundary split emoji", {
        std::string pad(56, 'z');
        // 4-byte rocket emoji U+1F680 placed right across byte 63..64!
        std::string j = "{\"u\":\"" + pad + "\xF0\x9F\x9A\x80\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xC3\xA9\"}";
        hyperjson::PaddedBuffer buf(j);
        assert(parser.scan(buf, true) == hyperjson::Error::Ok);
    });

    RUN_TEST("7. Reject invalid UTF-8 (overlong, surrogates, >U+10FFFF, lone continuation, truncated)", {
        const std::vector<std::string> bad_utf8 = {
            "{\"b\":\"\xFF\xFE\"}",                  // invalid lead bytes
            "{\"b\":\"\xC0\xAF\"}",                  // overlong 2-byte '/'
            "{\"b\":\"\xC1\xBF\"}",                  // overlong 2-byte
            "{\"b\":\"\xE0\x80\xAF\"}",              // overlong 3-byte
            "{\"b\":\"\xED\xA0\x80\"}",              // UTF-16 high surrogate
            "{\"b\":\"\xF4\x90\x80\x80\"}",          // > U+10FFFF
            "{\"b\":\"\x80\"}",                      // lone continuation
            std::string("{\"b\":\"") + std::string(60, 'a') + "\xF0\x9F\"" // truncated 4-byte
        };
        for (const auto& s : bad_utf8) {
            hyperjson::PaddedBuffer buf(s);
            assert(parser.scan(buf, true) == hyperjson::Error::InvalidUtf8);
        }
    });

    RUN_TEST("8. Integer edge cases (0, INT64_MAX, INT64_MIN, UINT64_MAX, overflow, leading zero)", {
        hyperjson::PaddedBuffer buf("{\"z\":0,\"imax\":9223372036854775807,\"imin\":-9223372036854775808,\"umax\":18446744073709551615}");
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        uint64_t z = 1, umax = 0; int64_t imax = 0, imin = 0;
        assert(cur.for_each_object([&](std::string_view k, hyperjson::Cursor& c) -> hyperjson::Error {
            if (k == "z") return c.read_u64(z);
            if (k == "imax") return c.read_i64(imax);
            if (k == "imin") return c.read_i64(imin);
            if (k == "umax") return c.read_u64(umax);
            return c.skip_value();
        }) == hyperjson::Error::Ok);
        assert(z == 0 && imax == std::numeric_limits<int64_t>::max() &&
               imin == std::numeric_limits<int64_t>::min() && umax == std::numeric_limits<uint64_t>::max());

        // Overflow & leading zero rejection
        uint64_t tmp = 0;
        assert(hyperjson::detail::parse_u64_fast("18446744073709551616 ", tmp) == hyperjson::Error::NumberOverflow);
        assert(hyperjson::detail::parse_u64_fast("0123 ", tmp) == hyperjson::Error::InvalidSyntax);
    });

    RUN_TEST("9. Floating point & scientific notation", {
        hyperjson::PaddedBuffer buf("{\"a\":-122.419400,\"b\":3.14159265e+2,\"c\":1.5e-4}");
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        double a = 0, b = 0, c = 0;
        assert(cur.for_each_object([&](std::string_view k, hyperjson::Cursor& cur2) -> hyperjson::Error {
            if (k == "a") return cur2.read_double(a);
            if (k == "b") return cur2.read_double(b);
            if (k == "c") return cur2.read_double(c);
            return cur2.skip_value();
        }) == hyperjson::Error::Ok);
        assert(std::abs(a - (-122.4194)) < 1e-9);
        assert(std::abs(b - 314.159265) < 1e-6);
        assert(std::abs(c - 0.00015) < 1e-9);
    });

    RUN_TEST("10. Booleans, null, and raw zero-copy strings", {
        hyperjson::PaddedBuffer buf("{\"t\":true,\"f\":false,\"n\":null,\"s\":\"hello_world\"}");
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        bool t = false, f = true, saw_null = false;
        std::string_view sv;
        assert(cur.for_each_object([&](std::string_view k, hyperjson::Cursor& c) -> hyperjson::Error {
            if (k == "t") return c.read_bool(t);
            if (k == "f") return c.read_bool(f);
            if (k == "n") { saw_null = c.is_null(); c.advance(); return hyperjson::Error::Ok; }
            if (k == "s") return c.read_raw_string(sv);
            return c.skip_value();
        }) == hyperjson::Error::Ok);
        assert(t == true && f == false && saw_null && sv == "hello_world");
    });

    RUN_TEST("11. Direct-stream SWAR for_each_u64_array (empty & populated)", {
        hyperjson::PaddedBuffer empty_buf("[]");
        assert(parser.scan(empty_buf) == hyperjson::Error::Ok);
        hyperjson::Cursor c0(parser.index);
        uint64_t cnt = 0;
        assert(c0.for_each_u64_array([&](uint64_t) { ++cnt; }) == hyperjson::Error::Ok && cnt == 0);

        hyperjson::PaddedBuffer arr_buf("[100000001, 200000002, 3, 9876543210123]");
        assert(parser.scan(arr_buf) == hyperjson::Error::Ok);
        hyperjson::Cursor c1(parser.index);
        uint64_t sum = 0;
        assert(c1.for_each_u64_array([&](uint64_t v) { sum += v; }) == hyperjson::Error::Ok);
        assert(sum == 100000001ULL + 200000002ULL + 3ULL + 9876543210123ULL);
    });

    RUN_TEST("12. Hardware VBMI2 minifier preserves string whitespace across 256B boundaries", {
        std::string pretty = "{\n  \"pad\" : \"" + std::string(260, ' ') + "\",\n  \"arr\" : [ 1 , 2 , 3 ]\n}";
        hyperjson::PaddedBuffer buf(pretty);
        std::vector<char> out(pretty.size() + 64);
        size_t out_len = 0;
        assert(parser.minify(buf.data(), buf.size(), out.data(), out_len) == hyperjson::Error::Ok);
        std::string got(out.data(), out_len);
        std::string exp = "{\"pad\":\"" + std::string(260, ' ') + "\",\"arr\":[1,2,3]}";
        assert(got == exp);
    });

    RUN_TEST("13. Fused query ignores fake keys inside string literals (even with escapes)", {
        std::string tricky = "{\"text\":\"fake \\\"retweet_count\\\": 999999 and \\\\\\\"retweet_count\\\\\\\": 888\",\"retweet_count\":42,\"nested\":{\"retweet_count\":8}}";
        hyperjson::PaddedBuffer buf(tricky);
        uint64_t sum = 0;
        auto e = parser.fused_for_each_field(buf, "retweet_count", [&](const char* vp) {
            uint64_t v = 0;
            if (hyperjson::detail::parse_u64_fast(vp, v) == hyperjson::Error::Ok) sum += v;
        }, true);
        assert(e == hyperjson::Error::Ok && sum == 50ULL);
    });

    RUN_TEST("14. Deep nested skip_value & skip_rest_of_object", {
        hyperjson::PaddedBuffer buf("{\"a\":{\"x\":[1,{\"y\":[2,3]}]},\"target\":777,\"tail\":{\"z\":1}}");
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        assert(cur.find_field("target") == hyperjson::Error::Ok);
        uint64_t v = 0;
        assert(cur.read_u64(v) == hyperjson::Error::Ok && v == 777ULL);
        assert(cur.skip_rest_of_object() == hyperjson::Error::Ok);
        assert(cur.at_end());
    });

    RUN_TEST("15. find_field KeyNotFound leaves cursor on '}' so skip_rest_of_object stays inside", {
        hyperjson::PaddedBuffer buf("[{\"a\":1},{\"b\":2},{}]");
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        int items = 0;
        assert(cur.for_each_array([&](hyperjson::Cursor& item) {
            ++items;
            uint64_t v = 0;
            if (item.find_field("a") == hyperjson::Error::Ok) item.read_u64(v);
            return item.skip_rest_of_object();
        }) == hyperjson::Error::Ok);
        assert(items == 3 && cur.at_end());
    });

    RUN_TEST("16. skip_rest_of_array when positioned on ']'", {
        hyperjson::PaddedBuffer buf("{\"x\":[1],\"y\":5}");
        assert(parser.scan(buf) == hyperjson::Error::Ok);
        hyperjson::Cursor cur(parser.index);
        assert(cur.find_field("x") == hyperjson::Error::Ok);
        cur.advance();  // step from '[' onto the first element
        uint64_t v = 0;
        assert(cur.read_u64(v) == hyperjson::Error::Ok && v == 1);  // now on ']'
        assert(cur.skip_rest_of_array() == hyperjson::Error::Ok);
        assert(cur.peek() == ',');
    });

    RUN_TEST("17. Integer reads reject floats/garbage; array reader checks overflow & leading zeros", {
        uint64_t u = 0;
        auto pu = [&](std::string s) {  // pad: the parser reads 16 bytes ahead
            s.append(16, ' ');
            return hyperjson::detail::parse_u64_fast(s.c_str(), u);
        };
        assert(pu("1.5,") == hyperjson::Error::TypeMismatch);
        assert(pu("12345678901e3,") == hyperjson::Error::TypeMismatch);
        assert(pu("12ab,") == hyperjson::Error::InvalidSyntax);
        assert(pu("0.5,") == hyperjson::Error::TypeMismatch);
        assert(pu("7]") == hyperjson::Error::Ok && u == 7);
        for (const char* bad : {"[18446744073709551616]", "[1, 0123]"}) {
            hyperjson::PaddedBuffer buf(bad);
            assert(parser.scan(buf) == hyperjson::Error::Ok);
            hyperjson::Cursor c(parser.index);
            assert(c.for_each_u64_array([](uint64_t) {}) != hyperjson::Error::Ok);
        }
    });

    RUN_TEST("18. parse_double_fast is exact (20k random %.17g round-trips, 1M short decimals, edge cases)", {
        uint64_t s = 0x9E3779B97F4A7C15ULL;
        char txt[128] = {};  // the parser reads up to 32 bytes past a number: pad
        for (int i = 0; i < 20000; ++i) {
            s ^= s << 13; s ^= s >> 7; s ^= s << 17;
            double want;
            uint64_t bits = (s & 0x800FFFFFFFFFFFFFULL) | (uint64_t(1023 + int(s >> 52) % 40 - 20) << 52);
            std::memcpy(&want, &bits, 8);
            std::snprintf(txt, sizeof txt, "%.17g,", want);
            double got = 0;
            assert(hyperjson::detail::parse_double_fast(txt, got) == hyperjson::Error::Ok);
            assert(got == want);
        }
        // Short decimals (the Clinger path: 1-7 integer digits, 1-7 fraction digits, no exponent)
        // and their neighbours (8 digits on either side), against strtod, bit for bit, through
        // both parse_double_fast and parse_number.
        for (int i = 0; i < 1000000; ++i) {
            s ^= s << 13; s ^= s >> 7; s ^= s << 17;
            const int ni = 1 + int(s % 8), nf = 1 + int((s >> 3) % 8);
            uint64_t r = s >> 6;
            int k = 0;
            if (s >> 63) txt[k++] = '-';
            for (int j = 0; j < ni; ++j, r /= 10) txt[k++] = char('0' + (j == 0 && ni > 1 ? 1 + r % 9 : r % 10));
            if (((s >> 9) & 15) == 0) txt[k - 1] = '0';   // trailing zeros of the integer part
            if (ni == 1 && ((s >> 13) & 3) == 0) txt[k - 1] = '0';  // "0.xxx"
            txt[k++] = '.';
            s ^= s << 13; s ^= s >> 7; s ^= s << 17;
            r = s;
            for (int j = 0; j < nf; ++j, r /= 10) txt[k++] = char('0' + r % 10);
            txt[k++] = ',';
            txt[k] = 0;
            const double want = std::strtod(txt, nullptr);
            double got = -1;
            assert(hyperjson::detail::parse_double_fast(txt, got) == hyperjson::Error::Ok);
            assert(std::memcmp(&got, &want, 8) == 0);
            hyperjson::detail::Number n;
            assert(hyperjson::detail::parse_number(txt, n) == hyperjson::Error::Ok && n.kind == hyperjson::detail::NumKind::Double);
            assert(std::memcmp(&n.d, &want, 8) == 0);
            std::memset(txt, 0, 40);
        }
        double d = 0;
        auto pd = [&](std::string s) {  // pad: the parser reads up to 32 bytes from the start of a number
            s.append(64, ' ');
            return hyperjson::detail::parse_double_fast(s.c_str(), d);
        };
        assert(pd("0.30000000000000004,") == hyperjson::Error::Ok && d == 0.30000000000000004);
        assert(pd("1.7976931348623157e308,") == hyperjson::Error::Ok && d == 1.7976931348623157e308);
        assert(pd("1e999,") == hyperjson::Error::NumberOverflow);
        assert(pd("4.9406564584124654e-324,") == hyperjson::Error::Ok && d == 4.9406564584124654e-324);
        assert(pd("123456789012345678901234567890,") == hyperjson::Error::Ok && d == 1.2345678901234568e29);
        assert(pd("-0.0,") == hyperjson::Error::Ok && d == 0 && std::signbit(d));
        assert(pd("9999999.9999999,") == hyperjson::Error::Ok && d == 9999999.9999999);
        assert(pd("0.1,") == hyperjson::Error::Ok && d == 0.1);
        assert(pd("1.5e3,") == hyperjson::Error::Ok && d == 1500.0);
        assert(pd("1.5e,") == hyperjson::Error::InvalidSyntax);
        assert(pd("1.5.5,") == hyperjson::Error::InvalidSyntax);
        // strict grammar
        assert(pd("1.,") == hyperjson::Error::InvalidSyntax);
        assert(pd("1e,") == hyperjson::Error::InvalidSyntax);
        assert(pd("01.5,") == hyperjson::Error::InvalidSyntax);
        assert(pd("1.5x,") == hyperjson::Error::InvalidSyntax);
        assert(pd("-,") == hyperjson::Error::TypeMismatch);
    });

    RUN_TEST("19. Cursor rejects bad separators (',' and ':' are checked between tokens)", {
        auto walk_ok = [&](const char* json) {
            hyperjson::PaddedBuffer buf(json);
            if (parser.scan(buf) != hyperjson::Error::Ok) return false;
            hyperjson::Cursor c(parser.index);
            std::function<hyperjson::Error(hyperjson::Cursor&)> walk = [&](hyperjson::Cursor& v) -> hyperjson::Error {
                if (v.peek() == '{') return v.for_each_object([&](std::string_view, hyperjson::Cursor& x) { return walk(x); });
                if (v.peek() == '[') return v.for_each_array([&](hyperjson::Cursor& x) { return walk(x); });
                if (v.peek() == '"') { std::string_view s; return v.read_raw_string(s); }
                return v.skip_value();
            };
            return walk(c) == hyperjson::Error::Ok;
        };
        for (const char* good : {"[]", "{}", "[ 1 , 2 ]", "{\"a\" : 1 , \"b\":[{}],\"c\":\"x\"}", "[\"a\",\"\",{\"k\":\"v\"}]"})
            assert(walk_ok(good));
        for (const char* bad : {"[1 2]", "[1,]", "[,1]", "[,]", "{\"a\" 1}", "{\"a\":1,}", "{,}", "{\"a\"::1}",
                                "{\"a\":1 \"b\":2}", "[\"a\" \"b\"]", "[\"a\",,\"b\"]", "{\"a\":1,,\"b\":2}", "[\"a\":1]"})
            assert(!walk_ok(bad));
        hyperjson::PaddedBuffer fb("{\"a\":1 \"t\":2}");
        assert(parser.scan(fb) == hyperjson::Error::Ok);
        hyperjson::Cursor fc(parser.index);
        assert(fc.find_field("t") == hyperjson::Error::InvalidSyntax);
    });

    RUN_TEST("20. parse_sax: grammar edges, classes sharing a lookup bit, numbers across fast paths", {
        auto ok = [&](std::string_view json) {
            hyperjson::PaddedBuffer buf(json);
            hyperjson::detail::NullVisitor v;
            return parser.parse_sax(buf, v) == hyperjson::Error::Ok;
        };
        for (const char* good : {"[]", "{}", "0", "\"s\"", " [ 1 , {\"a\" : [ ] } ] ", "[\"*<,:\"]", "{\"\":\"\"}",
                                 "[-0.5,12.345678901234567,123456789012345,1e5,1.5E-3,999.999999999999999]"})
            assert(ok(good));
        for (const char* bad : {"[1*2]", "[*]", "{\"a\"<1}", "[1<]", "[1 2]", "[1,]", "{\"a\":1,}", "[\"a\":1]",
                                "{\"a\"}", "[}", "{]", "[1]]", "[1] 2", "\"a\" \"b\"", "[\"a\\x\"]", "[tru]",
                                "[truex]", "[1.]", "[01]", "[1.5x]", "[-]", "", "   ", "[", "{\"a\":"})
            assert(!ok(bad));
        assert(!ok(std::string_view("[\"a\x01\"]", 6)));  // control character inside a string
        assert(!ok(std::string_view("[\"a\tb\"]", 7)));
        assert(!ok(std::string_view("[1\x01]", 4)));      // control character outside a string
        // A string spanning several 64-byte blocks, and an event right at a block edge.
        assert(ok("[\"" + std::string(150, 'x') + "\"," + std::string(61, ' ') + "1]"));
    });


    // Visitor with exact integer callbacks and escape flags.
    struct TypedLog {
        std::string log;
        void on_object_begin() { log += "{"; }
        void on_object_end() { log += "}"; }
        void on_array_begin() { log += "["; }
        void on_array_end() { log += "]"; }
        void on_key(std::string_view k, bool esc) { log += "k:" + std::string(k) + (esc ? "!" : "") + ";"; }
        void on_string(std::string_view v, bool esc) { log += "s:" + std::string(v) + (esc ? "!" : "") + ";"; }
        void on_int64(int64_t v, const char*) { log += "i" + std::to_string(v) + ";"; }
        void on_uint64(uint64_t v, const char*) { log += "u" + std::to_string(v) + ";"; }
        void on_double(double v, const char*) { char b[40]; std::snprintf(b, sizeof b, "d%.17g;", v); log += b; }
        void on_bool(bool v) { log += v ? "T;" : "F;"; }
        void on_null() { log += "N;"; }
    };

    RUN_TEST("21. typed numbers are exact; string escape flags; Options", {
        TypedLog t;
        const char* doc = "[0,-0,7,-7,9223372036854775807,9223372036854775808,-9223372036854775808,-9223372036854775809,"
                          "18446744073709551615,18446744073709551616,1.5,1e3,12345678901234567890123]";
        assert(hyperjson::parse_sax(doc, t) == hyperjson::Error::Ok);
        assert(t.log == "[i0;d-0;i7;i-7;i9223372036854775807;u9223372036854775808;i-9223372036854775808;"
                        "d-9.2233720368547758e+18;u18446744073709551615;d1.8446744073709552e+19;d1.5;d1000;"
                        "d1.2345678901234568e+22;]");
        // Escape flags: per string, also across 64-byte block boundaries and for keys.
        TypedLog u;
        assert(hyperjson::parse_sax(R"({"a":"x","b\n":"y\"z","c":"\\"})", u) == hyperjson::Error::Ok);
        assert(u.log == R"({k:a;s:x;k:b\n!;s:y\"z!;k:c;s:\\!;})");
        for (size_t pad = 0; pad < 140; ++pad) {  // an escape, then plain strings, at every alignment
            std::string j = "[\"" + std::string(pad, 'x') + "\\n\",\"" + std::string(pad, 'y') + "\",\"" + std::string(70, 'z') + "\\t\"]";
            TypedLog v;
            assert(hyperjson::parse_sax(j, v) == hyperjson::Error::Ok);
            assert(v.log == "[s:" + std::string(pad, 'x') + "\\n!;s:" + std::string(pad, 'y') + ";s:" + std::string(70, 'z') + "\\t!;]");
        }
        // Options::validate_utf8
        hyperjson::Options lax;
        lax.validate_utf8 = false;
        const std::string bad_utf8("[\"\xff\xfe\"]");
        hyperjson::detail::NullVisitor nv;
        assert(hyperjson::parse_sax(bad_utf8, nv) == hyperjson::Error::InvalidUtf8);
        assert(hyperjson::parse_sax(bad_utf8, nv, lax) == hyperjson::Error::Ok);
        assert(hyperjson::validate(bad_utf8) == hyperjson::Error::InvalidUtf8);
    });

    RUN_TEST("22. nesting depth: limit, unlimited growth past 64-level groups, kinds restored", {
        hyperjson::detail::NullVisitor nv;
        auto nested = [](size_t n) { return std::string(n, '[') + std::string(n, ']'); };
        for (size_t n : {1, 2, 63, 64, 65, 66, 127, 128, 129, 192, 193, 500, 1023, 1024})
            assert(hyperjson::parse_sax(nested(n), nv) == hyperjson::Error::Ok);
        assert(hyperjson::parse_sax(nested(1025), nv) == hyperjson::Error::NestingTooDeep);
        hyperjson::Options deep;
        deep.max_depth = 200000;
        assert(hyperjson::parse_sax(nested(100000), nv, deep) == hyperjson::Error::Ok);
        assert(hyperjson::parse_sax(nested(200000), nv, deep) == hyperjson::Error::Ok);
        assert(hyperjson::parse_sax(nested(200001), nv, deep) == hyperjson::Error::NestingTooDeep);
        hyperjson::Options shallow;
        shallow.max_depth = 3;
        assert(hyperjson::parse_sax(nested(3), nv, shallow) == hyperjson::Error::Ok);
        assert(hyperjson::parse_sax(nested(4), nv, shallow) == hyperjson::Error::NestingTooDeep);
        // Alternating objects and arrays: every closer must match its opener, at every depth.
        auto mixed = [](size_t n, size_t wrong_level) {  // level 0 is the outermost
            std::string open, close;
            for (size_t i = 0; i < n; ++i) open += (i % 2 == 0) ? "[" : "{\"a\":";
            for (size_t i = n; i-- > 0;) {
                bool obj = (i % 2 == 1);
                if (i == wrong_level) obj = !obj;
                close += obj ? "}" : "]";
            }
            return open + "1" + close;
        };
        for (size_t n : {10, 63, 64, 65, 66, 129, 130, 300}) {
            assert(hyperjson::parse_sax(mixed(n, SIZE_MAX), nv) == hyperjson::Error::Ok);
            for (size_t w : {size_t(0), size_t(1), size_t(62), size_t(63), size_t(64), size_t(65), size_t(127), size_t(128), n - 1})
                if (w < n) assert(hyperjson::parse_sax(mixed(n, w), nv) == hyperjson::Error::InvalidSyntax);
        }
    });

    RUN_TEST("23. explain(): first error in document order, with position, line, column", {
        struct Case { std::string doc; hyperjson::Error code; size_t off, line, col; const char* msg; };
        const Case cases[] = {
            {"", hyperjson::Error::UnexpectedEnd, 0, 1, 1, "end of input"},
            {"[", hyperjson::Error::UnexpectedEnd, 1, 1, 2, "end of input"},
            {"[1,2,]", hyperjson::Error::InvalidSyntax, 5, 1, 6, "trailing comma"},
            {"{\"a\":1,}", hyperjson::Error::InvalidSyntax, 7, 1, 8, "trailing comma"},
            {"[1 2]", hyperjson::Error::InvalidSyntax, 3, 1, 4, "expected ',' or ']'"},
            {"{\"a\" 1}", hyperjson::Error::InvalidSyntax, 5, 1, 6, "expected ':'"},
            {"\"abc", hyperjson::Error::UnclosedString, 0, 1, 1, "unterminated string"},
            {"[\"a\tb\"]", hyperjson::Error::UnescapedControlChar, 3, 1, 4, "control character"},
            {"[01]", hyperjson::Error::InvalidSyntax, 2, 1, 3, "leading zeros"},
            {"[1.]", hyperjson::Error::InvalidSyntax, 3, 1, 4, "decimal point"},
            {"[-]", hyperjson::Error::InvalidSyntax, 2, 1, 3, "digit is required"},
            {"[1e]", hyperjson::Error::InvalidSyntax, 3, 1, 4, "exponent"},
            {"[tru]", hyperjson::Error::InvalidSyntax, 1, 1, 2, "invalid literal"},
            {"[truex]", hyperjson::Error::InvalidSyntax, 5, 1, 6, "after the literal"},
            {"{\"a\":1}x", hyperjson::Error::InvalidSyntax, 7, 1, 8, "after the document"},
            {"[\"\\ud800\"]", hyperjson::Error::InvalidSyntax, 2, 1, 3, "high surrogate"},
            {"[\"\\ude00\"]", hyperjson::Error::InvalidSyntax, 2, 1, 3, "low surrogate"},
            {"[\"\\x\"]", hyperjson::Error::InvalidSyntax, 2, 1, 3, "invalid escape"},
            {"[\"\\u12G4\"]", hyperjson::Error::InvalidSyntax, 2, 1, 3, "four hex digits"},
            {std::string("[\"a\xff\"]"), hyperjson::Error::InvalidUtf8, 3, 1, 4, "UTF-8"},
            {std::string("[\"\xed\xa0\x80\"]"), hyperjson::Error::InvalidUtf8, 2, 1, 3, "UTF-8"},
            {"{\n  \"a\": 1,\n  \"b\": ]\n}", hyperjson::Error::InvalidSyntax, 19, 3, 8, "expected a value"},
            {"[1e999]", hyperjson::Error::NumberOverflow, 1, 1, 2, "out of range"},
            {"{\"a\":1,\"b\"}", hyperjson::Error::InvalidSyntax, 10, 1, 11, "expected ':'"},
            {"[1,\n\n  2,\n  ?]", hyperjson::Error::InvalidSyntax, 12, 4, 3, "unexpected character"},
        };
        for (const Case& c : cases) {
            const hyperjson::ErrorInfo e = hyperjson::explain(c.doc);
            if (e.code != c.code || e.offset != c.off || e.line != c.line || e.column != c.col ||
                !std::strstr(e.message, c.msg)) {
                std::fprintf(stderr, "explain(%s): got code=%s off=%zu line=%zu col=%zu msg=\"%s\"; want code=%s off=%zu line=%zu col=%zu msg~\"%s\"\n",
                             c.doc.c_str(), hyperjson::error_name(e.code), e.offset, e.line, e.column, e.message,
                             hyperjson::error_name(c.code), c.off, c.line, c.col, c.msg);
                assert(false);
            }
            // The fast parser rejects the same document, and parse_sax_ex reports the same place.
            hyperjson::detail::NullVisitor nv;
            assert(hyperjson::parse_sax(c.doc, nv) != hyperjson::Error::Ok);
            const hyperjson::ErrorInfo x = hyperjson::parse_sax_ex(c.doc, nv);
            assert(x.code == e.code && x.offset == e.offset);
        }
        for (const char* ok : {"{}", "[]", "[1,2,{\"a\":[true,false,null,\"\\u00e9\"]}]", " \n\t1.5e-3 ", "\"s\""})
            assert(!hyperjson::explain(ok));
        hyperjson::Options shallow;
        shallow.max_depth = 2;
        const hyperjson::ErrorInfo d = hyperjson::explain("[[[1]]]", shallow);
        assert(d.code == hyperjson::Error::NestingTooDeep && d.offset == 2);
    });

#ifdef HJ_HAVE_MMAP
    RUN_TEST("24. in-place parsing reads at most 64 bytes past the end, never faults, and copies when unsafe", {
        const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
        const size_t pages = 4;
        char* base = static_cast<char*>(mmap(nullptr, page * pages, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
        assert(base != MAP_FAILED);
        // The last page is a guard: any read of it kills the process.
        assert(mprotect(base + page * (pages - 1), page, PROT_NONE) == 0);
        char* const guard = base + page * (pages - 1);
        std::memset(base, '9', page * (pages - 1));  // garbage after the document: digits that would extend a number

        auto place = [&](const std::string& doc, size_t gap) {  // doc ends gap bytes before the guard page
            char* start = guard - gap - doc.size();
            std::memset(start, '9', doc.size() + gap);
            std::memcpy(start, doc.data(), doc.size());
            return std::string_view(start, doc.size());
        };
        struct Sum { double sum = 0; size_t n = 0;
            void on_object_begin() { ++n; } void on_object_end() {} void on_array_begin() { ++n; } void on_array_end() {}
            void on_key(std::string_view) {} void on_string(std::string_view) { ++n; }
            void on_number(double v, const char*) { ++n; sum += v; } void on_bool(bool) { ++n; } void on_null() { ++n; } };
        // Sanitizer builds (and HYPERJSON_NO_OVERREAD) never read past the input: then can_overread is always false.
        const bool in_place_allowed = [&] { const std::string_view v = place("[1,2,3]", 1000); return hyperjson::detail::can_overread(v.data(), v.size()); }();
        const std::vector<std::string> docs = {
            "[1,2,3]", "{\"a\":1.5,\"b\":[true,false,null,\"x\"]}", "[123456789012345678,0.1234567890123456,1e-7]",
            "[\"\\ud83d\\ude00\",\"\\u00e9\\n\"]", "[1.234567890123456789012345]", "{\"a\":{\"b\":{\"c\":[1,[2,[3]]]}}}  \n",
            "123", "true", "\"abc\"", "  7  ", "[12345678.5]", "[-0.000001234567890123]"};
        for (const std::string& d : docs) {
            hyperjson::PaddedBuffer ref(d);
            Sum want;
            const hyperjson::Error we = hyperjson::Parser().parse_sax(ref, want);
            for (size_t gap : {size_t(0), size_t(1), size_t(10), size_t(63), size_t(64), size_t(65), size_t(100), size_t(1000)}) {
                const std::string_view v = place(d, gap);
                const bool in_place = hyperjson::detail::can_overread(v.data(), v.size());
                const char last = d[d.find_last_not_of(" \n")];
                assert(in_place == (in_place_allowed && (last == '}' || last == ']') && gap >= 64));
                Sum got;
                assert(hyperjson::parse_sax(v, got) == we);
                assert(got.n == want.n && got.sum == want.sum);
                assert(hyperjson::validate(v) == we);
                size_t hits = 0;
                const hyperjson::Error qe = hyperjson::query_path(v, {"a"}, [&](const char*) { ++hits; });
                assert(qe == we || (we == hyperjson::Error::Ok && qe == hyperjson::Error::Ok));
                hyperjson::Parser p;
                size_t fhits = 0;
                assert(p.fused_for_each_field(v, "a", [&](const char*) { ++fhits; }) == we);
                assert(fhits == hits);
            }
        }
        munmap(base, page * pages);
    });
#endif


    RUN_TEST("25. unescape(): every escape, \\u forms, surrogate pairs, NUL, all alignments", {
        auto dec = [](std::string_view raw) {
            std::string out(raw.size(), '\0');
            out.resize(hyperjson::unescape(raw, out.data()));
            return out;
        };
        assert(dec("a\\\"b\\\\c\\/d\\be\\ff\\ng\\rh\\ti") == std::string("a\"b\\c/d\be\ff\ng\rh\ti"));
        assert(dec("\\u0041\\u00e9\\u20ac\\u0000x") == std::string("A\xc3\xa9\xe2\x82\xac\0x", 8));
        assert(dec("\\ud83d\\ude00") == "\xf0\x9f\x98\x80");
        assert(dec("\\uD834\\uDD1E and \\u00E9") == "\xf0\x9d\x84\x9e and \xc3\xa9");
        assert(dec("\\\\u0041") == "\\u0041");  // an escaped backslash, then plain text
        assert(dec("plain") == "plain");
        assert(dec("") == "");
        std::string scratch;
        assert(hyperjson::unescape("no escapes", scratch).data() != scratch.data());  // returned as is
        assert(hyperjson::unescape("a\\nb", scratch) == "a\nb");
        // Reference decoder: byte by byte.
        auto ref = [](std::string_view raw) {
            std::string o;
            for (size_t i = 0; i < raw.size(); ++i) {
                if (raw[i] != '\\') { o += raw[i]; continue; }
                const char c = raw[++i];
                switch (c) {
                    case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break;
                    case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                    case 'u': {
                        auto hex = [&](size_t k) { return static_cast<uint32_t>(std::stoul(std::string(raw.substr(k, 4)), nullptr, 16)); };
                        uint32_t cp = hex(i + 1);
                        i += 4;
                        if (cp >= 0xD800 && cp < 0xDC00) { cp = 0x10000 + ((cp - 0xD800) << 10) + (hex(i + 3) - 0xDC00); i += 6; }
                        char b[4]; size_t n;
                        if (cp < 0x80) { b[0] = char(cp); n = 1; }
                        else if (cp < 0x800) { b[0] = char(0xC0 | cp >> 6); b[1] = char(0x80 | (cp & 63)); n = 2; }
                        else if (cp < 0x10000) { b[0] = char(0xE0 | cp >> 12); b[1] = char(0x80 | (cp >> 6 & 63)); b[2] = char(0x80 | (cp & 63)); n = 3; }
                        else { b[0] = char(0xF0 | cp >> 18); b[1] = char(0x80 | (cp >> 12 & 63)); b[2] = char(0x80 | (cp >> 6 & 63)); b[3] = char(0x80 | (cp & 63)); n = 4; }
                        o.append(b, n);
                        break;
                    }
                    default: o += c;  // " \ /
                }
            }
            return o;
        };
        const char* pieces[] = {"x", "hello", "\\n", "\\\"", "\\\\", "\\/", "\\u00e9", "\\u20AC", "\\ud83d\\ude00", "\\u0000", "\\t", "\xc3\xa9", "\xf0\x9f\x98\x80"};
        uint64_t rng = 88172645463325252ULL;
        auto rnd = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; };
        for (int it = 0; it < 20000; ++it) {
            std::string raw;
            const size_t n = rnd() % 30;
            for (size_t k = 0; k < n; ++k) {
                raw += pieces[rnd() % (sizeof pieces / sizeof *pieces)];
                if (rnd() % 7 == 0) raw += std::string(rnd() % 70, 'z');  // runs that cross 16/32/64-byte boundaries
            }
            assert(dec(raw) == ref(raw));
            hyperjson::PaddedBuffer q("[\"" + raw + "\"]");
            hyperjson::detail::NullVisitor nv;
            assert(hyperjson::Parser().parse_sax(q, nv) == hyperjson::Error::Ok);  // every generated string is valid JSON
        }
    });


    RUN_TEST("26. lenient options: comments, trailing commas, NaN/Infinity, invalid unicode (strict stays strict)", {
        hyperjson::detail::NullVisitor nv;
        auto ok = [&](std::string_view j, hyperjson::Options o) { return hyperjson::parse_sax(j, nv, o) == hyperjson::Error::Ok; };
        hyperjson::Options strict, c, t, n, u;
        c.allow_comments = true; t.allow_trailing_commas = true; n.allow_nan_inf = true; u.allow_invalid_unicode = true;
        // comments
        for (const char* g : {"[1,/*c*/2]", "// c\n[1]", "[1] // c", "[1] /* c */", "[1/**/,2]", "{/**/\"a\"/**/:/**/1/**/}", "/*/ 1 */ 2", "1//c", "[//\n1]", "[\"//not a comment\",\"/*nor this*/\"]"}) {
            assert(ok(g, c));
            if (std::string_view(g).find("not a comment") == std::string_view::npos) assert(!ok(g, strict));
        }
        for (const char* b : {"[1] /* c", "[1,2 /", "/[1]", "[1/*x*/2]", "/**/", "[1] /"}) assert(!ok(b, c));
        // the text after a comment keeps its offsets: errors are reported where they are in the original
        assert(hyperjson::explain("/* c */ [1,]", c).offset == 11);
        hyperjson::Document d;
        assert(d.parse("{\"a\": /* x */ [1, 2 // y\n]}", c) == hyperjson::Error::Ok && d.root()["a"].size() == 2);
        // trailing commas
        for (const char* g : {"[1,]", "[1,2,]", "{\"a\":1,}", "[ 1 , ]", "{\"a\":[1,],}", "[]", "{}"}) assert(ok(g, t));
        for (const char* b : {"[,]", "[,1]", "{,}", "{\"a\":1,,}", "[1,,]", "{\"a\",}", "[1 2,]"}) assert(!ok(b, t));
        assert(!ok("[1,]", strict) && !ok("{\"a\":1,}", strict));
        // NaN and the infinities
        struct Sp { const char* text; bool nan; double v; };
        for (const Sp& sp : {Sp{"NaN", true, 0}, Sp{"nan", true, 0}, Sp{"-nan", true, 0}, Sp{"nAn", true, 0}, Sp{"Infinity", false, INFINITY}, Sp{"-Infinity", false, -INFINITY},
                             Sp{"inf", false, INFINITY}, Sp{"-inf", false, -INFINITY}, Sp{"INF", false, INFINITY}, Sp{"1e999", false, INFINITY}, Sp{"-1e999", false, -INFINITY}}) {
            hyperjson::Document sd;
            assert(sd.parse(std::string("[") + sp.text + "]", n) == hyperjson::Error::Ok);
            const double got = sd.root()[0].as_double();
            assert(sp.nan ? std::isnan(got) : got == sp.v);
            assert(!ok(std::string("[") + sp.text + "]", strict));
        }
        for (const char* b : {"+nan", "+inf", "+Infinity", "infinit", "infinityx", "nanx", "[Infinity-]", "nul", "n", "-n", "i", "[nan", "-", "+1"}) assert(!ok(b, n));
        // invalid unicode: raw bad UTF-8 and control characters in strings; a lone surrogate escape is still an error
        assert(ok(std::string("[\"\xff\xfe\"]"), u) && ok(std::string("[\"a\x01\"]"), u) && ok(std::string("[\"\xed\xa0\x80\"]"), u));
        assert(!ok(std::string("[\"\xff\"]"), strict) && !ok(std::string("[\"a\x01\"]"), strict));
        assert(!ok("[\"\\ud800\"]", u) && !ok("[\"\\udc00\"]", u) && !ok(std::string("\xff[1]"), u));
        // NaN and Infinity round trip through the writer when asked
        hyperjson::Document rt;
        assert(rt.parse("[NaN,Infinity,-Infinity,1.5]", n) == hyperjson::Error::Ok);
        hyperjson::WriteOptions wo;
        assert(rt.to_string(wo).empty());                       // not valid JSON: refused by default
        wo.allow_nan_inf = true;
        assert(rt.to_string(wo) == "[NaN,Infinity,-Infinity,1.5]");
        wo.allow_nan_inf = false; wo.nan_inf_as_null = true;
        assert(rt.to_string(wo) == "[null,null,null,1.5]");
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
