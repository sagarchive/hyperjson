// Document::parse of one file in a loop next to yyjson_read (the control): best and median ns per parse.
//   parse_loop <file> [rounds]  ->  "hyperjson <best> <median>  yyjson <best> <median>  ratio <yy/hj best>"
// Used by .github/workflows/diag.yml, which builds it from several refs and flag sets on one machine.
#include "hyperjson/hyperjson_dom.hpp"
#include "yyjson.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

template <class F>
static void measure(F&& f, int rounds, double& best, double& med) {
    using clk = std::chrono::steady_clock;
    int reps = 1;
    for (;;) {   // enough repetitions for about 10 ms
        const auto t0 = clk::now();
        for (int i = 0; i < reps; ++i) f();
        if (std::chrono::duration<double>(clk::now() - t0).count() > 0.01) break;
        reps *= 2;
    }
    std::vector<double> v;
    for (int r = 0; r < rounds; ++r) {
        const auto t0 = clk::now();
        for (int i = 0; i < reps; ++i) f();
        v.push_back(std::chrono::duration<double, std::nano>(clk::now() - t0).count() / reps);
    }
    std::sort(v.begin(), v.end());
    best = v.front();
    med = v[v.size() / 2];
}

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 41;
    double hb, hm, yb, ym;
    hyperjson::Document d;
    measure([&] { if (d.parse(text) != hyperjson::Error::Ok) std::abort(); }, rounds, hb, hm);
    measure([&] {
        yyjson_doc* y = yyjson_read(text.data(), text.size(), 0);
        if (!y) std::abort();
        yyjson_doc_free(y);
    }, rounds, yb, ym);
    std::printf("hyperjson %.0f %.0f  yyjson %.0f %.0f  ratio %.3f\n", hb, hm, yb, ym, yb / hb);
}
