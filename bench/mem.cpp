/**
 * bench/mem.cpp — peak memory of one parse, one library per process (so the numbers do not mix):
 *   bench_mem <lib> <file>      lib: base | hj-dom | hj-sax | yyjson | simdjson-dom | simdjson-od
 * Prints the peak resident set size in MB; the shell script in `make bench-mem` subtracts the
 * "base" run, which only holds the input.
 */
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_dom.hpp"
#include "simdjson.h"
#include "yyjson.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/resource.h>

struct Count { size_t n = 0;
    void on_object_begin() { ++n; } void on_object_end() {} void on_array_begin() { ++n; } void on_array_end() {}
    void on_key(std::string_view) {} void on_string(std::string_view) { ++n; } void on_number(double, const char*) { ++n; }
    void on_bool(bool) { ++n; } void on_null() { ++n; } };

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string lib = argv[1];
    std::ifstream f(argv[2], std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string raw = ss.str();
    size_t keep = 0;
    if (lib == "base") {
        // only the input
    } else if (lib == "hj-dom") {
        hyperjson::Document d;                       // owns a padded copy of the input and the tape
        if (d.parse(raw) != hyperjson::Error::Ok) return 1;
        keep = d.tape_words();
        volatile size_t sink = d.root().size(); (void)sink;
    } else if (lib == "hj-sax") {
        hyperjson::PaddedBuffer buf(raw);
        Count c;
        hyperjson::Parser parser;
        if (parser.parse_sax(buf, c) != hyperjson::Error::Ok) return 1;  // the padded buffer: no second copy
        keep = c.n;
    } else if (lib == "yyjson") {
        yyjson_doc* d = yyjson_read(raw.data(), raw.size(), 0);
        if (!d) return 1;
        keep = yyjson_doc_get_val_count(d);
    } else if (lib == "simdjson-dom") {
        simdjson::dom::parser p;
        simdjson::padded_string ps(raw);
        simdjson::dom::element e;
        if (p.parse(ps).get(e)) return 1;
        keep = 1;
    } else if (lib == "simdjson-od") {
        simdjson::ondemand::parser p;
        simdjson::padded_string ps(raw);
        simdjson::ondemand::document doc;
        if (p.iterate(ps).get(doc)) return 1;
        size_t n = 0;
        for (auto v : doc) { (void)v; ++n; if (n > 0) break; }
        keep = n;
    } else {
        return 2;
    }
    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    std::printf("%.2f %zu\n", double(ru.ru_maxrss) / (1024.0 * 1024.0), keep);  // macOS reports bytes
    return 0;
}
