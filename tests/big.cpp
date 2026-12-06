/**
 * tests/big.cpp — documents larger than 4 GiB (opt-in: needs ~5 GB of RAM, `make test-big`).
 * Offsets past 2^32 must work in every entry point; simdjson stops at 4 GiB.
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_parallel.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>

struct Sum {
    long long sum = 0;
    size_t n = 0;
    void on_object_begin() { ++n; }
    void on_object_end() {}
    void on_array_begin() { ++n; }
    void on_array_end() {}
    void on_key(std::string_view) {}
    void on_string(std::string_view) { ++n; }
    void on_int64(int64_t v, const char*) { ++n; sum += v; }
    void on_uint64(uint64_t, const char*) { ++n; }
    void on_double(double, const char*) { ++n; }
    void on_bool(bool) { ++n; }
    void on_null() { ++n; }
};

static double secs(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

static void check(const char* name, const std::string& head, char fill, size_t fill_len, const std::string& tail, size_t second_off, long long want_sum, size_t want_n) {
    const size_t len = head.size() + fill_len + tail.size();
    hyperjson::PaddedBuffer buf;
    buf.allocate(len);
    std::memcpy(buf.ptr, head.data(), head.size());
    std::memset(buf.ptr + head.size(), fill, fill_len);
    std::memcpy(buf.ptr + head.size() + fill_len, tail.data(), tail.size());
    const size_t tail_off = head.size() + fill_len;

    auto t0 = std::chrono::steady_clock::now();
    Sum s;
    assert(hyperjson::parse_sax(buf.view(), s) == hyperjson::Error::Ok);
    assert(s.sum == want_sum && s.n == want_n);
    std::printf("  %-26s %.2f GiB  parse_sax %.2fs", name, double(len) / (1ull << 30), secs(t0));

    t0 = std::chrono::steady_clock::now();
    std::vector<size_t> hits;
    assert(hyperjson::query_path(buf.view(), {"a"}, [&](const char* v) { hits.push_back(static_cast<size_t>(v - buf.data())); }) == hyperjson::Error::Ok);
    assert(hits.size() == 2 && hits[0] == 5 && hits[1] > (1ull << 32) && hits[1] == tail_off + second_off);
    std::printf("  query_path %.2fs", secs(t0));

    t0 = std::chrono::steady_clock::now();
    hits.clear();
    hyperjson::Parser p;
    assert(p.fused_for_each_field(buf.view(), "a", [&](const char* v) { hits.push_back(static_cast<size_t>(v - buf.data())); }) == hyperjson::Error::Ok);
    assert(hits.size() == 2 && hits[1] == tail_off + second_off);
    std::printf("  fused %.2fs", secs(t0));

    t0 = std::chrono::steady_clock::now();
    hits.clear();
    hyperjson::ThreadPool pool;
    assert(hyperjson::fused_for_each_field_parallel(pool, buf, "a", [&](const char* v) { hits.push_back(static_cast<size_t>(v - buf.data())); }) == hyperjson::Error::Ok);
    assert(hits.size() == 2 && hits[0] == 5 && hits[1] == tail_off + second_off);
    std::printf("  parallel %.2fs", secs(t0));

    t0 = std::chrono::steady_clock::now();
    assert(p.scan(buf) == hyperjson::Error::Ok);
    hyperjson::Cursor c(p.index);
    size_t seen = 0;
    assert(c.for_each_object([&](std::string_view k, hyperjson::Cursor& v) {
        if (k == "a") { ++seen; int64_t x; return v.read_i64(x); }
        return v.skip_value();
    }) == hyperjson::Error::Ok);
    assert(seen == 2);
    std::printf("  scan+cursor %.2fs\n", secs(t0));
}

int main() {
    constexpr size_t kFill = (4ull << 30) + (300ull << 20);  // 4.3 GiB
    std::printf("hyperjson big-document test (ISA %s)\n", hyperjson::detail::Isa::name);
    // whitespace between values; the second "a" sits beyond offset 2^32
    check("whitespace", R"({"a":1,"b":)", ' ', kFill, R"([2,{"c":"x"}],"a":3})", 18, 1 + 2 + 3, 7);
    // one enormous string, with a key hiding inside it that must not match
    check("one 4.3 GiB string", R"({"a":1,"s":")", 'x', kFill, R"(","a":4})", 6, 1 + 4, 4);
    std::printf("ok\n");
    return 0;
}
