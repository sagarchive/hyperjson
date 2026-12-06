/**
 * bench/stream.cpp — a large NDJSON buffer (one document per line), each document parsed and
 * walked (count values, sum numbers): hyperjson serial and on all cores, simdjson iterate_many
 * (its own pipeline), a yyjson loop. Then PushParser on one document in small pieces.
 */
#include "hyperjson/hyperjson_stream.hpp"
#include "simdjson.h"
#include "yyjson.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

namespace sj = simdjson::ondemand;

struct Result {
    double sum = 0;
    size_t count = 0, docs = 0;
    bool operator==(const Result& o) const { return sum == o.sum && count == o.count && docs == o.docs; }
};
struct SumVisitor {
    Result r;
    void on_document_begin() {} void on_document_end() { ++r.docs; }
    void on_object_begin() { ++r.count; } void on_object_end() {}
    void on_array_begin() { ++r.count; } void on_array_end() {}
    void on_key(std::string_view) {} void on_string(std::string_view) { ++r.count; }
    void on_number(double v, const char*) { ++r.count; r.sum += v; }
    void on_bool(bool) { ++r.count; } void on_null() { ++r.count; }
};
static void yy_walk(yyjson_val* v, Result& r) {
    ++r.count;
    switch (yyjson_get_type(v)) {
        case YYJSON_TYPE_OBJ: { yyjson_obj_iter it = yyjson_obj_iter_with(v); for (yyjson_val* k; (k = yyjson_obj_iter_next(&it));) yy_walk(yyjson_obj_iter_get_val(k), r); break; }
        case YYJSON_TYPE_ARR: { yyjson_arr_iter it = yyjson_arr_iter_with(v); for (yyjson_val* e; (e = yyjson_arr_iter_next(&it));) yy_walk(e, r); break; }
        case YYJSON_TYPE_NUM: r.sum += yyjson_get_num(v); break;
        default: break;
    }
}
static void sj_walk(sj::value v, Result& r) {
    ++r.count;
    switch (sj::json_type(v.type())) {
        case sj::json_type::object: for (auto f : v.get_object()) sj_walk(f.value(), r); break;
        case sj::json_type::array: for (auto e : v.get_array()) sj_walk(e.value(), r); break;
        case sj::json_type::number: r.sum += double(v.get_double()); break;
        case sj::json_type::string: (void)sj::raw_json_string(v.get_raw_json_string()); break;
        case sj::json_type::boolean: (void)bool(v.get_bool()); break;
        default: (void)bool(v.is_null()); break;
    }
}

static double best_gbps(size_t bytes, int samples, const std::function<size_t()>& fn) {
    using clk = std::chrono::steady_clock;
    volatile size_t sink = 0;
    double best = 0;
    for (int s = 0; s < samples; ++s) {
        auto t0 = clk::now();
        sink = sink + fn();
        const double sec = std::chrono::duration<double>(clk::now() - t0).count();
        best = std::max(best, double(bytes) / 1e9 / sec);
    }
    return best;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "data";
    for (const char* name : {"gen/small_1000.ndjson", "gen/small_100.ndjson", "amazon_cellphones.ndjson"}) {
        std::ifstream f(dir + "/" + name, std::ios::binary);
        if (!f) { std::fprintf(stderr, "missing %s\n", name); continue; }
        std::stringstream ss;
        ss << f.rdbuf();
        std::string unit = ss.str(), text;
        while (text.size() < (400u << 20)) text += unit;  // ~400 MB
        const size_t n = text.size();
        simdjson::padded_string sj_text(text);
        hyperjson::ThreadPool pool;

        Result ref;
        {
            SumVisitor v;
            hyperjson::parse_sax_many(text, v);
            ref = v.r;
        }
        auto hj_serial = [&] { SumVisitor v; hyperjson::parse_sax_many(text, v); return v.r.count; };
        auto hj_par = [&] {
            std::vector<SumVisitor> parts;
            hyperjson::parse_ndjson_parallel<SumVisitor>(pool, text, [](size_t) { return SumVisitor{}; }, parts);
            Result t;
            for (auto& p : parts) { t.sum += p.r.sum; t.count += p.r.count; t.docs += p.r.docs; }
            if (!(t == ref) && std::fabs(t.sum - ref.sum) > 1e-6 * std::fabs(ref.sum)) std::fprintf(stderr, "MISMATCH in parallel result\n");
            return t.count;
        };
        auto sj_many = [&] {
            sj::parser p;
            sj::document_stream docs;
            if (p.iterate_many(sj_text).get(docs)) return size_t(0);
            Result t;
            for (auto doc : docs) { sj::value v; if (doc.get_value().get(v)) continue; sj_walk(v, t); ++t.docs; }
            return t.count;
        };
        auto yy_loop = [&] {
            Result t;
            const char* p = text.data();
            const char* e = p + n;
            while (p < e) {
                const char* nl = static_cast<const char*>(std::memchr(p, '\n', size_t(e - p)));
                const char* q = nl ? nl : e;
                if (q > p) {
                    yyjson_doc* d = yyjson_read(p, size_t(q - p), 0);
                    if (d) { yy_walk(yyjson_doc_get_root(d), t); ++t.docs; yyjson_doc_free(d); }
                }
                p = q + 1;
            }
            return t.count;
        };
        std::printf("%-26s %4zu MB, %zu documents, %u threads   GB/s: hyperjson 1 thread %5.2f | hyperjson all cores %6.2f | simdjson iterate_many %5.2f | yyjson loop %5.2f\n",
                    name, n >> 20, ref.docs, pool.size(), best_gbps(n, 4, hj_serial), best_gbps(n, 6, hj_par), best_gbps(n, 4, sj_many), best_gbps(n, 4, yy_loop));
    }
    // PushParser on one document, in pieces
    {
        std::ifstream f(dir + "/twitter.json", std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string text = ss.str();
        for (size_t piece : {size_t(64), size_t(1024), size_t(16384), text.size()}) {
            const double g = best_gbps(text.size() * 40, 5, [&] {
                size_t c = 0;
                for (int rep = 0; rep < 40; ++rep) {
                    SumVisitor v;
                    hyperjson::PushParser<SumVisitor> p(v);
                    for (size_t i = 0; i < text.size(); i += piece) p.feed(std::string_view(text).substr(i, piece));
                    p.finish();
                    c += v.r.count;
                }
                return c;
            });
            std::printf("PushParser, twitter.json in pieces of %6zu bytes: %5.2f GB/s\n", piece, g);
        }
    }
    return 0;
}
