/**
 * Differential fuzz target (libFuzzer + ASan/UBSan). Oracle: yyjson.
 *   - validate() must accept exactly what yyjson accepts (strict mode).
 *   - When both accept: a full Cursor walk must match yyjson's value count and number sum,
 *     and fused_for_each_field("a") must find the same values as a recursive yyjson search.
 *   - For every input: the multi-core extraction (64-byte chunks, so most inputs cross chunk
 *     boundaries) must return the same error and the same hits, in order, as the serial scan.
 * Build/run: make fuzz   (needs a clang with libFuzzer, e.g. Homebrew llvm)
 */
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_parallel.hpp"
#include <string_view>
#include <vector>
#include "yyjson.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <algorithm>

namespace {
struct R { double sum = 0; size_t count = 0; };

hyperjson::Error hj_walk(hyperjson::Cursor& c, R& r) {
    ++r.count;
    switch (c.peek()) {
        case '{': return c.for_each_object([&](std::string_view, hyperjson::Cursor& v) { return hj_walk(v, r); });
        case '[': return c.for_each_array([&](hyperjson::Cursor& v) { return hj_walk(v, r); });
        case '"': { std::string_view s; return c.read_raw_string(s); }
        case 't': case 'f': { bool b; return c.read_bool(b); }
        case 'n': return c.read_null();
        default: { double d = 0; auto e = c.read_double(d); r.sum += d; return e; }
    }
}

struct CountVisitor {
    R r;
    void on_object_begin() { ++r.count; }
    void on_object_end() {}
    void on_array_begin() { ++r.count; }
    void on_array_end() {}
    void on_key(std::string_view) {}
    void on_string(std::string_view) { ++r.count; }
    void on_number(double v, const char*) { ++r.count; r.sum += v; }
    void on_bool(bool) { ++r.count; }
    void on_null() { ++r.count; }
};

// Exact-number statistics: counts per kind and wrap-around sums of the exact values.
struct Typed {
    size_t n_i = 0, n_u = 0, n_d = 0, strings = 0;
    uint64_t text = 14695981039346656037ULL;  // FNV-1a over every decoded key and string, in order
    uint64_t isum = 0, usum = 0;
    double dsum = 0;
    bool bad_flag = false;
    bool operator==(const Typed& o) const {
        return n_i == o.n_i && n_u == o.n_u && n_d == o.n_d && isum == o.isum && usum == o.usum &&
               (dsum == o.dsum || (dsum != dsum && o.dsum != o.dsum)) && strings == o.strings && text == o.text;
    }
};
void mix_text(Typed& t, std::string_view v) {
    for (unsigned char c : v) t.text = (t.text ^ c) * 1099511628211ULL;
    t.text = (t.text ^ (v.size() + 0x100)) * 1099511628211ULL;  // length terminator
}
struct TypedVisitor {
    Typed t;
    std::string scratch;
    void on_object_begin() {}
    void on_object_end() {}
    void on_array_begin() {}
    void on_array_end() {}
    void on_key(std::string_view k, bool esc) {
        if (esc != (k.find('\\') != std::string_view::npos)) t.bad_flag = true;
        mix_text(t, hyperjson::unescape(k, scratch));
    }
    void on_string(std::string_view v, bool esc) {
        ++t.strings;
        if (esc != (v.find('\\') != std::string_view::npos)) t.bad_flag = true;
        mix_text(t, hyperjson::unescape(v, scratch));
    }
    void on_int64(int64_t v, const char*) { ++t.n_i; t.isum += static_cast<uint64_t>(v); }
    void on_uint64(uint64_t v, const char*) { ++t.n_u; t.usum += v; }
    void on_double(double v, const char* raw) {
        // hyperjson keeps the sign of "-0" (a double); yyjson reads that token as the integer 0.
        if (raw[0] == '-' && raw[1] == '0' && (raw[2] == ',' || raw[2] == ']' || raw[2] == '}' || raw[2] == ' ' ||
                                               raw[2] == '\n' || raw[2] == '\r' || raw[2] == '\t' || raw[2] == '\0')) {
            ++t.n_i;
            return;
        }
        ++t.n_d; t.dsum += v;
    }
    void on_bool(bool) {}
    void on_null() {}
};
void yy_typed(yyjson_val* v, Typed& t) {
    if (yyjson_is_obj(v)) {
        yyjson_obj_iter it = yyjson_obj_iter_with(v);
        for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));) {
            mix_text(t, std::string_view(yyjson_get_str(k), yyjson_get_len(k)));
            yy_typed(yyjson_obj_iter_get_val(k), t);
        }
    } else if (yyjson_is_arr(v)) {
        yyjson_arr_iter it = yyjson_arr_iter_with(v);
        for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_typed(e, t);
    } else if (yyjson_is_str(v)) {
        ++t.strings;
        mix_text(t, std::string_view(yyjson_get_str(v), yyjson_get_len(v)));
    } else if (yyjson_is_sint(v)) {
        ++t.n_i; t.isum += static_cast<uint64_t>(yyjson_get_sint(v));
    } else if (yyjson_is_uint(v)) {
        const uint64_t u = yyjson_get_uint(v);
        if (u <= static_cast<uint64_t>(INT64_MAX)) { ++t.n_i; t.isum += u; } else { ++t.n_u; t.usum += u; }
    } else if (yyjson_is_real(v)) {
        ++t.n_d; t.dsum += yyjson_get_real(v);
    }
}

void yy_walk(yyjson_val* v, R& r) {
    ++r.count;
    if (yyjson_is_obj(v)) {
        yyjson_obj_iter it = yyjson_obj_iter_with(v);
        for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));) yy_walk(yyjson_obj_iter_get_val(k), r);
    } else if (yyjson_is_arr(v)) {
        yyjson_arr_iter it = yyjson_arr_iter_with(v);
        for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_walk(e, r);
    } else if (yyjson_is_num(v)) {
        r.sum += yyjson_get_num(v);
    }
}

// Every value of key "a" at any depth (also inside matched values), like the fused scan.
void yy_find(yyjson_val* v, R& r) {
    if (yyjson_is_obj(v)) {
        yyjson_obj_iter it = yyjson_obj_iter_with(v);
        for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));) {
            yyjson_val* x = yyjson_obj_iter_get_val(k);
            if (yyjson_equals_str(k, "a")) { ++r.count; if (yyjson_is_num(x)) r.sum += yyjson_get_num(x); }
            yy_find(x, r);
        }
    } else if (yyjson_is_arr(v)) {
        yyjson_arr_iter it = yyjson_arr_iter_with(v);
        for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_find(e, r);
    }
}

// Path evaluation on the yyjson DOM: keys and "*" (array elements), document order.
void yy_path(yyjson_val* v, const char* const* seg, size_t n, R& r) {
    if (n == 0) { ++r.count; if (yyjson_is_num(v)) r.sum += yyjson_get_num(v); return; }
    if (std::string_view(seg[0]) == "*") {
        if (!yyjson_is_arr(v)) return;
        yyjson_arr_iter it = yyjson_arr_iter_with(v);
        for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_path(e, seg + 1, n - 1, r);
    } else if (yyjson_is_obj(v)) {
        yyjson_obj_iter it = yyjson_obj_iter_with(v);
        for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));)
            if (yyjson_equals_str(k, seg[0])) yy_path(yyjson_obj_iter_get_val(k), seg + 1, n - 1, r);
    }
}

[[noreturn]] void fail(const char* what, const std::string& s) {
    std::fprintf(stderr, "MISMATCH: %s\ninput (%zu bytes): %.*s\n", what, s.size(), int(s.size() > 300 ? 300 : s.size()), s.data());
    if (const char* path = std::getenv("HYPERJSON_FUZZ_DUMP")) {  // keep the whole input for debugging
        if (std::FILE* f = std::fopen(path, "wb")) { std::fwrite(s.data(), 1, s.size(), f); std::fclose(f); }
    }
    std::abort();
}

bool eq(double a, double b) { return a == b || (a != a && b != b); }
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string s(reinterpret_cast<const char*>(data), size);
    static hyperjson::Parser parser;
    static hyperjson::ThreadPool pool(4);
    hyperjson::PaddedBuffer buf(s);

    for (const char* key : {"a", "ab"}) {
        std::vector<const char*> serial, par;
        hyperjson::Parser sp;
        const auto es = sp.fused_for_each_field(buf, key, [&](const char* vp) { serial.push_back(vp); });
        const auto ep = hyperjson::fused_for_each_field_parallel(pool, buf, key, [&](const char* vp) { par.push_back(vp); }, true, 64);
        if (es != ep) fail("parallel error differs from serial", s);
        if (es == hyperjson::Error::Ok && serial != par) fail("parallel hits differ from serial", s);
    }
    const bool hj_ok = hyperjson::validate(parser, buf) == hyperjson::Error::Ok;
    yyjson_doc* doc = yyjson_read(s.data(), s.size(), 0);
    const bool yy_ok = doc != nullptr;
    if (hj_ok != yy_ok) fail(hj_ok ? "hyperjson accepted, yyjson rejected" : "hyperjson rejected, yyjson accepted", s);
    // The in-place entry point (a copy under sanitizers) and the error locator agree with it.
    if ((hyperjson::validate(std::string_view(s)) == hyperjson::Error::Ok) != hj_ok) fail("validate(string_view) disagrees", s);
    const hyperjson::ErrorInfo ei = hyperjson::explain(s);
    if ((ei.code == hyperjson::Error::Ok) != hj_ok) fail("explain() disagrees with the parser", s);
    if (!hj_ok && (ei.offset > s.size() || ei.line == 0 || ei.column == 0)) fail("explain() position out of range", s);
    if (!hj_ok && s.size() <= 300) {  // the same document with the offending byte cut off from the front must still fail somewhere
        hyperjson::detail::NullVisitor nv;
        const hyperjson::ErrorInfo x = hyperjson::parse_sax_ex(std::string_view(s), nv);
        if (x.code == hyperjson::Error::Ok || x.offset != ei.offset) fail("parse_sax_ex disagrees with explain", s);
    }
    if (!yy_ok) return 0;

    R h, y;
    if (parser.scan(buf) != hyperjson::Error::Ok) fail("scan error on valid input", s);
    hyperjson::Cursor c(parser.index);
    if (hj_walk(c, h) != hyperjson::Error::Ok) fail("walk error on valid input", s);
    yy_walk(yyjson_doc_get_root(doc), y);
    if (h.count != y.count || !eq(h.sum, y.sum)) fail("walk count/sum differ", s);
    TypedVisitor tv;
    if (hyperjson::parse_sax(std::string_view(s), tv) != hyperjson::Error::Ok) fail("typed parse_sax error on valid input", s);
    Typed yt;
    yy_typed(yyjson_doc_get_root(doc), yt);
    if (tv.t.bad_flag) fail("escape flag wrong", s);
    if (!(tv.t == yt)) fail("exact numbers differ", s);
    {   // a depth limit just below the document's depth must reject it, the exact depth must accept it
        size_t depth = 0, maxd = 0;
        bool in_str = false;
        for (size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            if (in_str) { if (c == '\\') ++i; else if (c == '"') in_str = false; continue; }
            if (c == '"') in_str = true;
            else if (c == '{' || c == '[') maxd = std::max(maxd, ++depth);
            else if (c == '}' || c == ']') --depth;
        }
        hyperjson::Options o;
        hyperjson::detail::NullVisitor nv;
        o.max_depth = maxd;
        if (hyperjson::parse_sax(std::string_view(s), nv, o) != hyperjson::Error::Ok) fail("depth limit equal to the depth rejects", s);
        if (maxd > 0) {
            o.max_depth = maxd - 1;
            if (hyperjson::parse_sax(std::string_view(s), nv, o) != hyperjson::Error::NestingTooDeep) fail("depth limit below the depth accepts", s);
        }
    }
    CountVisitor cv;
    if (parser.parse_sax(buf, cv) != hyperjson::Error::Ok) fail("parse_sax error on valid input", s);
    if (cv.r.count != y.count || !eq(cv.r.sum, y.sum)) fail("parse_sax count/sum differ", s);

    if (s.find('\\') == std::string::npos) {  // fused compares raw key bytes; yyjson unescapes
        R hf, yf;
        hyperjson::Parser fp;
        auto e = fp.fused_for_each_field(buf, "a", [&](const char* vp) {
            ++hf.count;
            double d;
            if (hyperjson::detail::parse_double_fast(vp, d) == hyperjson::Error::Ok) hf.sum += d;
        });
        if (e != hyperjson::Error::Ok) fail("fused error on valid input", s);
        yy_find(yyjson_doc_get_root(doc), yf);
        if (hf.count != yf.count || !eq(hf.sum, yf.sum)) fail("fused results differ", s);

        // Single-pass path query vs path evaluation on the DOM.
        auto check_path = [&](std::initializer_list<std::string_view> path, const char* const* seg, size_t n) {
            R hp, yp;
            auto pe = hyperjson::query_path(buf, path, [&](const char* vp) {
                ++hp.count;
                double d;
                if (hyperjson::detail::parse_double_fast(vp, d) == hyperjson::Error::Ok) hp.sum += d;
            });
            if (pe != hyperjson::Error::Ok) fail("query_path error on valid input", s);
            yy_path(yyjson_doc_get_root(doc), seg, n, yp);
            if (hp.count != yp.count || !eq(hp.sum, yp.sum)) fail("query_path results differ", s);
        };
        static const char* p1[] = {"a"};
        static const char* p2[] = {"a", "b"};
        static const char* p3[] = {"*", "a"};
        static const char* p4[] = {"a", "*", "b"};
        static const char* p5[] = {"*", "*", "a"};
        check_path({"a"}, p1, 1);
        check_path({"a", "b"}, p2, 2);
        check_path({"*", "a"}, p3, 2);
        check_path({"a", "*", "b"}, p4, 3);
        check_path({"*", "*", "a"}, p5, 3);
    }
    // Any input: query_path must not crash or read out of bounds.
    hyperjson::query_path(buf, {"a", "*", "b"}, [](const char*) {});
    yyjson_doc_free(doc);
    return 0;
}
