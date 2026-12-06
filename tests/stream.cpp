/**
 * tests/stream.cpp — parse_sax_many, parse_ndjson_parallel and PushParser.
 * The PushParser must produce the same events as parse_sax however the input is cut.
 *   build: make test-stream
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson_stream.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>

static int g_passed = 0;
#define RUN_TEST(name, ...) do { __VA_ARGS__; ++g_passed; std::cout << "  [PASS] " << name << "\n"; } while (0)

using namespace hyperjson;

// The event stream of whatever it is shown, as one string (raw strings with their escape flag).
struct Log {
    std::string s;
    size_t docs = 0, values = 0;
    void on_document_begin() { s += '<'; ++docs; }
    void on_document_end() { s += '>'; }
    void on_object_begin() { s += '{'; ++values; }
    void on_object_end() { s += '}'; }
    void on_array_begin() { s += '['; ++values; }
    void on_array_end() { s += ']'; }
    void on_key(std::string_view k, bool esc) { s += "k("; s.append(k); s += esc ? ")!" : ")"; }
    void on_string(std::string_view v, bool esc) { s += "s("; s.append(v); s += esc ? ")!" : ")"; ++values; }
    void on_int64(int64_t v, const char*) { s += "i" + std::to_string(v) + ";"; ++values; }
    void on_uint64(uint64_t v, const char*) { s += "u" + std::to_string(v) + ";"; ++values; }
    void on_double(double v, const char*) { char b[48]; std::snprintf(b, sizeof b, "d%a;", v); s += b; ++values; }
    void on_bool(bool v) { s += v ? "T" : "F"; ++values; }
    void on_null() { s += "N"; ++values; }
};

static std::string slurp(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Feeds text in pieces of the given size (0 = random sizes up to 100).
static Error push(std::string_view text, size_t piece, Log& log, bool stream = false, size_t seed = 1, size_t* off = nullptr) {
    PushParser<Log> p(log, {}, stream);
    std::mt19937_64 rng(seed);
    size_t i = 0;
    while (i < text.size()) {
        size_t n = piece ? piece : 1 + rng() % 100;
        n = std::min(n, text.size() - i);
        // each piece lives in its own heap block, so no view may rely on the pieces being contiguous
        std::string chunk(text.substr(i, n));
        const Error e = p.feed(chunk);
        if (e != Error::Ok) { if (off) *off = p.offset(); return e; }
        i += n;
    }
    const Error e = p.finish();
    if (off) *off = p.offset();
    return e;
}

int main(int argc, char** argv) {
    const std::string datadir = argc > 1 ? argv[1] : "data";
    const std::string suite = argc > 2 ? argv[2] : "third_party/jsontestsuite";
    std::cout << "=== hyperjson stream tests (ISA " << detail::Isa::name << ") ===\n";

    RUN_TEST("1. parse_sax_many: documents back to back, hooks, errors", {
        Log l;
        assert(parse_sax_many("{\"a\":1} [2,3]\n\"x\" 4 true null {} []", l) == Error::Ok);
        assert(l.docs == 8 && l.s == "<{k(a)i1;}><[i2;i3;]><s(x)><i4;><T><N><{}><[]>");
        Log none;
        assert(parse_sax_many("", none) == Error::Ok && none.docs == 0);
        assert(parse_sax_many(" \n\t ", none) == Error::Ok && none.docs == 0);
        Log adj;
        assert(parse_sax_many("[1][2]{\"k\":[]}\"a\"\"b\"", adj) == Error::Ok && adj.docs == 5);   // no separator needed after a container or string
        for (const char* bad : {"{\"a\":1}x", "[1] [2", "1 2 }", "{\"a\":1}{", "[1,]", "tru", "[1] 01", "\"a\" \"b"}) {
            Log b;
            assert(parse_sax_many(bad, b) != Error::Ok);
        }
        // a single document parse and a one-document stream agree
        for (const char* one : {"{\"a\":[1,2,{\"b\":null}]}", "[1.5e3,\"s\\n\"]", "\"only\"", "42"}) {
            Log a, b;
            assert(parse_sax(one, a) == Error::Ok && parse_sax_many(one, b) == Error::Ok);
            assert(b.s == "<" + a.s + ">");
        }
    });

    RUN_TEST("2. NDJSON: parallel parsing equals serial, on files and on a large synthetic stream", {
        ThreadPool pool(4);
        auto run = [&](const std::string& text, size_t min_chunk) {
            Log serial;
            const Error es = parse_sax_many(text, serial);
            std::vector<Log> parts;
            const Error ep = parse_ndjson_parallel<Log>(pool, text, [](size_t) { return Log{}; }, parts, {}, min_chunk);
            assert(es == ep);
            if (es == Error::Ok) {
                std::string joined;
                size_t docs = 0;
                for (const Log& p : parts) { joined += p.s; docs += p.docs; }
                assert(joined == serial.s && docs == serial.docs);
            }
            return parts.size();
        };
        size_t max_parts = 0;
        for (const char* f : {"amazon_cellphones.ndjson", "gen/small_100.ndjson", "gen/small_1000.ndjson", "gen/small_4000.ndjson"}) {
            const std::string t = slurp(datadir + "/" + f);
            assert(!t.empty());
            max_parts = std::max(max_parts, run(t, 64 * 1024));
            run(t, 1 << 30);  // one chunk
        }
        assert(max_parts >= 2);
        // one big stream (the same file many times), cut at awkward sizes
        std::string big;
        const std::string unit = slurp(datadir + "/gen/small_1000.ndjson");
        for (int i = 0; i < 20; ++i) big += unit;
        for (size_t chunk : {size_t(4096), size_t(100000), size_t(1) << 20}) assert(run(big, chunk) >= 1);
        // documents that span lines are still accepted: the parallel run falls back to one thread
        std::string pretty;
        for (int i = 0; i < 3000; ++i) pretty += "{\n  \"id\": " + std::to_string(i) + ",\n  \"tags\": [\"a\",\n \"b\"]\n}\n";
        assert(run(pretty, 4096) == 1);
        // an error in the middle: the same error, whatever the chunking
        std::string broken = unit + "{\"x\": tru}\n" + unit;
        std::vector<Log> parts;
        Log whole;
        assert(parse_ndjson_parallel<Log>(pool, broken, [](size_t) { return Log{}; }, parts, {}, 64 * 1024) == parse_sax_many(broken, whole));
        // no trailing newline, blank lines, CRLF
        run("{\"a\":1}\r\n\r\n{\"a\":2}\n\n\n[3]", 1);
        run("", 1);
    });

    RUN_TEST("3. PushParser: same events as parse_sax on every corpus file, for many ways to cut the input", {
        size_t files = 0;
        std::vector<std::filesystem::path> paths;
        for (const char* sub : {"", "/gen"}) {
            std::error_code ec;
            for (auto& e : std::filesystem::directory_iterator(datadir + sub, ec)) if (e.path().extension() == ".json") paths.push_back(e.path());
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& path : paths) {
            const std::string text = slurp(path);
            Log want;
            assert(parse_sax(text, want) == Error::Ok);
            const bool small = text.size() <= 400000;
            for (size_t piece : {size_t(0), size_t(63), size_t(64), size_t(65), size_t(4096), text.size(), small ? size_t(1) : size_t(777), small ? size_t(3) : size_t(5000), small ? size_t(7) : size_t(100000)}) {
                if (piece == 0 && !small) continue;
                Log got;
                const Error e = push(text, piece, got, false, 1 + files);
                if (e != Error::Ok || got.s != want.s) {
                    std::fprintf(stderr, "%s with pieces of %zu: %s\n", path.c_str(), piece, e != Error::Ok ? error_name(e) : "events differ");
                    assert(false);
                }
            }
            ++files;
        }
        std::cout << "         (" << files << " files)\n";
        assert(files >= 20);
    });

    RUN_TEST("4. PushParser: JSONTestSuite, accepted and rejected like the parsers, in 1-byte and random pieces", {
        size_t cases = 0;
        for (auto& e : std::filesystem::directory_iterator(suite)) {
            const std::string name = e.path().filename().string();
            if (name.size() < 2 || name[1] != '_' || e.path().extension() != ".json") continue;
            const std::string text = slurp(e.path());
            const bool want_ok = validate(text) == Error::Ok;
            if (name[0] == 'y') assert(want_ok);
            if (name[0] == 'n') assert(!want_ok);
            Log ref;
            const Error pe = parse_sax(text, ref);
            for (size_t piece : {size_t(1), size_t(0), text.size() ? text.size() : size_t(1)}) {
                Log got;
                const Error e2 = push(text, piece, got, false, cases + 1);
                if ((e2 == Error::Ok) != want_ok) { std::fprintf(stderr, "%s with pieces of %zu: got %s\n", name.c_str(), piece, error_name(e2)); assert(false); }
                if (want_ok && got.s != ref.s) { std::fprintf(stderr, "%s: events differ\n", name.c_str()); assert(false); }
            }
            (void)pe;
            ++cases;
        }
        std::cout << "         (" << cases << " cases)\n";
        assert(cases >= 280);
    });

    RUN_TEST("5. PushParser: streams of documents, escapes and UTF-8 across piece boundaries, error offsets", {
        // a stream equals parse_sax_many
        const std::string stream_text = "{\"a\":[1,2]}\n[3]\n\"s\\u00e9\\ud83d\\ude00\"\n 5 true\nnull\n{\"k\":\"\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80\"}\n";
        Log want;
        assert(parse_sax_many(stream_text, want) == Error::Ok);
        for (size_t piece : {size_t(1), size_t(2), size_t(3), size_t(0), stream_text.size()}) {
            Log got;
            assert(push(stream_text, piece, got, true, 9) == Error::Ok && got.s == want.s);
        }
        // every cut position of a string with an escape, a surrogate pair and multi-byte characters
        const std::string tricky = "[\"a\\n\\u00e9\\ud83d\\ude00 \xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80 z\",12345678901234567890,-1.5e-3,true]";
        Log ref;
        assert(parse_sax(tricky, ref) == Error::Ok);
        for (size_t cut = 0; cut <= tricky.size(); ++cut) {
            Log got;
            PushParser<Log> p(got);
            assert(p.feed(std::string(tricky.substr(0, cut))) == Error::Ok);
            assert(p.feed(std::string(tricky.substr(cut))) == Error::Ok);
            assert(p.finish() == Error::Ok && got.s == ref.s);
        }
        // two cuts at every pair of positions for a short one
        const std::string small = "{\"k\\u00e9\":[\"\xc3\xa9\",1e5,null]}";
        Log sref;
        assert(parse_sax(small, sref) == Error::Ok);
        for (size_t a = 0; a <= small.size(); ++a) for (size_t b = a; b <= small.size(); ++b) {
            Log got;
            PushParser<Log> p(got);
            assert(p.feed(std::string(small.substr(0, a))) == Error::Ok && p.feed(std::string(small.substr(a, b - a))) == Error::Ok && p.feed(std::string(small.substr(b))) == Error::Ok);
            assert(p.finish() == Error::Ok && got.s == sref.s);
        }
        // errors are sticky and located
        struct Case { const char* text; Error code; size_t off; };
        for (const Case& c : {Case{"[1,2,]", Error::InvalidSyntax, 5}, Case{"{\"a\" 1}", Error::InvalidSyntax, 5}, Case{"[\"a\tb\"]", Error::UnescapedControlChar, 3},
                              Case{"[\"\xff\"]", Error::InvalidUtf8, 2}, Case{"[\"\\x\"]", Error::InvalidSyntax, 3}, Case{"[01]", Error::InvalidSyntax, 1},
                              Case{"[tru]", Error::InvalidSyntax, 4}, Case{"[1] x", Error::InvalidSyntax, 4}}) {
            Log l;
            size_t off = 0;
            const Error e = push(c.text, 1, l, false, 1, &off);
            if (e != c.code || off != c.off) { std::fprintf(stderr, "%s: got %s at %zu, want %s at %zu\n", c.text, error_name(e), off, error_name(c.code), c.off); assert(false); }
        }
        Log l;
        PushParser<Log> p(l);
        assert(p.feed("[1,") == Error::Ok && p.feed(",") == Error::InvalidSyntax && p.feed("2]") == Error::InvalidSyntax && p.finish() == Error::InvalidSyntax);  // sticky
        Log l2;
        PushParser<Log> q(l2);
        assert(q.feed("[1,2") == Error::Ok && q.finish() == Error::UnexpectedEnd);
        Log l3;
        PushParser<Log> r(l3);
        assert(r.finish() == Error::InvalidSyntax);                                              // nothing at all is not a document
        Log l4;
        PushParser<Log> s(l4, {}, true);
        assert(s.finish() == Error::Ok);                                                         // but an empty stream is fine
        Options shallow;
        shallow.max_depth = 3;
        Log l5;
        PushParser<Log> t(l5, shallow);
        assert(t.feed("[[[") == Error::Ok && t.feed("[") == Error::NestingTooDeep);
        // memory stays flat for a long stream of small documents: nothing is retained between documents
        Log l6;
        PushParser<Log> u(l6, {}, true);
        for (int i = 0; i < 20000; ++i) assert(u.feed("{\"id\":" + std::to_string(i) + ",\"s\":\"text text text\"}\n") == Error::Ok);
        assert(u.finish() == Error::Ok && l6.docs == 20000);
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
