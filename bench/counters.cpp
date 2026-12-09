/**
 * bench/counters.cpp — hardware counters per operation, hyperjson vs yyjson, split by stage.
 *
 *   make bench-counters && build/bench_counters data out.csv <build-label> [rounds]
 *   macOS: counters need root (Apple's private kperf interface): sudo build/bench_counters ...
 *          Without root it still reports time.
 *   Linux: perf_event_open; needs kernel.perf_event_paranoid <= 2 (user-space events).
 *   HJ_ONLY="tiny_objects.json parse:dom" runs only the operations whose "workload op" contains it.
 *
 * For every file, these operations run on the same input, each repeated until it lasts
 * about 20 ms, 7 times; the CSV row holds the median per operation of each counter:
 *   parse:validate   hyperjson::validate (stage 1 + grammar, numbers checked, no values kept)
 *   parse:sax_empty  parse_sax with a typed visitor that only consumes the values
 *   parse:sax_store  + one 8-byte store per event (values, keys, container begin/end)
 *   parse:sax_stack  + a container stack whose begin words are back-patched at the end
 *   parse:dom        Document::parse (the real tape, from a copy of the input)
 *   parse:yyjson     yyjson_read (the whole tree)
 *   write:hyperjson / write:yyjson   minified writes of an already built tree
 *   serde:from_json / serde:hand_sax / serde:yyjson   10 MB of user records into structs
 * The SAX event count of each file is reported too, so costs can be read per event.
 * CSV: platform,build,workload,op,metric,per_op,bytes,events
 */
#include "hyperjson/hyperjson_dom.hpp"
#include "hyperjson/hyperjson_serde.hpp"
#include "yyjson.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <sys/resource.h>

#if defined(__APPLE__)
#include <dlfcn.h>
#include <pthread.h>
#elif defined(__linux__)
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace {

// ---------------------------------------------------------------------------------------------
// Counters: a fixed list of events, each either available or not. read() fills raw totals.
struct Counters {
    std::vector<std::string> names;
    bool ok = false;
    std::string why;  // why there are no counters
    double counted = 1.0;  // Linux: the smallest share of any interval that an event was on the PMU (1 = never multiplexed)
    bool init();
    // Raw totals. On Linux, en / run (when given) get each event's time enabled and time running, so that a caller can scale the
    // change over an interval: (end - start) * d_enabled / d_running. Scaling each total first and subtracting is not the same
    // thing, and can make a count go down.
    void read(std::vector<double>& out, std::vector<double>* en = nullptr, std::vector<double>* run = nullptr);
};

#if defined(__APPLE__)
// Apple's kperf / kperfdata (private frameworks). Function signatures as used by the public
// kpc demos (e.g. ibireme's kpc_demo.c); only the calls below are needed.
namespace kp {
struct Db; struct Cfg; struct Ev;
int (*force_get)(int*); int (*force_set)(int);
int (*set_counting)(uint32_t); int (*set_thread_counting)(uint32_t); int (*set_config)(uint32_t, uint64_t*);
int (*get_thread_counters)(uint32_t, uint32_t, uint64_t*);
int (*db_create)(const char*, Db**); int (*cfg_create)(Db*, Cfg**); int (*cfg_force)(Cfg*);
int (*db_event)(Db*, const char*, Ev**); int (*cfg_add)(Cfg*, Ev**, uint32_t, uint32_t*);
int (*cfg_classes)(Cfg*, uint32_t*); int (*cfg_count)(Cfg*, size_t*); int (*cfg_map)(Cfg*, size_t*, size_t); int (*cfg_kpc)(Cfg*, uint64_t*, size_t);
size_t map[32];
}  // namespace kp

bool Counters::init() {
    void* a = dlopen("/System/Library/PrivateFrameworks/kperf.framework/kperf", RTLD_LAZY);
    void* b = dlopen("/System/Library/PrivateFrameworks/kperfdata.framework/kperfdata", RTLD_LAZY);
    if (!a || !b) { why = "kperf frameworks not found"; return false; }
#define HJ_SYM(lib, var, name) if (!(*reinterpret_cast<void**>(&kp::var) = dlsym(lib, name))) { why = "missing " name; return false; }
    HJ_SYM(a, force_get, "kpc_force_all_ctrs_get") HJ_SYM(a, force_set, "kpc_force_all_ctrs_set")
    HJ_SYM(a, set_counting, "kpc_set_counting") HJ_SYM(a, set_thread_counting, "kpc_set_thread_counting")
    HJ_SYM(a, set_config, "kpc_set_config") HJ_SYM(a, get_thread_counters, "kpc_get_thread_counters")
    HJ_SYM(b, db_create, "kpep_db_create") HJ_SYM(b, cfg_create, "kpep_config_create")
    HJ_SYM(b, cfg_force, "kpep_config_force_counters") HJ_SYM(b, db_event, "kpep_db_event")
    HJ_SYM(b, cfg_add, "kpep_config_add_event") HJ_SYM(b, cfg_classes, "kpep_config_kpc_classes")
    HJ_SYM(b, cfg_count, "kpep_config_kpc_count") HJ_SYM(b, cfg_map, "kpep_config_kpc_map") HJ_SYM(b, cfg_kpc, "kpep_config_kpc")
#undef HJ_SYM
    int force = 0;
    if (kp::force_get(&force) != 0) { why = "kperf needs root (run with sudo)"; return false; }
    kp::Db* db = nullptr; kp::Cfg* cfg = nullptr;
    if (kp::db_create(nullptr, &db) || kp::cfg_create(db, &cfg) || kp::cfg_force(cfg)) { why = "kpep config failed"; return false; }
    const char* want[] = {"FIXED_CYCLES", "FIXED_INSTRUCTIONS", "INST_BRANCH", "BRANCH_MISPRED_NONSPEC",
                          "BRANCH_INDIR_MISPRED_NONSPEC", "L1D_CACHE_MISS_LD_NONSPEC", "MAP_DISPATCH_BUBBLE", "MAP_STALL_DISPATCH"};
    for (const char* n : want) {
        kp::Ev* ev = nullptr;
        if (kp::db_event(db, n, &ev) || kp::cfg_add(cfg, &ev, 0, nullptr)) continue;
        names.push_back(n);
    }
    uint32_t classes = 0; size_t regs_n = 0; uint64_t regs[32] = {};
    if (kp::cfg_classes(cfg, &classes) || kp::cfg_count(cfg, &regs_n) || kp::cfg_map(cfg, kp::map, sizeof kp::map) || kp::cfg_kpc(cfg, regs, sizeof regs)) { why = "kpep mapping failed"; return false; }
    if (kp::force_set(1)) { why = "kpc_force_all_ctrs_set failed"; return false; }
    if ((classes & 2) && regs_n && kp::set_config(classes, regs)) { why = "kpc_set_config failed"; return false; }
    if (kp::set_counting(classes) || kp::set_thread_counting(classes)) { why = "kpc_set_counting failed"; return false; }
    std::atexit([] { kp::set_counting(0); kp::set_thread_counting(0); kp::force_set(0); });
    return ok = true;
}
void Counters::read(std::vector<double>& out, std::vector<double>*, std::vector<double>*) {
    uint64_t buf[32] = {};
    kp::get_thread_counters(0, 32, buf);
    out.resize(names.size());
    for (size_t i = 0; i < names.size(); ++i) out[i] = static_cast<double>(buf[kp::map[i]]);
}

#elif defined(__linux__)
std::vector<int> g_fds;
bool Counters::init() {
    struct E { const char* name; uint32_t type; uint64_t config; };
    const uint64_t l1d_miss = PERF_COUNT_HW_CACHE_L1D | (PERF_COUNT_HW_CACHE_OP_READ << 8) | (PERF_COUNT_HW_CACHE_RESULT_MISS << 16);
    const uint64_t llc_miss = PERF_COUNT_HW_CACHE_LL | (PERF_COUNT_HW_CACHE_OP_READ << 8) | (PERF_COUNT_HW_CACHE_RESULT_MISS << 16);
    const E want[] = {
        {"cycles", PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES},
        {"instructions", PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS},
        {"branches", PERF_TYPE_HARDWARE, PERF_COUNT_HW_BRANCH_INSTRUCTIONS},
        {"branch_misses", PERF_TYPE_HARDWARE, PERF_COUNT_HW_BRANCH_MISSES},
        {"cache_references", PERF_TYPE_HARDWARE, PERF_COUNT_HW_CACHE_REFERENCES},
        {"cache_misses", PERF_TYPE_HARDWARE, PERF_COUNT_HW_CACHE_MISSES},
        {"l1d_read_misses", PERF_TYPE_HW_CACHE, l1d_miss},
        {"llc_read_misses", PERF_TYPE_HW_CACHE, llc_miss},
        {"stalled_cycles_frontend", PERF_TYPE_HARDWARE, PERF_COUNT_HW_STALLED_CYCLES_FRONTEND},
        {"stalled_cycles_backend", PERF_TYPE_HARDWARE, PERF_COUNT_HW_STALLED_CYCLES_BACKEND},
    };
    for (const E& e : want) {
        perf_event_attr a{};
        a.size = sizeof a; a.type = e.type; a.config = e.config;
        a.exclude_kernel = 1; a.exclude_hv = 1;
        a.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        const int fd = static_cast<int>(syscall(SYS_perf_event_open, &a, 0, -1, -1, 0));
        if (fd < 0) continue;
        g_fds.push_back(fd);
        names.push_back(e.name);
    }
    if (names.empty()) { why = "perf_event_open failed for every hardware event"; return false; }
    return ok = true;
}
void Counters::read(std::vector<double>& out, std::vector<double>* en, std::vector<double>* run) {
    out.assign(names.size(), 0);
    if (en) en->assign(names.size(), 0);
    if (run) run->assign(names.size(), 0);
    for (size_t i = 0; i < g_fds.size(); ++i) {
        uint64_t v[3] = {};
        if (::read(g_fds[i], v, sizeof v) != sizeof v) continue;
        out[i] = static_cast<double>(v[0]);
        if (en) (*en)[i] = static_cast<double>(v[1]);
        if (run) (*run)[i] = static_cast<double>(v[2]);
    }
}
#else
bool Counters::init() { why = "no counter interface on this platform"; return false; }
void Counters::read(std::vector<double>& out, std::vector<double>*, std::vector<double>*) { out.clear(); }
#endif

// ---------------------------------------------------------------------------------------------
double now_ns() { return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

struct Runner {
    Counters c;
    FILE* csv;
    std::string platform, build;
    int rounds = 7;

    template <class F>
    void run(const std::string& workload, const char* op, size_t bytes, size_t events, F&& f) {
        // HJ_ONLY=<substring of "workload op">: run only the matching operations (for perf record)
        static const char* only = std::getenv("HJ_ONLY");
        if (only && (workload + " " + op).find(only) == std::string::npos) return;
        f();
        const double t0 = now_ns(); f(); const double one = now_ns() - t0;
        const size_t reps = std::max<size_t>(1, static_cast<size_t>(20e6 / std::max(one, 1.0)));
        std::vector<std::vector<double>> per(c.names.size() + 1);
        std::vector<double> flt, sys;   // minor page faults and kernel (system) time per call: the counters above count user space only
        std::vector<double> a, b, ae, ar, be, br;
        for (int r = 0; r < rounds; ++r) {
            c.read(a, &ae, &ar);
            rusage ru0{}, ru1{};
            getrusage(RUSAGE_SELF, &ru0);
            const double s = now_ns();
            for (size_t i = 0; i < reps; ++i) f();
            const double e = now_ns();
            getrusage(RUSAGE_SELF, &ru1);
            c.read(b, &be, &br);
            flt.push_back(static_cast<double>(ru1.ru_minflt - ru0.ru_minflt) / static_cast<double>(reps));
            sys.push_back(((ru1.ru_stime.tv_sec - ru0.ru_stime.tv_sec) * 1e9 + (ru1.ru_stime.tv_usec - ru0.ru_stime.tv_usec) * 1e3) / static_cast<double>(reps));
            per[0].push_back((e - s) / static_cast<double>(reps));
            for (size_t k = 0; k < c.names.size(); ++k) {
                double d = b[k] - a[k];
                const double de = k < be.size() ? be[k] - ae[k] : 0, dr = k < br.size() ? br[k] - ar[k] : 0;   // Linux: time enabled / running over this interval
                if (de > 0 && dr > 0) {
                    c.counted = std::min(c.counted, dr / de);
                    d *= de / dr;   // scaled when multiplexed
                }
                per[k + 1].push_back(d / static_cast<double>(reps));
            }
        }
        auto med = [](std::vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; };
        auto row = [&](const char* metric, double v) {
            std::fprintf(csv, "%s,%s,%s,%s,%s,%.3f,%zu,%zu\n", platform.c_str(), build.c_str(), workload.c_str(), op, metric, v, bytes, events);
        };
        const double ns = med(per[0]);
        row("ns", ns);
        row("minor_faults", med(flt));
        row("kernel_ns", med(sys));
        double cyc = 0, ins = 0, brm = 0;
        for (size_t k = 0; k < c.names.size(); ++k) {
            const double v = med(per[k + 1]);
            row(c.names[k].c_str(), v);
            const std::string& n = c.names[k];
            if (n == "cycles" || n == "FIXED_CYCLES") cyc = v;
            if (n == "instructions" || n == "FIXED_INSTRUCTIONS") ins = v;
            if (n == "branch_misses" || n == "BRANCH_MISPRED_NONSPEC") brm = v;
        }
        std::fprintf(stderr, "  %-30s %-16s %8.3f GB/s  faults/op %.1f  kernel %.0f%%", workload.c_str(), op, static_cast<double>(bytes) / ns, med(flt), 100 * med(sys) / ns);
        if (cyc > 0) std::fprintf(stderr, "  cyc/B %.3f  ins/B %.3f  IPC %.2f  brmiss/kB %.2f", cyc / bytes, ins / bytes, ins / cyc, brm * 1000 / bytes);
        if (cyc > 0 && events) std::fprintf(stderr, "  cyc/event %.2f", cyc / events);
        std::fprintf(stderr, "\n");
    }
};

// ---------------------------------------------------------------------------------------------
// Visitors for the stage variants (typed numbers + string flags: the same SAX path the DOM uses).
struct Consume {
    size_t n = 0; int64_t si = 0; uint64_t su = 0; double sd = 0;
    void on_object_begin() { ++n; } void on_object_end() {} void on_array_begin() { ++n; } void on_array_end() {}
    void on_key(std::string_view k, bool) { n += k.size(); } void on_string(std::string_view s, bool) { n += s.size(); }
    void on_int64(int64_t v, const char*) { si += v; } void on_uint64(uint64_t v, const char*) { su += v; }
    void on_double(double d, const char*) { sd += d; } void on_bool(bool b) { n += b; } void on_null() { ++n; }
};
struct Count {  // events, as the automaton delivers them
    size_t n = 0;
    void on_object_begin() { ++n; } void on_object_end() { ++n; } void on_array_begin() { ++n; } void on_array_end() { ++n; }
    void on_key(std::string_view, bool) { ++n; } void on_string(std::string_view, bool) { ++n; }
    void on_int64(int64_t, const char*) { ++n; } void on_uint64(uint64_t, const char*) { ++n; }
    void on_double(double, const char*) { ++n; } void on_bool(bool) { ++n; } void on_null() { ++n; }
};
struct Store {
    uint64_t* w;
    HYPERJSON_INLINE void st(uint64_t x) { *w++ = x; }
    static uint64_t sv(std::string_view s) { return static_cast<uint64_t>(s.size()) << 36 | static_cast<uint64_t>(reinterpret_cast<uintptr_t>(s.data()) & 0xFFFFFFFFFULL); }
    void on_object_begin() { st(1); } void on_object_end() { st(2); } void on_array_begin() { st(3); } void on_array_end() { st(4); }
    void on_key(std::string_view k, bool) { st(sv(k)); } void on_string(std::string_view s, bool) { st(sv(s)); }
    void on_int64(int64_t v, const char*) { st(static_cast<uint64_t>(v)); } void on_uint64(uint64_t v, const char*) { st(v); }
    void on_double(double d, const char*) { uint64_t x; std::memcpy(&x, &d, 8); st(x); } void on_bool(bool b) { st(b); } void on_null() { st(7); }
};
struct Stack : Store {  // the tape's store pattern: begin words patched with the end position
    uint64_t** sp;
    void open(uint64_t tag) { *sp++ = w; st(tag); }
    void close(uint64_t tag) { uint64_t* s = *--sp; *s |= static_cast<uint64_t>(w - s) << 8; st(tag); }
    void on_object_begin() { open(1); } void on_object_end() { close(2); } void on_array_begin() { open(3); } void on_array_end() { close(4); }
};

// ---------------------------------------------------------------------------------------------
struct User {
    int64_t id = 0;
    std::string name;
    std::optional<std::string> email;
    bool verified = false;
    bool operator==(const User&) const = default;
};
HYPERJSON_FIELDS(User, id, name, email, verified)

std::string user_records() {  // the same input as bench_paired's serde workload
    std::string big = "[";
    for (int i = 0; i < 50000; i++) {
        if (i) big += ',';
        big += "{\"id\":" + std::to_string(i) + ",\"name\":\"user number " + std::to_string(i) + "\",\"email\":\"user" + std::to_string(i) +
               "@example.com\",\"verified\":true,\"bio\":\"some long unused text here to be skipped over quickly\",\"geo\":{\"lat\":1.5,\"lon\":-2.25},\"followers\":[1,2,3,4,5]}";
    }
    return big + "]";
}

// The struct filled by hand from SAX events: a lower bound for what a reader on this parser costs.
struct HandUsers {
    std::vector<User>* out;
    int depth = 0, field = -1;
    void on_object_begin() { if (++depth == 2) out->emplace_back(); field = -1; }
    void on_object_end() { --depth; }
    void on_array_begin() { ++depth; } void on_array_end() { --depth; }
    void on_key(std::string_view k, bool) {
        if (depth != 2) { field = -1; return; }
        field = k == "id" ? 0 : k == "name" ? 1 : k == "email" ? 2 : k == "verified" ? 3 : -1;
    }
    void on_string(std::string_view s, bool esc) {
        if (esc) std::abort();  // the input has no escapes
        if (depth != 2) return;
        if (field == 1) out->back().name.assign(s); else if (field == 2) out->back().email.emplace(s);
        field = -1;
    }
    void on_int64(int64_t v, const char*) { if (depth == 2 && field == 0) out->back().id = v; field = -1; }
    void on_uint64(uint64_t, const char*) { field = -1; }
    void on_double(double, const char*) { field = -1; }
    void on_bool(bool b) { if (depth == 2 && field == 3) out->back().verified = b; field = -1; }
    void on_null() { field = -1; }
};

void yy_users(const std::string& big, std::vector<User>& o) {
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
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: %s datadir out.csv build-label [rounds]\n", argv[0]); return 1; }
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    const char* platform = "macos-arm64";
#elif defined(__linux__) && defined(__x86_64__)
    const char* platform = "linux-x86_64";
#elif defined(__linux__)
    const char* platform = "linux-arm64";
#else
    const char* platform = "other";
#endif
    Runner R;
    R.platform = platform;
    R.build = argv[3];
    if (argc > 4) R.rounds = std::max(1, std::atoi(argv[4]));
    if (!R.c.init()) std::fprintf(stderr, "no hardware counters: %s (time only)\n", R.c.why.c_str());
    else { std::fprintf(stderr, "counters:"); for (auto& n : R.c.names) std::fprintf(stderr, " %s", n.c_str()); std::fprintf(stderr, "\n"); }
    R.csv = std::fopen(argv[2], "a");
    if (!R.csv) { std::perror(argv[2]); return 1; }

    const std::string dir = argv[1];
    const char* files[] = {"gen/records.json", "gen/tiny_objects.json", "citm_catalog.json", "canada.json", "mesh.json",
                           "twitter.json", "github_events.json", "gsoc-2018.json", "update-center.json", "gen/strings_escape_heavy.json"};
    for (const char* f : files) {
        const std::string text = slurp(dir + "/" + f);
        if (text.empty()) { std::fprintf(stderr, "missing %s (run make fetch-real)\n", f); return 1; }
        std::string name = f;
        if (name.rfind("gen/", 0) == 0) name = name.substr(4);
        const hyperjson::PaddedBuffer buf(text);
        hyperjson::Parser p;
        Count cnt;
        if (p.parse_sax(buf, cnt) != hyperjson::Error::Ok) { std::fprintf(stderr, "rejects %s\n", f); return 2; }
        const size_t ev = cnt.n, n = text.size();
        std::vector<uint64_t> mem(ev + 64), *memp = &mem;
        std::vector<uint64_t*> stk(4096);

        R.run(name, "parse:validate", n, ev, [&] { if (hyperjson::validate(p, buf) != hyperjson::Error::Ok) std::abort(); });
        R.run(name, "parse:sax_empty", n, ev, [&] { Consume v; if (p.parse_sax(buf, v) != hyperjson::Error::Ok) std::abort(); asm volatile("" ::"r"(v.n), "r"(v.si), "r"(v.su), "r"(v.sd)); });
        R.run(name, "parse:sax_store", n, ev, [&] { Store v{memp->data()}; if (p.parse_sax(buf, v) != hyperjson::Error::Ok) std::abort(); asm volatile("" ::"r"(v.w) : "memory"); });
        R.run(name, "parse:sax_stack", n, ev, [&] { Stack v; v.w = memp->data(); v.sp = stk.data(); if (p.parse_sax(buf, v) != hyperjson::Error::Ok) std::abort(); asm volatile("" ::"r"(v.w) : "memory"); });
        R.run(name, "parse:dom", n, ev, [&] { hyperjson::Document d; if (d.parse(text) != hyperjson::Error::Ok) std::abort(); });
        R.run(name, "parse:yyjson", n, ev, [&] { yyjson_doc* d = yyjson_read(text.data(), n, 0); if (!d) std::abort(); yyjson_doc_free(d); });

        hyperjson::Document d;
        if (d.parse(text) != hyperjson::Error::Ok) return 2;
        yyjson_doc* y = yyjson_read(text.data(), n, 0);
        R.run(name, "write:hyperjson", n, ev, [&] { size_t len = 0; char* s = d.root().write(&len); if (!s) std::abort(); std::free(s); });
        R.run(name, "write:yyjson", n, ev, [&] { size_t len = 0; char* s = yyjson_write(y, 0, &len); if (!s) std::abort(); std::free(s); });
        yyjson_doc_free(y);
    }

    const std::string big = user_records();
    {   // every field of every record must agree before timing
        std::vector<User> a, b, c;
        if (hyperjson::from_json(big, a) != hyperjson::Error::Ok) return 2;
        HandUsers h{&b};
        if (hyperjson::parse_sax(big, h) != hyperjson::Error::Ok) return 2;
        yy_users(big, c);
        if (a != c || b != c) { std::fprintf(stderr, "MISMATCH: struct readers disagree\n"); return 2; }
    }
    const hyperjson::PaddedBuffer bigbuf(big);
    hyperjson::Parser p;
    Count cnt;
    if (p.parse_sax(bigbuf, cnt) != hyperjson::Error::Ok) return 2;
    R.run("user_records_10MB", "serde:from_json", big.size(), cnt.n, [&] { std::vector<User> o; if (hyperjson::from_json(big, o) != hyperjson::Error::Ok) std::abort(); });
    R.run("user_records_10MB", "serde:hand_sax", big.size(), cnt.n, [&] { std::vector<User> o; HandUsers h{&o}; if (hyperjson::parse_sax(big, h) != hyperjson::Error::Ok) std::abort(); });
    R.run("user_records_10MB", "serde:yyjson", big.size(), cnt.n, [&] { std::vector<User> o; yy_users(big, o); });
#if defined(__linux__)
    if (R.c.ok) std::fprintf(stderr, "events were on the PMU for at least %.0f%% of the time (below 100%% the counts are scaled estimates)\n", 100 * R.c.counted);
#endif
    std::fclose(R.csv);
    return 0;
}
