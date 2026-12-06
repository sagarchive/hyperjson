/**
 * bench/real.cpp — hyperjson vs the real simdjson (On-Demand) and yyjson, on the standard
 * corpora (twitter.json, canada.json, citm_catalog.json). Runs on any CPU.
 *
 * Every library must produce the same result before its time is shown; a mismatch is
 * printed instead of a number. Fetch deps + corpora first: see `make fetch-real`.
 *
 * Tasks:
 *   walk  — visit every value, sum every number as double, count values (full parse).
 *   query — twitter.json only: sum of statuses[*].retweet_count.
 */

#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_parallel.hpp"
#include "simdjson.h"
#include "yyjson.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace sj = simdjson::ondemand;

struct Result {
    double sum = 0;
    size_t count = 0;
    bool ok = true;
    bool operator==(const Result& o) const { return ok && o.ok && sum == o.sum && count == o.count; }
};

// ---------- walk: hyperjson ----------
static hyperjson::Error hj_walk(hyperjson::Cursor& c, Result& r) {
    ++r.count;
    switch (c.peek()) {
        case '{': return c.for_each_object([&](std::string_view, hyperjson::Cursor& v) { return hj_walk(v, r); });
        case '[': return c.for_each_array([&](hyperjson::Cursor& v) { return hj_walk(v, r); });
        case '"': { std::string_view s; return c.read_raw_string(s); }
        case 't': case 'f': { bool b; return c.read_bool(b); }
        case 'n': c.advance(); return hyperjson::Error::Ok;
        default: { double d = 0; auto e = c.read_double(d); r.sum += d; return e; }
    }
}

static Result hj_walk_doc(hyperjson::Parser& p, const hyperjson::PaddedBuffer& buf) {
    Result r;
    if (p.scan(buf) != hyperjson::Error::Ok) { r.ok = false; return r; }
    hyperjson::Cursor c(p.index);
    r.ok = hj_walk(c, r) == hyperjson::Error::Ok;
    return r;
}

// Same walk with the fused single-pass SAX parser (validates the whole document as it goes).
struct SumVisitor {
    Result r;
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

static Result hj_sax_doc(hyperjson::Parser& p, const hyperjson::PaddedBuffer& buf) {
    SumVisitor v;
    v.r.ok = p.parse_sax(buf, v) == hyperjson::Error::Ok;
    return v.r;
}

// ---------- walk: simdjson On-Demand ----------
static void sj_walk(sj::value v, Result& r) {
    ++r.count;
    switch (sj::json_type(v.type())) {
        case sj::json_type::object: for (auto f : v.get_object()) sj_walk(f.value(), r); break;
        case sj::json_type::array:  for (auto e : v.get_array()) sj_walk(e.value(), r); break;
        case sj::json_type::number: r.sum += double(v.get_double()); break;
        case sj::json_type::string: (void)sj::raw_json_string(v.get_raw_json_string()); break;
        case sj::json_type::boolean: (void)bool(v.get_bool()); break;
        default: (void)bool(v.is_null()); break;
    }
}

static Result sj_walk_doc(sj::parser& p, const simdjson::padded_string& s) {
    Result r;
    try {
        sj::document doc = p.iterate(s);
        sj_walk(doc.get_value(), r);
    } catch (const simdjson::simdjson_error&) { r.ok = false; }
    return r;
}

// ---------- walk: yyjson ----------
static void yy_walk(yyjson_val* v, Result& r) {
    ++r.count;
    switch (yyjson_get_type(v)) {
        case YYJSON_TYPE_OBJ: {
            yyjson_obj_iter it = yyjson_obj_iter_with(v);
            for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));) yy_walk(yyjson_obj_iter_get_val(k), r);
            break;
        }
        case YYJSON_TYPE_ARR: {
            yyjson_arr_iter it = yyjson_arr_iter_with(v);
            for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_walk(e, r);
            break;
        }
        case YYJSON_TYPE_NUM: r.sum += yyjson_get_num(v); break;
        default: break;
    }
}

static Result yy_walk_doc(const std::string& s) {
    Result r;
    yyjson_doc* doc = yyjson_read(s.data(), s.size(), 0);
    if (!doc) { r.ok = false; return r; }
    yy_walk(yyjson_doc_get_root(doc), r);
    yyjson_doc_free(doc);
    return r;
}

// ---------- query: statuses[*].retweet_count ----------
static Result hj_query(hyperjson::Parser& p, const hyperjson::PaddedBuffer& buf) {
    Result r;
    if (p.scan(buf) != hyperjson::Error::Ok) { r.ok = false; return r; }
    hyperjson::Cursor c(p.index);
    if (c.find_field("statuses") != hyperjson::Error::Ok) { r.ok = false; return r; }
    r.ok = c.for_each_array([&](hyperjson::Cursor& item) {
        uint64_t v = 0;
        auto e = item.find_field("retweet_count");
        if (e == hyperjson::Error::Ok) { e = item.read_u64(v); r.sum += double(v); ++r.count; }
        if (e != hyperjson::Error::Ok && e != hyperjson::Error::KeyNotFound) return e;
        return item.skip_rest_of_object();
    }) == hyperjson::Error::Ok;
    return r;
}

static Result sj_query(sj::parser& p, const simdjson::padded_string& s) {
    Result r;
    try {
        sj::document doc = p.iterate(s);
        for (sj::object st : doc["statuses"]) { r.sum += double(uint64_t(st["retweet_count"])); ++r.count; }
    } catch (const simdjson::simdjson_error&) { r.ok = false; }
    return r;
}

static Result hj_query_path(const hyperjson::PaddedBuffer& buf) {
    Result r;
    r.ok = hyperjson::query_path(buf, {"statuses", "*", "retweet_count"}, [&](const char* vp) {
        uint64_t v = 0;
        if (hyperjson::detail::parse_u64_fast(vp, v) != hyperjson::Error::Ok) { r.ok = false; return; }
        r.sum += double(v); ++r.count;
    }) == hyperjson::Error::Ok && r.ok;
    return r;
}

// Same query on an array of twitter documents: [*].statuses[*].retweet_count
static Result hj_query_path_big(const hyperjson::PaddedBuffer& buf) {
    Result r;
    r.ok = hyperjson::query_path(buf, {"*", "statuses", "*", "retweet_count"}, [&](const char* vp) {
        uint64_t v = 0;
        if (hyperjson::detail::parse_u64_fast(vp, v) != hyperjson::Error::Ok) { r.ok = false; return; }
        r.sum += double(v); ++r.count;
    }) == hyperjson::Error::Ok && r.ok;
    return r;
}

static Result sj_query_big(sj::parser& p, const simdjson::padded_string& s) {
    Result r;
    try {
        sj::document doc = p.iterate(s);
        for (sj::object tw : doc.get_array())
            for (sj::object st : tw["statuses"]) { r.sum += double(uint64_t(st["retweet_count"])); ++r.count; }
    } catch (const simdjson::simdjson_error&) { r.ok = false; }
    return r;
}

static Result yy_query_big(const std::string& s) {
    Result r;
    yyjson_doc* doc = yyjson_read(s.data(), s.size(), 0);
    if (!doc) { r.ok = false; return r; }
    yyjson_arr_iter outer = yyjson_arr_iter_with(yyjson_doc_get_root(doc));
    for (yyjson_val* tw; (tw = yyjson_arr_iter_next(&outer));) {
        yyjson_arr_iter it = yyjson_arr_iter_with(yyjson_obj_get(tw, "statuses"));
        for (yyjson_val* st; (st = yyjson_arr_iter_next(&it));) {
            r.sum += double(yyjson_get_uint(yyjson_obj_get(st, "retweet_count")));
            ++r.count;
        }
    }
    yyjson_doc_free(doc);
    return r;
}

static Result yy_query(const std::string& s) {
    Result r;
    yyjson_doc* doc = yyjson_read(s.data(), s.size(), 0);
    if (!doc) { r.ok = false; return r; }
    yyjson_val* arr = yyjson_obj_get(yyjson_doc_get_root(doc), "statuses");
    yyjson_arr_iter it = yyjson_arr_iter_with(arr);
    for (yyjson_val* st; (st = yyjson_arr_iter_next(&it));) {
        r.sum += double(yyjson_get_uint(yyjson_obj_get(st, "retweet_count")));
        ++r.count;
    }
    yyjson_doc_free(doc);
    return r;
}

// ---------- extract: every "retweet_count" value at any depth ----------
// The key-extraction use case: hyperjson's fused single pass vs a full walk with a key
// compare (the fastest way simdjson / yyjson can answer it).
static constexpr std::string_view kKey = "retweet_count";

static Result hj_extract(hyperjson::Parser& p, const hyperjson::PaddedBuffer& buf) {
    Result r;
    r.ok = p.fused_for_each_field(buf, kKey, [&](const char* vp) {
        uint64_t v = 0;
        if (hyperjson::detail::parse_u64_fast(vp, v) != hyperjson::Error::Ok) { r.ok = false; return; }
        r.sum += double(v); ++r.count;
    }) == hyperjson::Error::Ok && r.ok;
    return r;
}

static void sj_extract(sj::value v, Result& r) {
    switch (sj::json_type(v.type())) {
        case sj::json_type::object:
            for (auto f : v.get_object()) {
                if (std::string_view(f.escaped_key()) == kKey) { r.sum += double(uint64_t(f.value())); ++r.count; }
                else sj_extract(f.value(), r);
            }
            break;
        case sj::json_type::array: for (auto e : v.get_array()) sj_extract(e.value(), r); break;
        default: break;  // unconsumed scalars are skipped by the iterator
    }
}

static Result sj_extract_doc(sj::parser& p, const simdjson::padded_string& s) {
    Result r;
    try {
        sj::document doc = p.iterate(s);
        sj_extract(doc.get_value(), r);
    } catch (const simdjson::simdjson_error&) { r.ok = false; }
    return r;
}

static void yy_extract(yyjson_val* v, Result& r) {
    if (yyjson_is_obj(v)) {
        yyjson_obj_iter it = yyjson_obj_iter_with(v);
        for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));) {
            yyjson_val* val = yyjson_obj_iter_get_val(k);
            if (yyjson_equals_strn(k, kKey.data(), kKey.size())) { r.sum += double(yyjson_get_uint(val)); ++r.count; }
            else yy_extract(val, r);
        }
    } else if (yyjson_is_arr(v)) {
        yyjson_arr_iter it = yyjson_arr_iter_with(v);
        for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_extract(e, r);
    }
}

static Result yy_extract_doc(const std::string& s) {
    Result r;
    yyjson_doc* doc = yyjson_read(s.data(), s.size(), 0);
    if (!doc) { r.ok = false; return r; }
    yy_extract(yyjson_doc_get_root(doc), r);
    yyjson_doc_free(doc);
    return r;
}

static Result hj_extract_mc(hyperjson::ThreadPool& pool, const hyperjson::PaddedBuffer& buf) {
    Result r;
    r.ok = hyperjson::fused_for_each_field_parallel(pool, buf, kKey, [&](const char* vp) {
        uint64_t v = 0;
        if (hyperjson::detail::parse_u64_fast(vp, v) != hyperjson::Error::Ok) { r.ok = false; return; }
        r.sum += double(v); ++r.count;
    }) == hyperjson::Error::Ok && r.ok;
    return r;
}

// ---------- harness ----------
struct Rate { double best, median; };

// Warm up ~200 ms (lets the scheduler move us to a performance core and ramp the clock),
// then take kRuns samples of ~20 ms each; one call is far too short to time on its own.
static Rate time_gbps(size_t bytes, const std::function<Result()>& fn) {
    using clk = std::chrono::steady_clock;
    constexpr int kRuns = 15;
    volatile double sink = 0;
    size_t calls = 0;
    auto w0 = clk::now();
    while (clk::now() - w0 < std::chrono::milliseconds(200)) { sink = sink + fn().sum; ++calls; }
    const size_t per_sample = std::max<size_t>(1, calls / 10);
    std::array<double, kRuns> gbps{};
    for (double& g : gbps) {
        auto t0 = clk::now();
        for (size_t i = 0; i < per_sample; ++i) sink = sink + fn().sum;
        double sec = std::chrono::duration<double>(clk::now() - t0).count();
        g = double(bytes) * double(per_sample) / 1e9 / sec;
    }
    std::sort(gbps.begin(), gbps.end());
    return {gbps.back(), gbps[kRuns / 2]};
}

// ---------- roofline: how fast can this machine read memory at all? ----------
// A plain SIMD streaming read (XOR-reduce) of `bytes`, split across `pool` (or one core).
static double read_bandwidth(hyperjson::ThreadPool* pool, size_t bytes) {
    std::vector<uint8_t> mem(bytes, 1);
    const size_t chunks = pool ? size_t(pool->size()) * 4 : 1, step = bytes / chunks;
    std::vector<uint64_t> acc(chunks);
    auto read_slice = [&](size_t i) {
        const uint8_t* p = mem.data() + i * step;
#if HYPERJSON_HAS_NEON
        uint8x16_t a = vdupq_n_u8(0), b = a, c = a, d = a;
        for (size_t k = 0; k + 64 <= step; k += 64) {
            uint8x16x4_t v = vld1q_u8_x4(p + k);
            a = veorq_u8(a, v.val[0]); b = veorq_u8(b, v.val[1]); c = veorq_u8(c, v.val[2]); d = veorq_u8(d, v.val[3]);
        }
        acc[i] = vgetq_lane_u64(vreinterpretq_u64_u8(veorq_u8(veorq_u8(a, b), veorq_u8(c, d))), 0);
#elif HYPERJSON_HAS_AVX512
        __m512i a = _mm512_setzero_si512();
        for (size_t k = 0; k + 64 <= step; k += 64) a = _mm512_xor_si512(a, _mm512_loadu_si512(p + k));
        acc[i] = uint64_t(_mm512_reduce_add_epi64(a));
#else
        uint64_t a = 0;
        for (size_t k = 0; k + 8 <= step; k += 8) { uint64_t x; std::memcpy(&x, p + k, 8); a ^= x; }
        acc[i] = a;
#endif
    };
    Rate r = time_gbps(bytes, [&] {
        if (pool) pool->run(chunks, read_slice); else read_slice(0);
        Result x; x.sum = double(acc[0]); return x;
    });
    return r.best;
}

static bool read_file(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

struct Lib { const char* name; std::function<Result()> fn; };

static bool run_row(const char* label, size_t bytes, const std::vector<Lib>& libs) {
    std::vector<Result> res;
    for (const auto& l : libs) res.push_back(l.fn());
    bool agree = true;
    for (const auto& r : res) agree = agree && r == res.back();  // yyjson (last) is the reference
    std::printf("%-26s", label);
    for (size_t i = 0; i < libs.size(); ++i) {
        if (!(res[i] == res.back()) || !res[i].ok) { std::printf("  %-9s %18s", libs[i].name, "MISMATCH"); continue; }
        Rate r = time_gbps(bytes, libs[i].fn);
        std::printf("  %-9s %6.2f (%5.2f) GB/s", libs[i].name, r.best, r.median);
    }
    std::printf("\n");
    if (!agree) {
        for (size_t i = 0; i < libs.size(); ++i)
            std::printf("    %-9s ok=%d count=%zu sum=%.17g\n", libs[i].name, res[i].ok, res[i].count, res[i].sum);
    }
    return agree;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "data";
    std::printf("hyperjson ISA: %s | simdjson: %s\n",
                HYPERJSON_HAS_AVX512 ? "AVX-512" : HYPERJSON_HAS_NEON ? "NEON" : "scalar",
                simdjson::get_active_implementation()->name().c_str());
    std::printf("Columns: best (median) of 15 x ~20 ms samples. Reference result: yyjson.\n\n");

    hyperjson::Parser hp;
    sj::parser sp;
    hyperjson::ThreadPool pool;
    bool all_ok = true;

    for (const char* name : {"twitter.json", "canada.json", "citm_catalog.json"}) {
        std::string raw;
        if (!read_file(dir + "/" + name, raw)) {
            std::fprintf(stderr, "missing %s/%s (run `make fetch-real`)\n", dir.c_str(), name);
            return 1;
        }
        hyperjson::PaddedBuffer hbuf(raw);
        simdjson::padded_string sbuf(raw);

        std::string label = std::string("walk ") + name;
        all_ok &= run_row(label.c_str(), raw.size(), {
            {"hj-sax",    [&] { return hj_sax_doc(hp, hbuf); }},
            {"hj-cursor", [&] { return hj_walk_doc(hp, hbuf); }},
            {"simdjson",  [&] { return sj_walk_doc(sp, sbuf); }},
            {"yyjson",    [&] { return yy_walk_doc(raw); }},
        });
        if (std::string(name) == "twitter.json") {
            all_ok &= run_row("query retweet_count", raw.size(), {
                {"hj-path",   [&] { return hj_query_path(hbuf); }},
                {"hj-cursor", [&] { return hj_query(hp, hbuf); }},
                {"simdjson",  [&] { return sj_query(sp, sbuf); }},
                {"yyjson",    [&] { return yy_query(raw); }},
            });
            all_ok &= run_row("extract retweet_count*", raw.size(), {
                {"hyperjson", [&] { return hj_extract(hp, hbuf); }},
                {"hj-multi",  [&] { return hj_extract_mc(pool, hbuf); }},
                {"simdjson",  [&] { return sj_extract_doc(sp, sbuf); }},
                {"yyjson",    [&] { return yy_extract_doc(raw); }},
            });

            // Large input (twitter x64 = ~40 MB array): where the cores have room to work.
            std::string big = "[";
            for (int i = 0; i < 64; ++i) { if (i) big += ","; big += raw; }
            big += "]";
            hyperjson::PaddedBuffer hbig(big);
            simdjson::padded_string sbig(big);
            all_ok &= run_row("query, twitter x64 40MB", big.size(), {
                {"hj-path",   [&] { return hj_query_path_big(hbig); }},
                {"simdjson",  [&] { return sj_query_big(sp, sbig); }},
                {"yyjson",    [&] { return yy_query_big(big); }},
            });
            all_ok &= run_row("extract, twitter x64 40MB", big.size(), {
                {"hyperjson", [&] { return hj_extract(hp, hbig); }},
                {"hj-multi",  [&] { return hj_extract_mc(pool, hbig); }},
                {"simdjson",  [&] { return sj_extract_doc(sp, sbig); }},
                {"yyjson",    [&] { return yy_extract_doc(big); }},
            });
        }
    }
    // Measured last: the all-core run heats the chip and would slow the rows after it.
    std::printf("\nRoofline (plain SIMD read of 256 MB): 1 core %.1f GB/s, %u threads %.1f GB/s\n",
                read_bandwidth(nullptr, 256u << 20), pool.size(), read_bandwidth(&pool, 256u << 20));
    return all_ok ? 0 : 1;
}
