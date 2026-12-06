/**
 * bench/dom.cpp — tree building and serialization: hyperjson Document vs yyjson vs simdjson's
 * DOM, on the corpus files.
 *
 *   parse   JSON text -> tree (best of 15 x ~20 ms). hyperjson and yyjson get the text as a
 *           plain std::string and copy it as they need to (the Document owns its input);
 *           the "in place" columns hand over a buffer that is already padded (hyperjson
 *           parse_borrowed, yyjson INSITU). simdjson gets a padded_string (its required form).
 *   write   tree -> compact JSON text.
 *   pretty  tree -> JSON text indented by 4 spaces.
 */
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_dom.hpp"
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

static double best_gbps(size_t bytes, const std::function<size_t()>& fn) {
    using clk = std::chrono::steady_clock;
    volatile size_t sink = 0;
    auto w0 = clk::now();
    size_t calls = 0;
    while (clk::now() - w0 < std::chrono::milliseconds(150)) { sink = sink + fn(); ++calls; }
    const size_t per = std::max<size_t>(1, calls / 10);
    double best = 0;
    for (int s = 0; s < 15; ++s) {
        auto t0 = clk::now();
        for (size_t i = 0; i < per; ++i) sink = sink + fn();
        const double sec = std::chrono::duration<double>(clk::now() - t0).count();
        best = std::max(best, double(bytes) * double(per) / 1e9 / sec);
    }
    return best;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "data";
    std::vector<std::string> names;
    for (int i = 2; i < argc; ++i) names.push_back(argv[i]);
    if (names.empty()) names = {"twitter.json", "canada.json", "citm_catalog.json", "gsoc-2018.json", "mesh.json", "update-center.json",
                                "github_events.json", "gen/records.json", "gen/strings_escape_heavy.json", "gen/tiny_objects.json"};
    std::printf("GB/s of input text, best of 15 (higher is better). columns: hyperjson | yyjson | simdjson dom\n");
    std::printf("%-30s | %-27s | %-14s | %-14s | %-14s\n", "file", "parse  hj   hj-inplace  yy   yy-insitu  sj", "write hj  yy  sj", "pretty hj  yy", "tape bytes/input");
    for (const std::string& name : names) {
        std::ifstream f(dir + "/" + name, std::ios::binary);
        if (!f) { std::fprintf(stderr, "missing %s/%s\n", dir.c_str(), name.c_str()); continue; }
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string raw = ss.str();
        const size_t n = raw.size();

        hyperjson::PaddedBuffer padded(raw);
        simdjson::padded_string sj_text(raw);
        simdjson::dom::parser sj_parser;
        hyperjson::Document hd;
        std::string insitu_copy = raw;  // yyjson INSITU needs a mutable buffer with padding
        insitu_copy.resize(raw.size() + YYJSON_PADDING_SIZE);

        // parse
        const double p_hj = best_gbps(n, [&] { hyperjson::Document d; d.parse(std::string_view(raw)); return d.tape_words(); });
        const double p_hj_ip = best_gbps(n, [&] { hyperjson::Document d; d.parse_borrowed(padded); return d.tape_words(); });
        const double p_yy = best_gbps(n, [&] { yyjson_doc* d = yyjson_read(raw.data(), raw.size(), 0); size_t k = yyjson_doc_get_val_count(d); yyjson_doc_free(d); return k; });
        const double p_yy_is = best_gbps(n, [&] {
            std::memcpy(insitu_copy.data(), raw.data(), raw.size());  // INSITU consumes (modifies) the buffer
            yyjson_doc* d = yyjson_read_opts(insitu_copy.data(), raw.size(), YYJSON_READ_INSITU, nullptr, nullptr);
            size_t k = yyjson_doc_get_val_count(d);
            yyjson_doc_free(d);
            return k;
        });
        const double p_sj = best_gbps(n, [&] { simdjson::dom::element e; if (sj_parser.parse(sj_text).get(e)) return size_t(0); return size_t(1); });

        // write (trees built once)
        if (hd.parse(raw) != hyperjson::Error::Ok) { std::printf("%-30s hyperjson parse failed\n", name.c_str()); continue; }
        yyjson_doc* yd = yyjson_read(raw.data(), raw.size(), 0);
        simdjson::dom::element se;
        sj_parser.parse(sj_text).get(se);
        // both sides return a malloc'd buffer (hyperjson's write(&len) mirrors yyjson_write)
        const double w_hj = best_gbps(n, [&] { size_t len = 0; char* s = hd.root().write(&len); std::free(s); return len; });
        const double w_yy = best_gbps(n, [&] { size_t len = 0; char* s = yyjson_write(yd, 0, &len); std::free(s); return len; });
        const double w_sj = best_gbps(n, [&] { return simdjson::to_string(se).size(); });
        hyperjson::WriteOptions pp;
        pp.indent = 4;
        const double pr_hj = best_gbps(n, [&] { size_t len = 0; char* s = hd.root().write(&len, pp); std::free(s); return len; });
        const double pr_yy = best_gbps(n, [&] { size_t len = 0; char* s = yyjson_write(yd, YYJSON_WRITE_PRETTY, &len); std::free(s); return len; });
        std::printf("%-30s | %5.2f %6.2f %7.2f %6.2f %5.2f | %5.2f %5.2f %5.2f | %5.2f %5.2f | %.2f\n", name.c_str(), p_hj, p_hj_ip, p_yy, p_yy_is, p_sj,
                    w_hj, w_yy, w_sj, pr_hj, pr_yy, double(hd.tape_words() * 8) / double(n));
        yyjson_doc_free(yd);
    }
    return 0;
}
