/**
 * Differential fuzz of the lenient options against yyjson with the matching read flags.
 * Each input is run with random subsets of {comments, trailing commas, NaN/Inf, invalid
 * unicode}; accept/reject and the whole tree must agree.
 * Linked with fuzz/standalone_fuzz.cpp (or libFuzzer).
 */
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_dom.hpp"
#include "yyjson.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
[[noreturn]] void fail(const char* what, const std::string& s, unsigned mask) {
    std::fprintf(stderr, "MISMATCH (flags %u): %s\ninput (%zu bytes): %.*s\n", mask, what, s.size(), int(s.size() > 300 ? 300 : s.size()), s.data());
    if (const char* path = std::getenv("HYPERJSON_FUZZ_DUMP")) { if (FILE* f = std::fopen(path, "wb")) { std::fwrite(s.data(), 1, s.size(), f); std::fclose(f); } }
    std::abort();
}
bool same(const hyperjson::Value& v, yyjson_val* y) {
    using hyperjson::Type;
    switch (v.type()) {
        case Type::Null: return yyjson_is_null(y);
        case Type::Bool: return yyjson_is_bool(y) && yyjson_get_bool(y) == v.as_bool();
        case Type::Int64: { int64_t i = 0; v.get_int64(i); return yyjson_is_sint(y) ? yyjson_get_sint(y) == i : (yyjson_is_uint(y) && i >= 0 && yyjson_get_uint(y) == uint64_t(i)); }
        case Type::UInt64: { uint64_t u = 0; v.get_uint64(u); return yyjson_is_uint(y) && yyjson_get_uint(y) == u; }
        case Type::Double: {
            const double d = v.as_double();
            if (yyjson_is_real(y)) { const double e = yyjson_get_real(y); return (std::isnan(d) && std::isnan(e)) || std::memcmp(&d, &e, 8) == 0; }
            return d == 0 && yyjson_is_int(y) && yyjson_get_int(y) == 0;  // "-0"
        }
        case Type::String: return yyjson_is_str(y) && std::string_view(yyjson_get_str(y), yyjson_get_len(y)) == v.as_string();
        case Type::Array: {
            if (!yyjson_is_arr(y) || yyjson_arr_size(y) != v.size()) return false;
            yyjson_arr_iter it = yyjson_arr_iter_with(y);
            for (hyperjson::Value e : v.array()) if (!same(e, yyjson_arr_iter_next(&it))) return false;
            return true;
        }
        case Type::Object: {
            if (!yyjson_is_obj(y) || yyjson_obj_size(y) != v.size()) return false;
            yyjson_obj_iter it = yyjson_obj_iter_with(y);
            for (hyperjson::Member m : v.object()) {
                yyjson_val* k = yyjson_obj_iter_next(&it);
                if (std::string_view(yyjson_get_str(k), yyjson_get_len(k)) != m.key || !same(m.value, yyjson_obj_iter_get_val(k))) return false;
            }
            return true;
        }
    }
    return false;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string s(reinterpret_cast<const char*>(data), size);
    static uint64_t rot = 0;
    for (int round = 0; round < 3; ++round) {
        const unsigned mask = static_cast<unsigned>((rot++ * 0x9E3779B1u + size) >> 7) & 15u;
        hyperjson::Options o;
        o.allow_comments = mask & 1;
        o.allow_trailing_commas = mask & 2;
        o.allow_nan_inf = mask & 4;
        o.allow_invalid_unicode = mask & 8;
        // Known divergence: yyjson ends its input at a NUL byte even inside a comment (it rejects the
        // document); hyperjson treats NUL in a comment as comment text and accepts it.
        if ((mask & 1) && s.find('\0') != std::string::npos) continue;
        yyjson_read_flag f = 0;
        if (mask & 1) f |= YYJSON_READ_ALLOW_COMMENTS;
        if (mask & 2) f |= YYJSON_READ_ALLOW_TRAILING_COMMAS;
        if (mask & 4) f |= YYJSON_READ_ALLOW_INF_AND_NAN;
        if (mask & 8) f |= YYJSON_READ_ALLOW_INVALID_UNICODE;
        // yyjson insitu-free read needs a NUL-free length; it copies, so s is untouched
        yyjson_doc* y = yyjson_read_opts(const_cast<char*>(s.data()), s.size(), f, nullptr, nullptr);
        hyperjson::Document d;
        const hyperjson::Error e = d.parse(s, o);
        const bool hj_ok = e == hyperjson::Error::Ok;
        if (hj_ok != (y != nullptr)) fail(hj_ok ? "hyperjson accepted, yyjson rejected" : "hyperjson rejected, yyjson accepted", s, mask);
        if (hyperjson::validate(s, o) != e && !(hj_ok == (hyperjson::validate(s, o) == hyperjson::Error::Ok))) fail("validate disagrees with the tree parser", s, mask);
        const hyperjson::ErrorInfo ei = hyperjson::explain(s, o);
        if ((ei.code == hyperjson::Error::Ok) != hj_ok) fail("explain disagrees", s, mask);
        if (y) {
            if (!same(d.root(), yyjson_doc_get_root(y))) fail("trees differ", s, mask);
            yyjson_doc_free(y);
        }
    }
    return 0;
}
