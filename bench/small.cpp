/**
 * bench/small.cpp — per-message cost: one small JSON document at a time (100 B to 4 KB),
 * the shape of API and log traffic. Each library parses every document of an NDJSON file and
 * walks it (count values, sum numbers); results must match yyjson's.
 *
 *   hj-view   hyperjson parse_sax(string_view): in place when the bytes after the document are
 *             readable, which is the case here (the documents sit in one buffer)
 *   hj-copy   hyperjson parse_sax(PaddedBuffer) with the copy into the padded buffer timed too
 *   simdjson  On-Demand with each document pre-padded (its required form)
 *   yyjson    yyjson_read (copies internally) + walk + free
 */
#include "hyperjson/hyperjson.hpp"
#include "simdjson.h"
#include "yyjson.h"

#include <algorithm>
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
    bool operator==(const Result& o) const { return sum == o.sum && count == o.count; }
};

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

struct Doc { size_t off, len; };

static double time_ns_per_doc(size_t ndocs, const std::function<Result()>& fn) {
    using clk = std::chrono::steady_clock;
    volatile double sink = 0;
    auto w0 = clk::now();
    size_t calls = 0;
    while (clk::now() - w0 < std::chrono::milliseconds(150)) { sink = sink + fn().sum; ++calls; }
    const size_t per = std::max<size_t>(1, calls / 8);
    double best = 1e30;
    for (int s = 0; s < 12; ++s) {
        auto t0 = clk::now();
        for (size_t i = 0; i < per; ++i) sink = sink + fn().sum;
        const double ns = std::chrono::duration<double, std::nano>(clk::now() - t0).count() / double(per * ndocs);
        best = std::min(best, ns);
    }
    return best;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "data/gen";
    std::printf("per-message parse + walk, best of 12 (ns per document; GB/s in brackets)\n");
    std::printf("%-18s %7s | %-18s %-18s %-18s %-18s\n", "file", "avg B", "hj-view", "hj-copy", "simdjson", "yyjson");
    for (const char* name : {"small_100.ndjson", "small_1000.ndjson", "small_4000.ndjson"}) {
        std::ifstream f(dir + "/" + name, std::ios::binary);
        if (!f) { std::fprintf(stderr, "missing %s/%s (run: python3 -I bench/gen_corpora.py)\n", dir.c_str(), name); return 1; }
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string all = ss.str();

        // The documents sit back to back in one padded buffer (newline-separated), as a log reader sees them.
        hyperjson::PaddedBuffer buf(all);
        std::vector<Doc> docs;
        for (size_t i = 0; i < all.size();) {
            size_t e = all.find('\n', i);
            if (e == std::string::npos) e = all.size();
            if (e > i) docs.push_back({i, e - i});
            i = e + 1;
        }
        // simdjson wants each document followed by its padding: copy them into one array with gaps.
        std::vector<std::string> padded;
        padded.reserve(docs.size());
        for (const Doc& d : docs) padded.emplace_back(all.substr(d.off, d.len) + std::string(simdjson::SIMDJSON_PADDING, ' '));
        std::vector<std::string> plain;
        for (const Doc& d : docs) plain.emplace_back(all.substr(d.off, d.len));

        sj::parser sp;
        hyperjson::PaddedBuffer scratch;
        auto hj_view = [&] {
            Result t;
            for (const Doc& d : docs) { SumVisitor v; hyperjson::parse_sax(std::string_view(buf.data() + d.off, d.len), v); t.sum += v.r.sum; t.count += v.r.count; }
            return t;
        };
        auto hj_copy = [&] {
            Result t;
            for (const Doc& d : docs) { scratch.assign(buf.data() + d.off, d.len); SumVisitor v; hyperjson::Parser().parse_sax(scratch, v); t.sum += v.r.sum; t.count += v.r.count; }
            return t;
        };
        auto sj_run = [&] {
            Result t;
            for (size_t i = 0; i < docs.size(); ++i) {
                Result r;
                sj::document doc;
                if (sp.iterate(padded[i].data(), docs[i].len, padded[i].size()).get(doc)) continue;
                sj_walk(doc.get_value(), r);
                t.sum += r.sum; t.count += r.count;
            }
            return t;
        };
        auto yy_run = [&] {
            Result t;
            for (const std::string& s : plain) {
                yyjson_doc* d = yyjson_read(s.data(), s.size(), 0);
                Result r;
                yy_walk(yyjson_doc_get_root(d), r);
                yyjson_doc_free(d);
                t.sum += r.sum; t.count += r.count;
            }
            return t;
        };
        const Result ref = yy_run();
        const bool ok = hj_view() == ref && hj_copy() == ref && sj_run() == ref;
        if (!ok) { std::printf("%-18s MISMATCH\n", name); continue; }
        const double avg = double(all.size()) / double(docs.size());
        auto cell = [&](double ns) { char b[40]; std::snprintf(b, sizeof b, "%6.0f ns (%5.2f)", ns, avg / ns); return std::string(b); };
        std::printf("%-18s %7.0f | %-18s %-18s %-18s %-18s\n", name, avg,
                    cell(time_ns_per_doc(docs.size(), hj_view)).c_str(), cell(time_ns_per_doc(docs.size(), hj_copy)).c_str(),
                    cell(time_ns_per_doc(docs.size(), sj_run)).c_str(), cell(time_ns_per_doc(docs.size(), yy_run)).c_str());
    }
    return 0;
}
