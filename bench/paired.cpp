/**
 * bench/paired.cpp — paired hyperjson / yyjson measurements with raw samples, for statistics.
 *
 *   make bench-paired            (builds the SIMD and scalar variants, runs 3 launches each,
 *                                 then tools/paired_stats.py writes the report)
 *   build/bench_paired data out.csv <build-label> <launch-id> [samples]
 *
 * Each sample is a pair: the same operation timed once for hyperjson and once for yyjson,
 * in alternating order (even samples hyperjson first). One timing covers `reps` repetitions
 * chosen so it lasts about 10 ms; the row records nanoseconds per operation. Before any
 * timing, the two libraries' results are checked to agree (same tree; output that parses
 * back to the same tree). Throughput is input bytes / time.
 *
 * Operations (both libraries do the same work, allocation included):
 *   parse:F   hyperjson Document::parse(text) (copies into its own buffer) vs yyjson_read(text, 0)
 *   write:F   tree already built; Value::write(&len) vs yyjson_write(doc, 0, &len); result freed
 *   serde     10 MB of user records into std::vector<User>: from_json vs yyjson_read +
 *             hand-written field copy (the usual way to fill structs with yyjson)
 */
// -DHJ_LAYOUT_PAD=n (make bench-layout): n bytes of never-executed padding at the start of
// this file's code, which moves every function after it; the code itself is unchanged.
#if defined(HJ_LAYOUT_PAD) && HJ_LAYOUT_PAD > 0
#define HJ_STR2(x) #x
#define HJ_STR(x) HJ_STR2(x)
__asm__(".text\n.p2align 6\nhj_layout_pad:\n.space " HJ_STR(HJ_LAYOUT_PAD) ", 0\n");
#endif
#include "hyperjson/hyperjson_dom.hpp"
#include "hyperjson/hyperjson_serde.hpp"
#include "yyjson.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
#if defined(__APPLE__)
#include <pthread.h>
#endif

namespace {

struct User {
    int64_t id = 0;
    std::string name;
    std::optional<std::string> email;
    bool verified = false;
    bool operator==(const User&) const = default;
};
HYPERJSON_FIELDS(User, id, name, email, verified)

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

double now_ns() {
    return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// Repetitions so that one timing lasts about 10 ms.
size_t calibrate(const std::function<void()>& op) {
    op();
    const double t0 = now_ns();
    op();
    const double one = now_ns() - t0;
    const double reps = 10e6 / (one > 1 ? one : 1);
    return reps < 1 ? 1 : static_cast<size_t>(reps);
}

double time_ns(const std::function<void()>& op, size_t reps) {
    const double t0 = now_ns();
    for (size_t i = 0; i < reps; ++i) op();
    return (now_ns() - t0) / static_cast<double>(reps);
}

struct Csv {
    FILE* f;
    std::string build, launch;
    void row(const std::string& workload, const char* lib, int sample, double ns, size_t bytes) {
        std::fprintf(f, "%s,%s,%s,%s,%d,%.1f,%zu\n", build.c_str(), launch.c_str(), workload.c_str(), lib, sample, ns, bytes);
    }
};

void paired(Csv& csv, const std::string& workload, size_t bytes, int samples, const std::function<void()>& hj, const std::function<void()>& yy) {
    const size_t rh = calibrate(hj), ry = calibrate(yy);
    for (int s = 0; s < samples; ++s) {
        double th, ty;
        if (s % 2 == 0) { th = time_ns(hj, rh); ty = time_ns(yy, ry); }
        else { ty = time_ns(yy, ry); th = time_ns(hj, rh); }
        csv.row(workload, "hyperjson", s, th, bytes);
        csv.row(workload, "yyjson", s, ty, bytes);
    }
    std::fprintf(stderr, "  %-28s done\n", workload.c_str());
}

[[noreturn]] void mismatch(const std::string& what) {
    std::fprintf(stderr, "MISMATCH: %s\n", what.c_str());
    std::exit(2);
}

// Do a hyperjson tree and a yyjson tree hold the same value? (Compared through text: the
// hyperjson output is read back by yyjson and compared with yyjson_equals.)
bool same_tree(const hyperjson::Document& d, yyjson_doc* y) {
    const std::string out = d.root().to_string();
    yyjson_doc* back = yyjson_read(out.data(), out.size(), 0);
    const bool ok = back && yyjson_equals(yyjson_doc_get_root(back), yyjson_doc_get_root(y));
    yyjson_doc_free(back);
    return ok;
}

std::string user_records() {  // about 10 MB; members the struct does not have are skipped
    std::string big = "[";
    for (int i = 0; i < 50000; i++) {
        if (i) big += ',';
        big += "{\"id\":" + std::to_string(i) + ",\"name\":\"user number " + std::to_string(i) + "\",\"email\":\"user" + std::to_string(i) +
               "@example.com\",\"verified\":true,\"bio\":\"some long unused text here to be skipped over quickly\",\"geo\":{\"lat\":1.5,\"lon\":-2.25},\"followers\":[1,2,3,4,5]}";
    }
    return big + "]";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: %s datadir out.csv build-label launch-id [samples]\n", argv[0]); return 1; }
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);  // ask for a performance core (no hard pinning on macOS)
#endif
    const std::string dir = argv[1];
    Csv csv{std::fopen(argv[2], "a"), argv[3], argv[4]};
    if (!csv.f) { std::perror(argv[2]); return 1; }
    const int samples = argc > 5 ? std::atoi(argv[5]) : 31;

    const char* files[] = {"gen/records.json", "gen/tiny_objects.json", "citm_catalog.json", "canada.json", "mesh.json",
                           "twitter.json", "github_events.json", "gsoc-2018.json", "update-center.json", "gen/strings_escape_heavy.json"};
    for (const char* f : files) {
        const std::string text = slurp(dir + "/" + f);
        if (text.empty()) { std::fprintf(stderr, "missing %s (run make fetch-real)\n", f); return 1; }
        std::string name = f;
        if (name.rfind("gen/", 0) == 0) name = name.substr(4);

        hyperjson::Document d;
        if (d.parse(text) != hyperjson::Error::Ok) mismatch("hyperjson rejects " + name);
        yyjson_doc* y = yyjson_read(text.data(), text.size(), 0);
        if (!y) mismatch("yyjson rejects " + name);
        if (!same_tree(d, y)) mismatch("trees differ: " + name);
        {   // writing: both outputs read back as the same value
            size_t len = 0;
            char* a = d.root().write(&len);
            yyjson_doc* ya = yyjson_read(a, len, 0);
            size_t ylen = 0;
            char* b = yyjson_write(y, 0, &ylen);
            yyjson_doc* yb = yyjson_read(b, ylen, 0);
            if (!ya || !yb || !yyjson_equals(yyjson_doc_get_root(ya), yyjson_doc_get_root(yb))) mismatch("written text differs: " + name);
            yyjson_doc_free(ya); yyjson_doc_free(yb); std::free(a); std::free(b);
        }

        paired(csv, "parse:" + name, text.size(), samples,
               [&] { hyperjson::Document t; if (t.parse(text) != hyperjson::Error::Ok) std::abort(); },
               [&] { yyjson_doc* t = yyjson_read(text.data(), text.size(), 0); if (!t) std::abort(); yyjson_doc_free(t); });
        paired(csv, "write:" + name, text.size(), samples,
               [&] { size_t len = 0; char* s = d.root().write(&len); if (!s) std::abort(); std::free(s); },
               [&] { size_t len = 0; char* s = yyjson_write(y, 0, &len); if (!s) std::abort(); std::free(s); });
        yyjson_doc_free(y);
    }

    {   // struct mapping
        const std::string big = user_records();
        auto yy_copy = [&](std::vector<User>& o) {
            yyjson_doc* doc = yyjson_read(big.data(), big.size(), 0);
            yyjson_val* r = yyjson_doc_get_root(doc);
            size_t i, n;
            yyjson_val* e;
            yyjson_arr_foreach(r, i, n, e) {
                User u;
                u.id = yyjson_get_sint(yyjson_obj_get(e, "id"));
                u.name = yyjson_get_str(yyjson_obj_get(e, "name"));
                if (yyjson_val* m = yyjson_obj_get(e, "email"); m && yyjson_is_str(m)) u.email = yyjson_get_str(m);
                u.verified = yyjson_get_bool(yyjson_obj_get(e, "verified"));
                o.push_back(std::move(u));
            }
            yyjson_doc_free(doc);
        };
        std::vector<User> a, b;
        if (hyperjson::from_json(big, a) != hyperjson::Error::Ok) mismatch("from_json failed");
        yy_copy(b);
        if (a.size() != 50000) mismatch("from_json: wrong record count");
        for (size_t i = 0; i < a.size(); ++i)  // every field of every record
            if (!(a[i] == b[i])) mismatch("struct contents differ at record " + std::to_string(i));
        paired(csv, "serde:user_records_10MB", big.size(), samples,
               [&] { std::vector<User> o; if (hyperjson::from_json(big, o) != hyperjson::Error::Ok) std::abort(); },
               [&] { std::vector<User> o; yy_copy(o); });
    }
    std::fclose(csv.f);
    return 0;
}
