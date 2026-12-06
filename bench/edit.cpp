/**
 * bench/edit.cpp — read, change a few values, write: the whole cycle, per library.
 *   hyperjson Editor   (validating, and trusted input) index + 4 edits + splice
 *   hyperjson MutDoc   parse into a mutable tree, apply a JSON Patch, serialize
 *   yyjson             read, make a mutable copy, 4 pointer edits, write
 * The edits: replace a number, replace a string, remove a member, add a member.
 */
#include "hyperjson/hyperjson_edit.hpp"
#include "hyperjson/hyperjson_mut.hpp"
#include "yyjson.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

static double best_gbps(size_t bytes, const std::function<size_t()>& fn) {
    using clk = std::chrono::steady_clock;
    volatile size_t sink = 0;
    auto w0 = clk::now();
    size_t calls = 0;
    while (clk::now() - w0 < std::chrono::milliseconds(200)) { sink = sink + fn(); ++calls; }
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

static const char* kPatch =
    R"([{"op":"replace","path":"/statuses/0/retweet_count","value":12345},{"op":"replace","path":"/statuses/5/text","value":"hello"},)"
    R"({"op":"remove","path":"/search_metadata/count"},{"op":"add","path":"/search_metadata/added","value":true}])";

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "data/twitter.json";
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string raw = ss.str();
    const size_t n = raw.size();

    auto editor_cycle = [&](bool safe, std::string& out) {
        hyperjson::Editor ed;
        if (ed.open(raw, safe) != hyperjson::Error::Ok) return hyperjson::Error::InvalidSyntax;
        ed.replace("/statuses/0/retweet_count", "12345");
        ed.replace("/statuses/5/text", "\"hello\"");
        ed.remove("/search_metadata/count");
        ed.set("/search_metadata/added", "true");
        return ed.apply(out, safe);
    };

    // sanity: the Editor and a MutDoc + JSON Patch produce the same document
    std::string a, a2;
    if (editor_cycle(true, a) != hyperjson::Error::Ok || editor_cycle(false, a2) != hyperjson::Error::Ok || a != a2) { std::fprintf(stderr, "editor failed\n"); return 1; }
    hyperjson::MutDoc m, ma;
    m.parse(raw);
    if (hyperjson::apply_patch(m, std::string_view(kPatch)) != hyperjson::Error::Ok) { std::fprintf(stderr, "patch failed (does %s have the expected members?)\n", path.c_str()); return 1; }
    ma.parse(a);
    if (!hyperjson::equals(m.root(), ma.root())) { std::fprintf(stderr, "Editor and MutDoc results differ\n"); return 1; }

    const double g_ed = best_gbps(n, [&] { std::string o; editor_cycle(true, o); return o.size(); });
    const double g_ed_trusted = best_gbps(n, [&] { std::string o; editor_cycle(false, o); return o.size(); });
    const double g_mut = best_gbps(n, [&] {
        hyperjson::MutDoc d;
        d.parse(raw);
        hyperjson::apply_patch(d, std::string_view(kPatch));
        return d.to_string().size();
    });
    const double g_yy = best_gbps(n, [&] {
        yyjson_doc* d = yyjson_read(raw.data(), raw.size(), 0);
        yyjson_mut_doc* md = yyjson_doc_mut_copy(d, nullptr);
        yyjson_mut_val* root = yyjson_mut_doc_get_root(md);
        yyjson_mut_ptr_replace(root, "/statuses/0/retweet_count", yyjson_mut_int(md, 12345));
        yyjson_mut_ptr_replace(root, "/statuses/5/text", yyjson_mut_str(md, "hello"));
        yyjson_mut_ptr_remove(root, "/search_metadata/count");
        yyjson_mut_ptr_add(root, "/search_metadata/added", yyjson_mut_bool(md, true), md);
        size_t len = 0;
        char* s = yyjson_mut_write(md, 0, &len);
        std::free(s);
        yyjson_doc_free(d);
        yyjson_mut_doc_free(md);
        return len;
    });
    std::printf("%s (%zu bytes): read + 4 edits + write, GB/s of input\n", path.c_str(), n);
    std::printf("  hyperjson Editor, validating    %6.2f\n  hyperjson Editor, trusted input %6.2f\n  hyperjson MutDoc + JSON Patch   %6.2f\n  yyjson mutable document         %6.2f\n", g_ed, g_ed_trusted, g_mut, g_yy);
    return 0;
}
