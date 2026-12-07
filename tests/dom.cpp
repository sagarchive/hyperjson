/**
 * tests/dom.cpp — the tree: access, iteration, JSON Pointer, hash index, serialization, and a
 * structural comparison with yyjson on every corpus file.
 *   build: make test-dom
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_dom.hpp"
#include "yyjson.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

static int g_passed = 0;
#define RUN_TEST(name, ...) do { __VA_ARGS__; ++g_passed; std::cout << "  [PASS] " << name << "\n"; } while (0)

using namespace hyperjson;

// Structural equality of a hyperjson Value and a yyjson value (integers by exact value,
// doubles bit for bit, object members in order).
static bool same(const Value& v, yyjson_val* y, std::string& why) {
    switch (v.type()) {
        case Type::Null: if (!yyjson_is_null(y)) { why = "null"; return false; } return true;
        case Type::Bool: if (!yyjson_is_bool(y) || yyjson_get_bool(y) != v.as_bool()) { why = "bool"; return false; } return true;
        case Type::Int64: {
            int64_t i = 0;
            v.get_int64(i);
            if (yyjson_is_sint(y) ? yyjson_get_sint(y) == i : (yyjson_is_uint(y) && i >= 0 && yyjson_get_uint(y) == uint64_t(i))) return true;
            why = "int64";
            return false;
        }
        case Type::UInt64: {
            uint64_t u = 0;
            v.get_uint64(u);
            if (!yyjson_is_uint(y) || yyjson_get_uint(y) != u) { why = "uint64"; return false; }
            return true;
        }
        case Type::Double: {
            const double d = v.as_double();
            if (yyjson_is_real(y)) {
                const double e = yyjson_get_real(y);
                if (std::memcmp(&d, &e, 8) == 0) return true;
            } else if (d == 0 && yyjson_is_int(y) && yyjson_get_int(y) == 0) {
                return true;  // "-0": hyperjson keeps the sign, yyjson reads the integer 0
            }
            why = "double";
            return false;
        }
        case Type::String: {
            const std::string_view s = v.as_string();
            if (!yyjson_is_str(y) || std::string_view(yyjson_get_str(y), yyjson_get_len(y)) != s) { why = "string"; return false; }
            return true;
        }
        case Type::Array: {
            if (!yyjson_is_arr(y) || yyjson_arr_size(y) != v.size()) { why = "array size"; return false; }
            yyjson_arr_iter it = yyjson_arr_iter_with(y);
            for (Value e : v.array()) { if (!same(e, yyjson_arr_iter_next(&it), why)) return false; }
            return true;
        }
        case Type::Object: {
            if (!yyjson_is_obj(y) || yyjson_obj_size(y) != v.size()) { why = "object size"; return false; }
            yyjson_obj_iter it = yyjson_obj_iter_with(y);
            for (Member m : v.object()) {
                yyjson_val* k = yyjson_obj_iter_next(&it);
                if (std::string_view(yyjson_get_str(k), yyjson_get_len(k)) != m.key) { why = "key"; return false; }
                if (!same(m.value, yyjson_obj_iter_get_val(k), why)) return false;
            }
            return true;
        }
    }
    return false;
}

int main(int argc, char** argv) {
    const std::string datadir = argc > 1 ? argv[1] : "data";
    std::cout << "=== hyperjson DOM tests (ISA " << detail::Isa::name << ") ===\n";

    RUN_TEST("1. scalars, types and exact numbers", {
        Document d;
        assert(d.parse(R"([null,true,false,0,-1,36028797018963967,36028797018963968,-36028797018963968,-36028797018963969,
                           9223372036854775807,9223372036854775808,18446744073709551615,1.5,-0.0,1e300,"x","a\nb\u00e9"])") == Error::Ok);
        const Value a = d.root();
        assert(a.is_array() && a.size() == 17);
        assert(a[0].is_null() && a[1].as_bool() && !a[2].as_bool(1) && a[2].is_bool());
        int64_t i;
        assert(a[3].get_int64(i) == Error::Ok && i == 0 && a[3].type() == Type::Int64);
        assert(a[4].get_int64(i) == Error::Ok && i == -1);
        assert(a[5].get_int64(i) == Error::Ok && i == 36028797018963967LL);          // 2^55 - 1: still a one-word integer
        assert(a[6].get_int64(i) == Error::Ok && i == 36028797018963968LL);          // 2^55: needs two words
        assert(a[7].get_int64(i) == Error::Ok && i == -36028797018963968LL);
        assert(a[8].get_int64(i) == Error::Ok && i == -36028797018963969LL);
        assert(a[9].get_int64(i) == Error::Ok && i == INT64_MAX);
        uint64_t u;
        assert(a[10].type() == Type::UInt64 && a[10].get_uint64(u) == Error::Ok && u == 9223372036854775808ULL && a[10].get_int64(i) == Error::NumberOverflow);
        assert(a[11].get_uint64(u) == Error::Ok && u == UINT64_MAX);
        assert(a[3].get_uint64(u) == Error::Ok && u == 0 && a[4].get_uint64(u) == Error::NumberOverflow);
        double x;
        assert(a[12].type() == Type::Double && a[12].get_double(x) == Error::Ok && x == 1.5);
        assert(a[13].get_double(x) == Error::Ok && x == 0 && std::signbit(x));
        assert(a[14].as_double() == 1e300 && a[4].as_double() == -1.0 && a[3].get_int64(i) == Error::Ok);
        std::string_view sv;
        assert(a[15].get_string(sv) == Error::Ok && sv == "x");
        assert(a[16].get_string(sv) == Error::Ok && sv == "a\nb\xc3\xa9");  // decoded
        assert(a[0].get_int64(i) == Error::TypeMismatch && a[15].get_double(x) == Error::TypeMismatch);
        assert(!a[17].valid() && !a[0][0].valid() && !a["k"].valid());
        assert(a[15].as_int64(42) == 42);
    });

    RUN_TEST("2. objects: lookup, order, duplicates, iteration, sizes", {
        Document d;
        assert(d.parse(R"({"a":1,"b":[1,2,{"c":"deep"}],"a":2,"esc\n":"v","":0,"n":{}})") == Error::Ok);
        const Value o = d.root();
        assert(o.is_object() && o.size() == 6);
        assert(o["a"].as_int64() == 1);                    // the first of two
        assert(o["b"][2]["c"].as_string() == "deep");
        assert(o["esc\n"].as_string() == "v");             // key decoded
        assert(o[""].as_int64(-1) == 0);
        assert(o["n"].is_object() && o["n"].size() == 0 && !o["missing"].valid());
        std::string keys;
        for (Member m : o.object()) keys += std::string(m.key) + ",";
        assert(keys == "a,b,a,esc\n,,n,");
        size_t n = 0;
        for (Value e : o["b"].array()) { (void)e; ++n; }
        assert(n == 3 && o["b"].size() == 3 && o["b"].array().size() == 3);
        assert(o.to_string() == R"({"a":1,"b":[1,2,{"c":"deep"}],"a":2,"esc\n":"v","":0,"n":{}})");
    });

    RUN_TEST("3. JSON Pointer (RFC 6901)", {
        Document d;
        assert(d.parse(R"({"foo":["bar","baz"],"":0,"a/b":1,"c%d":2,"e^f":3,"g|h":4,"i\\j":5,"k\"l":6," ":7,"m~n":8})") == Error::Ok);
        const Value r = d.root();
        assert(r.at_pointer("").is_object());
        assert(r.at_pointer("/foo").is_array() && r.at_pointer("/foo/0").as_string() == "bar" && r.at_pointer("/foo/1").as_string() == "baz");
        assert(r.at_pointer("/").as_int64(-1) == 0);
        assert(r.at_pointer("/a~1b").as_int64() == 1 && r.at_pointer("/m~0n").as_int64() == 8);
        assert(r.at_pointer("/c%d").as_int64() == 2 && r.at_pointer("/e^f").as_int64() == 3 && r.at_pointer("/g|h").as_int64() == 4);
        assert(r.at_pointer("/i\\j").as_int64() == 5 && r.at_pointer("/k\"l").as_int64() == 6 && r.at_pointer("/ ").as_int64() == 7);
        assert(!r.at_pointer("/foo/2").valid() && !r.at_pointer("/foo/01").valid() && !r.at_pointer("/foo/-").valid() && !r.at_pointer("/foo/x").valid());
        assert(!r.at_pointer("foo").valid() && !r.at_pointer("/nope").valid() && !r.at_pointer("/foo/0/x").valid() && !r.at_pointer("/m~2").valid());
    });

    RUN_TEST("4. hash index gives the same answers as the linear scan", {
        std::string j = "{";
        for (int i = 0; i < 200; ++i) j += (i ? "," : "") + std::string("\"key") + std::to_string(i) + "\":" + std::to_string(i);
        j += ",\"key5\":-5,\"long_" + std::string(70, 'x') + "\":\"L\",\"nested\":{";
        for (int i = 0; i < 40; ++i) j += (i ? "," : "") + std::string("\"n") + std::to_string(i) + "\":[" + std::to_string(i) + "]";
        j += "}}";
        Document d;
        assert(d.parse(j) == Error::Ok);
        std::vector<std::string> keys;
        for (int i = 0; i < 220; ++i) keys.push_back("key" + std::to_string(i));
        keys.push_back("long_" + std::string(70, 'x')); keys.push_back("nested"); keys.push_back("zzz"); keys.push_back("");
        std::vector<int64_t> before;
        for (auto& k : keys) before.push_back(d.root()[k].valid() ? (d.root()[k].is_number() ? d.root()[k].as_int64() : 7777) : -9999);
        d.build_index(16);
        for (size_t i = 0; i < keys.size(); ++i) {
            const Value v = d.root()[keys[i]];
            assert(before[i] == (v.valid() ? (v.is_number() ? v.as_int64() : 7777) : -9999));
        }
        assert(d.root()["key5"].as_int64() == 5);          // the first duplicate wins
        assert(d.root()["nested"]["n39"][0].as_int64() == 39 && !d.root()["nested"]["n40"].valid());
    });

    RUN_TEST("5. serialization: compact, pretty, escapes, long strings, options", {
        Document d;
        assert(d.parse(R"( { "a" : [ 1 , 2.50 , "x\ty" , null ] , "é" : "\u00e9\ud83d\ude00" , "e" : [ ] } )") == Error::Ok);
        assert(d.to_string() == "{\"a\":[1,2.5,\"x\\ty\",null],\"\xc3\xa9\":\"\xc3\xa9\xf0\x9f\x98\x80\",\"e\":[]}");
        assert(d.to_string({2}) == "{\n  \"a\": [\n    1,\n    2.5,\n    \"x\\ty\",\n    null\n  ],\n  \"\xc3\xa9\": \"\xc3\xa9\xf0\x9f\x98\x80\",\n  \"e\": []\n}");
        WriteOptions ascii;
        ascii.escape_unicode = true;
        assert(d.to_string(ascii) == "{\"a\":[1,2.5,\"x\\ty\",null],\"\\u00e9\":\"\\u00e9\\ud83d\\ude00\",\"e\":[]}");
        const std::string big(3000000, 'q');  // longer than one string word can describe
        Document l;
        assert(l.parse("[\"" + big + "\",\"" + big + "\\n\"]") == Error::Ok);
        assert(l.root()[0].as_string() == big && l.root()[1].as_string() == big + "\n");
        assert(l.to_string() == "[\"" + big + "\",\"" + big + "\\n\"]");
        Document one;
        assert(one.parse("  42 ") == Error::Ok && one.to_string() == "42" && one.root().as_int64() == 42);
        assert(Document().root().valid() == false);
    });

    RUN_TEST("6. errors leave the Document empty; limits; move semantics", {
        Document d;
        assert(d.parse("[1,") != Error::Ok && d.empty());
        assert(d.parse("[1,2]") == Error::Ok && !d.empty());
        Options shallow;
        shallow.max_depth = 2;
        assert(d.parse("[[[1]]]", shallow) == Error::NestingTooDeep && d.empty());
        Document e;
        assert(e.parse(R"({"k":[1,2,3]})") == Error::Ok);
        Document m = std::move(e);
        assert(m.root()["k"][2].as_int64() == 3);
        Document m2;
        m2 = std::move(m);
        assert(m2.root()["k"].size() == 3);
        PaddedBuffer pb(std::string_view("[\"borrowed\"]"));
        Document b;
        assert(b.parse_borrowed(pb) == Error::Ok && b.root()[0].as_string() == "borrowed");
        assert(b.root()[0].as_string().data() >= pb.data() && b.root()[0].as_string().data() < pb.data() + pb.size());  // points into the caller's buffer
        Document adopted;
        assert(adopted.parse(PaddedBuffer(std::string_view("{\"a\":\"b\"}"))) == Error::Ok && adopted.root()["a"].as_string() == "b");
    });

    RUN_TEST("7. every corpus file: same structure as yyjson, and serialization round-trips", {
        size_t files = 0;
        std::vector<std::filesystem::path> paths;
        for (const char* sub : {"", "/gen"}) {
            std::error_code ec;
            for (auto& e : std::filesystem::directory_iterator(datadir + sub, ec)) {
                if (e.path().extension() == ".json") paths.push_back(e.path());
            }
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& p : paths) {
            std::ifstream f(p, std::ios::binary);
            std::stringstream ss;
            ss << f.rdbuf();
            const std::string raw = ss.str();
            Document d;
            if (d.parse(raw) != Error::Ok) { std::fprintf(stderr, "parse failed: %s\n", p.c_str()); assert(false); }
            yyjson_doc* y = yyjson_read(raw.data(), raw.size(), 0);
            assert(y);
            std::string why;
            if (!same(d.root(), yyjson_doc_get_root(y), why)) { std::fprintf(stderr, "%s: tree differs (%s)\n", p.c_str(), why.c_str()); assert(false); }
            // round trip: write, parse the output with yyjson, compare again; and writing is stable
            const std::string out = d.to_string();
            yyjson_doc* y2 = yyjson_read(out.data(), out.size(), 0);
            assert(y2);
            if (!same(d.root(), yyjson_doc_get_root(y2), why)) { std::fprintf(stderr, "%s: written text differs (%s)\n", p.c_str(), why.c_str()); assert(false); }
            Document d2;
            assert(d2.parse(out) == Error::Ok && d2.to_string() == out);
            const std::string pretty = d.to_string({2});
            Document d3;
            assert(d3.parse(pretty) == Error::Ok && d3.to_string() == out);
            yyjson_doc_free(y);
            yyjson_doc_free(y2);
            ++files;
        }
        assert(files >= 20);
        std::cout << "         (" << files << " files)\n";
    });

    RUN_TEST("8. strings with escapes decode lazily: same text, many threads, tape bound holds", {
        // many escaped strings, all read for the first time by 8 threads at once
        std::string text = "[";
        for (int i = 0; i < 2000; ++i) { if (i) text += ','; text += "\"line" + std::to_string(i) + "\\n\\u00e9\\ud83d\\ude00\\\"q\\\"\""; }
        text += "]";
        Document d;
        assert(d.parse(text) == Error::Ok);
        const size_t before = d.memory_usage();
        std::vector<std::thread> ts;
        std::vector<size_t> sums(8, 0);
        for (int t = 0; t < 8; ++t) ts.emplace_back([&, t] {
            for (int rep = 0; rep < 3; ++rep)
                for (size_t i = 0; i < 2000; ++i) {
                    const std::string_view v = d.root()[i].as_string();
                    const std::string want = "line" + std::to_string(i) + "\n\xc3\xa9\xf0\x9f\x98\x80\"q\"";
                    if (v != want) std::abort();
                    sums[t] += v.size();
                }
        });
        for (auto& t : ts) t.join();
        for (int t = 1; t < 8; ++t) assert(sums[t] == sums[0]);
        assert(d.memory_usage() > before);                      // decoding is paid for on first read
        // writing decodes and re-escapes
        Document e;
        assert(e.parse(d.to_string()) == Error::Ok && e.root()[1999].as_string() == d.root()[1999].as_string());
        // the tape never needs more words than the input has bytes (it is allocated with no checks)
        const char* worst[] = {"[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]", "[1e1,1e1,1e1,1e1,1e1,1e1,1e1,1e1]", "[\"\\n\",\"\\n\",\"\\n\",\"\\n\"]",
                              "[-0,-0,-0,-0,-0,-0,-0,-0,-0]", "[18446744073709551615,-9223372036854775808,1.5e300]", "{\"a\":{\"b\":{\"c\":[{}]}}}", "0", "\"\\u0041\"", "-0"};
        for (const char* w : worst) { Document x; assert(x.parse(std::string_view(w)) == Error::Ok); assert(x.tape_words() <= std::strlen(w) + 2); }
    });

    RUN_TEST("9. the compact writer's size bound: worst-case expansions, write(&len) matches to_string", {
        // each of these grows the most per input byte; the writer sizes its buffer once (6 bytes
        // per input byte) and checks nothing per element, so ASan runs of this test guard the bound
        std::string big1 = "[", big2 = "[", big3 = "[";
        for (int i = 0; i < 5000; ++i) { if (i) { big1 += ','; big2 += ','; big3 += ','; } big1 += "1e20"; big2 += "-0"; big3 += "\"\\/\\u00e9\\ud83d\\ude00\""; }
        big1 += "]"; big2 += "]"; big3 += "]";
        std::string ctl = "[\"";
        for (int i = 0; i < 4000; ++i) ctl += static_cast<char>(1 + i % 31);
        ctl += "\xff\xfe\"]";
        WriteOptions uni;
        uni.escape_unicode = true;
        uni.escape_slash = true;
        Options lenient;
        lenient.allow_invalid_unicode = true;
        lenient.allow_nan_inf = true;
        WriteOptions nan;
        nan.allow_nan_inf = true;
        struct C { std::string text; Options in; WriteOptions out; };
        const C cases[] = {{big1, {}, {}}, {big2, {}, {}}, {big3, {}, uni}, {ctl, lenient, uni}, {"1e20", {}, {}}, {"-0", {}, {}},
                           {"[inf,-inf,nan]", lenient, nan}, {"{}", {}, {}}, {"[[],{},[[]],{\"a\":{}}]", {}, {}}, {"\"\"", {}, {}}};
        for (const C& c : cases) {
            Document d;
            assert(d.parse(c.text, c.in) == Error::Ok);
            const std::string a = d.root().to_string(c.out);
            size_t len = 0;
            char* b = d.root().write(&len, c.out);
            assert(b && len == a.size() && std::memcmp(a.data(), b, len) == 0 && b[len] == '\0');
            assert(a.size() <= 6 * c.text.size() + 64);
            std::free(b);
        }
        Document d;
        assert(d.parse("[1e20,\"x\"]") == Error::Ok && d.root().to_string() == "[100000000000000000000.0,\"x\"]");
        assert(d.root()[1].to_string() == "\"x\"");      // a subtree
        Value none;
        Error e = Error::Ok;
        size_t len = 7;
        assert(none.write(&len, {}, &e) == nullptr && len == 0 && e == Error::TypeMismatch);
    });

    RUN_TEST("10. original_numbers: every corpus file without escapes writes back as its minified input", {
        size_t files = 0;
        for (const char* sub : {"", "/gen"}) {
            std::error_code ec;
            for (auto& e : std::filesystem::directory_iterator(datadir + sub, ec)) {
                if (e.path().extension() != ".json") continue;
                std::ifstream f(e.path(), std::ios::binary);
                std::stringstream ss;
                ss << f.rdbuf();
                const std::string raw = ss.str();
                if (raw.find('\\') != std::string::npos) continue;   // escapes are rewritten in canonical form
                Document d;
                assert(d.parse(raw) == Error::Ok);
                WriteOptions o;
                o.original_numbers = true;
                Parser mp;
                std::string mini(raw.size(), '\0');
                size_t ml = 0;
                assert(mp.minify(raw.data(), raw.size(), mini.data(), ml) == Error::Ok);
                mini.resize(ml);
                assert(d.root().to_string(o) == mini);
                ++files;
            }
        }
        // a number right before each terminator, and at the very end of the input
        for (const char* j : {"[1,-0.5e+10]", "{\"a\":12345678901234567890}", "[1.25 ,2\t,3\n]", "-1.5e-300", "7"}) {
            Document d;
            assert(d.parse(j) == Error::Ok);
            WriteOptions o;
            o.original_numbers = true;
            std::string want;
            for (const char* c = j; *c; ++c) if (*c != ' ' && *c != '\t' && *c != '\n') want += *c;
            assert(d.root().to_string(o) == want);
        }
        assert(files >= 10);
    });

    RUN_TEST("11. writing past 64 levels: objects and arrays alternate, each parent resumes as its own kind", {
        // Level i is {"k":<child>,"z":i} or [<child>,i], so after every child the writer must know
        // again whether its parent is an object; the first 64 levels and the deeper ones are kept
        // in different places.
        for (int depth : {1, 63, 64, 65, 66, 128, 300}) {
            std::string j = "0";
            for (int i = depth - 1; i >= 0; --i) {
                const std::string n = std::to_string(i);
                j = i % 2 == 0 ? "{\"k\":" + j + ",\"z\":" + n + "}" : "[" + j + "," + n + "]";
            }
            Document d;
            Options o;
            o.max_depth = 1000;
            assert(d.parse(j, o) == Error::Ok);
            assert(d.root().to_string() == j);
            size_t len = 0;
            char* w = d.root().write(&len);
            assert(w && std::string_view(w, len) == j);
            std::free(w);
            WriteOptions pretty;
            pretty.indent = 2;
            Document back;
            assert(back.parse(d.root().to_string(pretty), o) == Error::Ok && back.root().to_string() == j);
        }
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
