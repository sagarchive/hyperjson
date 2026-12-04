/**
 * bench_hyperjson.cpp — 9-workload (14-row) benchmark & verification suite
 *
 * Head-to-head against a single hand-written baseline:
 *   - simdjson-style AVX-512 "icelake" 2-stage (64B ZMM + 8-way unrolled uint32_t tape),
 *     with per-block UTF-8 validation reusing hyperjson's own validator so both sides
 *     do the same validation work.
 * versus hyperjson AVX-512 (bitmask tape + 256B VPCLMULQDQ + fused + VBMI2).
 *
 * Every row's result is checked against the generator's expected value (and the minify
 * output against a scalar minifier) before timing; any mismatch exits with status 1.
 * Timing columns show min-of-5 batches with the median of the 5 in parentheses.
 *
 * Build & run:
 *   g++ -O3 -march=native -std=c++20 bench_hyperjson.cpp -o bench_hyperjson && ./bench_hyperjson
 */

#include "hyperjson.hpp"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>

using Clock = std::chrono::steady_clock;

// ============================================================================
// 1. Faithful simdjson-style AVX-512 ("icelake") 2-Stage Baseline
//    Uses 64-byte ZMM loads + vpshufb + pclmulqdq + 8-way unrolled uint32_t tape
// ============================================================================
class SimdJsonAvx512Baseline {
public:
    std::vector<uint32_t> struct_indices;
    size_t num_indices = 0;

    alignas(64) static constexpr uint8_t LO_LUT[64] = {
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00,
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00,
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00,
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00
    };
    alignas(64) static constexpr uint8_t HI_LUT[64] = {
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };

    hyperjson::Error stage1_avx512(const uint8_t* data, size_t len) noexcept {
        if (struct_indices.size() < len + 64) {
            struct_indices.resize(len + 64);
        }
        num_indices = 0;
#if HYPERJSON_HAS_AVX512
        const __m512i lo_lut  = _mm512_load_si512(LO_LUT);
        const __m512i hi_lut  = _mm512_load_si512(HI_LUT);
        const __m512i mask_0f = _mm512_set1_epi8(0x0F);
        const __m512i op_bits = _mm512_set1_epi8(0x07);
        const __m512i ws_bits = _mm512_set1_epi8(0x18);
        const __m512i v_quote = _mm512_set1_epi8('"');
        const __m512i v_bs    = _mm512_set1_epi8('\\');
        const __m512i v_ctrl  = _mm512_set1_epi8(0x20);

        uint64_t prev_escaped = 0;
        uint64_t prev_in_string = 0;
        uint64_t prev_non_scalar = 1;
        uint64_t ctrl_err = 0;
        hyperjson::detail::Avx512Utf8Validator utf8;
        uint32_t* out_base = struct_indices.data();
        size_t out_n = 0;

        for (size_t idx = 0; idx < len; idx += 64) {
            __m512i v = _mm512_loadu_si512(data + idx);
            uint64_t valid_mask = (idx + 64 <= len) ? ~0ULL : ((1ULL << (len - idx)) - 1ULL);

            // Per-block UTF-8 validation with hyperjson's validator (ASCII fast path when
            // no byte has the high bit set), same work as hyperjson with validate_utf8=true.
            if (HYPERJSON_LIKELY(_mm512_movepi8_mask(v) == 0)) utf8.check_ascii_fast(v);
            else utf8.check_utf8_bytes(v);

            uint64_t bs  = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_bs));
            uint64_t esc = hyperjson::detail::compute_escaped_mask(bs, prev_escaped);
            uint64_t q   = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_quote)) & ~esc;

            uint64_t s = static_cast<uint64_t>(_mm_cvtsi128_si64(
                _mm_clmulepi64_si128(_mm_cvtsi64_si128(static_cast<int64_t>(q)), _mm_set1_epi8(-1), 0x00)));
            s ^= prev_in_string;
            prev_in_string = static_cast<uint64_t>(static_cast<int64_t>(s) >> 63);
            ctrl_err |= (static_cast<uint64_t>(_mm512_cmplt_epu8_mask(v, v_ctrl)) & s & valid_mask);

            __m512i v_lo = _mm512_and_si512(v, mask_0f);
            __m512i v_hi = _mm512_and_si512(_mm512_srli_epi16(v, 4), mask_0f);
            __m512i cls  = _mm512_and_si512(_mm512_shuffle_epi8(lo_lut, v_lo),
                                            _mm512_shuffle_epi8(hi_lut, v_hi));
            uint64_t op_m = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, op_bits));
            uint64_t ws_m = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, ws_bits));

            uint64_t str_all = s | q;
            uint64_t non_scalar = ws_m | op_m | str_all;
            uint64_t scalar = ~non_scalar;
            uint64_t follows_non_scalar = (non_scalar << 1) | prev_non_scalar;
            prev_non_scalar = non_scalar >> 63;

            uint64_t bits = ((op_m & ~str_all) | (q & s) | (scalar & follows_non_scalar)) & valid_mask;

            // simdjson's famous 8-way unrolled bit-to-uint32_t extraction!
            uint32_t base = static_cast<uint32_t>(idx);
            uint32_t cnt = hyperjson::detail::popcnt64(bits);
            uint32_t next_n = static_cast<uint32_t>(out_n) + cnt;
            if (bits) {
                out_base[out_n + 0] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 1] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 2] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 3] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 4] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 5] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 6] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                out_base[out_n + 7] = base + hyperjson::detail::ctz64(bits); bits &= bits - 1;
                if (HYPERJSON_UNLIKELY(cnt > 8)) {
                    size_t i = out_n + 8;
                    while (bits) {
                        out_base[i++] = base + hyperjson::detail::ctz64(bits);
                        bits &= bits - 1;
                    }
                }
            }
            out_n = next_n;
        }
        num_indices = out_n;
        if (prev_in_string != 0) return hyperjson::Error::UnclosedString;
        if (ctrl_err != 0) return hyperjson::Error::UnescapedControlChar;
        if (HYPERJSON_UNLIKELY(!utf8.is_ok())) return hyperjson::Error::InvalidUtf8;
        return hyperjson::Error::Ok;
#else
        (void)data; (void)len;
        return hyperjson::Error::Ok;
#endif
    }

    uint64_t query_sum_u64(const char* data, size_t len, const char* key, size_t klen) {
        if (stage1_avx512(reinterpret_cast<const uint8_t*>(data), len) != hyperjson::Error::Ok) return 0;
        const uint32_t* idx = struct_indices.data();
        const size_t n = num_indices;
        uint64_t sum = 0;
        for (size_t i = 0; i + 2 < n; ++i) {
            uint32_t p = idx[i];
            if (data[p] == '"' && data[p + 1 + klen] == '"' &&
                std::memcmp(data + p + 1, key, klen) == 0 &&
                data[idx[i + 1]] == ':') {
                uint64_t val = 0;
                if (hyperjson::detail::parse_u64_fast(data + idx[i + 2], val) == hyperjson::Error::Ok) {
                    sum += val;
                }
                i += 2;
            }
        }
        return sum;
    }

    double query_geojson_lon(const char* data, size_t len) {
        if (stage1_avx512(reinterpret_cast<const uint8_t*>(data), len) != hyperjson::Error::Ok) return 0.0;
        const uint32_t* idx = struct_indices.data();
        const size_t n = num_indices;
        double sum = 0.0;
        for (size_t i = 0; i + 3 < n; ++i) {
            uint32_t p = idx[i];
            if (data[p] == '"' && data[p + 12] == '"' &&
                std::memcmp(data + p + 1, "coordinates", 11) == 0 &&
                data[idx[i + 1]] == ':' && data[idx[i + 2]] == '[') {
                double lon = 0.0;
                hyperjson::detail::parse_double_fast(data + idx[i + 3], lon);
                sum += lon;
                i += 3;
            }
        }
        return sum;
    }
};

// ============================================================================
// 2. Classic Scalar Baseline
// ============================================================================
uint64_t scalar_query_sum(const char* data, size_t len, const char* target_key, size_t klen) {
    uint64_t sum = 0;
    size_t i = 0;
    while (i < len) {
        if (data[i] == '"') {
            size_t start = ++i;
            while (i < len) {
                if (data[i] == '\\') { i += 2; continue; }
                if (data[i] == '"') break;
                ++i;
            }
            size_t slen = i - start;
            ++i;
            if (slen == klen && std::memcmp(data + start, target_key, klen) == 0) {
                while (i < len && (data[i] == ' ' || data[i] == '\t' || data[i] == '\n' || data[i] == '\r')) ++i;
                if (i < len && data[i] == ':') {
                    ++i;
                    while (i < len && (data[i] == ' ' || data[i] == '\t' || data[i] == '\n' || data[i] == '\r')) ++i;
                    uint64_t v = 0;
                    while (i < len && data[i] >= '0' && data[i] <= '9') {
                        v = v * 10 + static_cast<uint64_t>(data[i] - '0');
                        ++i;
                    }
                    sum += v;
                }
            }
        } else {
            ++i;
        }
    }
    return sum;
}

// ============================================================================
// 3. Brutal Workload Generators
// ============================================================================
std::string gen_twitter(size_t n, uint64_t& sum_out, bool inject_tail_emoji = false) {
    std::string s;
    s.reserve(n * 360);
    s += "{\"search_metadata\":{\"count\":" + std::to_string(n) + "},\"statuses\":[\n";
    sum_out = 0;
    for (size_t i = 0; i < n; ++i) {
        uint64_t rt = (i * 37 + 13) % 5000;
        sum_out += rt;
        s += "  {\"id\":" + std::to_string(1400000000000000000ULL + i)
          + ",\"created_at\":\"Wed Dec 02 10:15:30 +0000 2026\""
          + ",\"text\":\"Benchmarking AVX-512 \\\"hyperjson\\\" with escaped \\\\ backslashes #" + std::to_string(i) + "\""
          + ",\"user\":{\"id\":" + std::to_string(100000 + i) + ",\"screen_name\":\"dev_" + std::to_string(i % 1000) + "\",\"verified\":" + ((i & 1) ? "true" : "false") + "}"
          + ",\"retweet_count\":" + std::to_string(rt)
          + ",\"favorite_count\":" + std::to_string(rt * 3 + 7)
          + ",\"lang\":\"en\"}";
        s += (i + 1 < n) ? ",\n" : "\n";
    }
    if (inject_tail_emoji) {
        s += "],\"tail\":\"\xF0\x9F\x9A\x80\"}\n";
    } else {
        s += "]}\n";
    }
    return s;
}

std::string gen_geojson(size_t n, double& lon_sum) {
    std::string s;
    s.reserve(n * 180);
    s += "{\"type\":\"FeatureCollection\",\"features\":[";
    lon_sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double lon = -122.4194 + static_cast<double>(i % 1000) * 0.00125;
        double lat = 37.7749 + static_cast<double>(i % 500) * 0.00075;
        lon_sum += lon;
        char buf[256];
        int k = std::snprintf(buf, sizeof(buf),
            "{\"type\":\"Feature\",\"id\":%zu,\"geometry\":{\"type\":\"Point\",\"coordinates\":[%.6f,%.6f]},\"properties\":{\"elevation\":%u,\"active\":true}}%s",
            i, lon, lat, static_cast<unsigned>((i * 19) % 4000), (i + 1 < n) ? "," : "");
        s.append(buf, static_cast<size_t>(k));
    }
    s += "]}";
    return s;
}

std::string gen_escape_heavy(size_t n) {
    std::string s;
    s.reserve(n * 220);
    s += "[";
    for (size_t i = 0; i < n; ++i) {
        s += "{\"payload\":\"{\\\"a\\\":\\\\\\\"b\\\\\\\",\\\"path\\\":\\\"C:\\\\\\\\Users\\\\\\\\dev\\\\\\\\file_"
          + std::to_string(i) + ".json\\\",\\\"quote\\\":\\\"\\\\\\\"hello\\\\\\\"\\\"}\",\"seq\":"
          + std::to_string(i) + "}";
        if (i + 1 < n) s += ",";
    }
    s += "]";
    return s;
}

std::string gen_unicode_heavy(size_t n) {
    std::string s;
    s.reserve(n * 260);
    s += "[";
    for (size_t i = 0; i < n; ++i) {
        // Heavy valid UTF-8: Japanese, Devanagari, Emoji (3-byte & 4-byte sequences)
        s += "{\"jp\":\"\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88\xE3\x83\x87\xE3\x83\xBC\xE3\x82\xBF\","
             "\"hi\":\"\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87\xE0\xA4\xA6\xE0\xA5\x81\xE0\xA4\xA8\xE0\xA4\xBF\xE0\xA4\xAF\xE0\xA4\xBE\","
             "\"em\":\"\xF0\x9F\x9A\x80\xF0\x9F\x94\xA5\xE2\x9A\xA1\xF0\x9F\x8C\x8D\",\"id\":"
          + std::to_string(i) + "}";
        if (i + 1 < n) s += ",";
    }
    s += "]";
    return s;
}

std::string gen_wide_nested(size_t n, uint64_t& target_sum) {
    std::string s;
    s.reserve(n * 650);
    s += "{\"items\":[";
    target_sum = 0;
    for (size_t i = 0; i < n; ++i) {
        uint64_t tv = (i * 17 + 5) % 10000;
        target_sum += tv;
        s += "{";
        for (int f = 0; f < 16; ++f) {
            s += "\"f" + std::to_string(f) + "\":{\"a\":" + std::to_string(f) + ",\"b\":[1,2,3],\"c\":\"val\"},";
        }
        s += "\"target_val\":" + std::to_string(tv) + "}";
        if (i + 1 < n) s += ",";
    }
    s += "]}";
    return s;
}

std::string gen_int_array(size_t count, uint64_t& expected_sum) {
    std::string s;
    s.reserve(count * 12);
    s += "[";
    expected_sum = 0;
    for (size_t i = 0; i < count; ++i) {
        uint64_t v = 100000000ULL + (i * 7919ULL) % 899999999ULL;
        expected_sum += v;
        s += std::to_string(v);
        if (i + 1 < count) s += ",";
    }
    s += "]";
    return s;
}

// Throughput of the fastest batch and of the median batch (5 batches per measurement).
struct Rate {
    double best;
    double median;
};

template <typename Fn>
Rate bench_gbps(size_t bytes, int iters, Fn&& fn) {
    for (int i = 0; i < 4; ++i) fn();
    std::array<double, 5> secs{};
    for (double& sec : secs) {
        auto t0 = Clock::now();
        for (int i = 0; i < iters; ++i) fn();
        auto t1 = Clock::now();
        sec = std::chrono::duration<double>(t1 - t0).count() / iters;
    }
    std::sort(secs.begin(), secs.end());
    const double gb = static_cast<double>(bytes) / 1e9;
    return Rate{gb / secs.front(), gb / secs[secs.size() / 2]};
}

std::string fmt_rate(const Rate& r) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.2f (%.2f)", r.best, r.median);
    return buf;
}

// Verdict uses the best-batch ratio; medians are shown so run-to-run spread is visible.
void print_row(const std::string& name, const Rate& sj512, const Rate& hj, const char* note = "") {
    double ratio = hj.best / sj512.best;
    const char* verdict = (ratio >= 1.05) ? "WIN" : (ratio >= 0.95 ? "TIE" : "LOSE <-- FIX!");
    std::cout << "  " << std::left << std::setw(38) << name
              << std::right << std::setw(17) << fmt_rate(sj512) << " GB/s"
              << std::setw(17) << fmt_rate(hj) << " GB/s"
              << std::setw(8) << std::fixed << std::setprecision(2) << ratio << "x  "
              << std::left << std::setw(14) << verdict << note << "\n";
}

// ============================================================================
// Result verification (runs once per row, outside the timed loops)
// ============================================================================
constexpr uint64_t kBadU64 = UINT64_MAX;  // returned by query functions on any unexpected error

int g_failures = 0;

void check_u64(const char* row, const char* side, uint64_t got, uint64_t expected) {
    if (got == expected) return;
    std::fprintf(stderr, "MISMATCH row %s [%s]: got %llu, expected %llu\n", row, side,
                 static_cast<unsigned long long>(got), static_cast<unsigned long long>(expected));
    ++g_failures;
}

void check_double(const char* row, const char* side, double got, double expected) {
    const double tol = 1e-9 * std::max(1.0, std::fabs(expected));
    if (std::fabs(got - expected) <= tol) return;  // false for NaN, so poisoned results fail
    std::fprintf(stderr, "MISMATCH row %s [%s]: got %.9f, expected %.9f\n", row, side, got, expected);
    ++g_failures;
}

void check_stage1(const char* row, SimdJsonAvx512Baseline& sj, hyperjson::Parser& hp,
                  const hyperjson::PaddedBuffer& buf) {
    hyperjson::Error e1 = sj.stage1_avx512(buf.ptr, buf.size());
    if (e1 != hyperjson::Error::Ok) {
        std::fprintf(stderr, "ERROR row %s [baseline]: stage-1 returned %s\n", row, hyperjson::error_name(e1));
        ++g_failures;
    }
    hyperjson::Error e2 = hp.scan(buf, true);
    if (e2 != hyperjson::Error::Ok) {
        std::fprintf(stderr, "ERROR row %s [hyperjson]: scan returned %s\n", row, hyperjson::error_name(e2));
        ++g_failures;
    }
}

// Reference minifier: strips ' ', \t, \n, \r outside strings, honouring backslash escapes.
std::string scalar_minify(const char* src, size_t len) {
    std::string out;
    out.reserve(len);
    bool in_str = false;
    for (size_t i = 0; i < len; ++i) {
        char c = src[i];
        if (in_str) {
            out += c;
            if (c == '\\' && i + 1 < len) out += src[++i];
            else if (c == '"') in_str = false;
        } else if (c == '"') {
            in_str = true;
            out += c;
        } else if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            out += c;
        }
    }
    return out;
}

int main() {
    std::cout << "=================================================================================================\n";
    std::cout << "  9 workloads, 14 rows: hyperjson vs simdjson-style AVX-512 (icelake) baseline\n";
    std::cout << "  Throughput columns: best of 5 batches (median of 5 in parentheses)\n";
    std::cout << "=================================================================================================\n";
    std::cout << "  " << std::left << std::setw(38) << "Workload"
              << std::right << std::setw(22) << "sj-AVX512"
              << std::setw(22) << "hyperjson"
              << std::setw(9) << "Ratio"
              << "  Verdict\n";
    std::cout << "-------------------------------------------------------------------------------------------------\n";

    hyperjson::Parser hp;
    SimdJsonAvx512Baseline sj;
    volatile uint64_t sink_u = 0;
    volatile double sink_d = 0.0;

    // 1. Twitter ASCII (4.1 MB)
    uint64_t tw_exp = 0;
    hyperjson::PaddedBuffer tw_buf(gen_twitter(12000, tw_exp, false));
    // Query functions return the sum, or kBadU64 on any unexpected error, so check_u64 catches failures.
    auto sj_tw_q_fn = [&]() -> uint64_t {
        return sj.query_sum_u64(tw_buf.data(), tw_buf.size(), "retweet_count", 13);
    };
    auto hj_tw_q_fn = [&]() -> uint64_t {
        if (hp.scan(tw_buf, true) != hyperjson::Error::Ok) return kBadU64;
        hyperjson::Cursor cur(hp.index);
        uint64_t s = 0;
        if (cur.find_field("statuses") != hyperjson::Error::Ok) return kBadU64;
        hyperjson::Error e = cur.for_each_array([&](hyperjson::Cursor& c) -> hyperjson::Error {
            hyperjson::Error fe = c.find_field("retweet_count");
            if (fe != hyperjson::Error::Ok) return fe;
            uint64_t v = 0;
            hyperjson::Error re = c.read_u64(v);
            if (re != hyperjson::Error::Ok) return re;
            s += v;
            return c.skip_rest_of_object();
        });
        return e == hyperjson::Error::Ok ? s : kBadU64;
    };
    auto hj_tw_fused_fn = [&]() -> uint64_t {
        uint64_t s = 0;
        bool bad = false;
        hyperjson::Error e = hp.fused_for_each_field(tw_buf, "retweet_count", [&](const char* vp) {
            uint64_t v = 0;
            if (hyperjson::detail::parse_u64_fast(vp, v) != hyperjson::Error::Ok) bad = true;
            s += v;
        }, true);
        return (e == hyperjson::Error::Ok && !bad) ? s : kBadU64;
    };

    check_stage1("1a", sj, hp, tw_buf);
    check_u64("1b", "baseline", sj_tw_q_fn(), tw_exp);
    check_u64("1b", "hyperjson cursor", hj_tw_q_fn(), tw_exp);
    check_u64("1c", "hyperjson fused", hj_tw_fused_fn(), tw_exp);
    if (g_failures != 0) return 1;

    Rate sj_tw_s1 = bench_gbps(tw_buf.size(), 40, [&]() { sj.stage1_avx512(tw_buf.ptr, tw_buf.size()); sink_u = sink_u + sj.num_indices; });
    Rate hj_tw_s1 = bench_gbps(tw_buf.size(), 40, [&]() { sink_u = sink_u + static_cast<uint64_t>(hp.scan(tw_buf, true)) + hp.index.struct_masks[0]; });
    print_row("1a. Twitter Stage-1 (4.1 MB)", sj_tw_s1, hj_tw_s1);

    Rate sj_tw_q = bench_gbps(tw_buf.size(), 40, [&]() { sink_u = sink_u + sj_tw_q_fn(); });
    Rate hj_tw_q = bench_gbps(tw_buf.size(), 40, [&]() { sink_u = sink_u + hj_tw_q_fn(); });
    Rate hj_tw_fused = bench_gbps(tw_buf.size(), 40, [&]() { sink_u = sink_u + hj_tw_fused_fn(); });
    print_row("1b. Twitter Query (On-Demand Cursor)", sj_tw_q, hj_tw_q);
    print_row("1c. Twitter Query (Zero-Tape Fused)", sj_tw_q, hj_tw_fused);

    // 2. GeoJSON (2.8 MB)
    double geo_exp = 0.0;
    hyperjson::PaddedBuffer geo_buf(gen_geojson(20000, geo_exp));
    // Query functions return the sum, or NaN on any unexpected error, so check_double catches failures.
    const double kBadDouble = std::nan("");
    auto sj_geo_q_fn = [&]() -> double { return sj.query_geojson_lon(geo_buf.data(), geo_buf.size()); };
    auto hj_geo_q_fn = [&]() -> double {
        if (hp.scan(geo_buf, true) != hyperjson::Error::Ok) return kBadDouble;
        hyperjson::Cursor cur(hp.index);
        double s = 0.0;
        if (cur.find_field("features") != hyperjson::Error::Ok) return kBadDouble;
        hyperjson::Error e = cur.for_each_array([&](hyperjson::Cursor& c) -> hyperjson::Error {
            hyperjson::Error err = c.find_field("geometry");
            if (err != hyperjson::Error::Ok) return err;
            err = c.find_field("coordinates");
            if (err != hyperjson::Error::Ok) return err;
            c.advance();  // step from '[' onto the first number
            double lon = 0.0;
            err = c.read_double(lon);
            if (err != hyperjson::Error::Ok) return err;
            s += lon;
            err = c.skip_rest_of_array();   // consumes ']'
            if (err != hyperjson::Error::Ok) return err;
            err = c.skip_rest_of_object();  // consumes geometry's '}'
            if (err != hyperjson::Error::Ok) return err;
            return c.skip_rest_of_object(); // consumes the feature's '}'
        });
        return e == hyperjson::Error::Ok ? s : kBadDouble;
    };
    auto hj_geo_fused_fn = [&]() -> double {
        double s = 0.0;
        bool bad = false;
        hyperjson::Error e = hp.fused_for_each_field(geo_buf, "coordinates", [&](const char* vp) {
            if (*vp == '[') {
                double lon = 0.0;
                if (hyperjson::detail::parse_double_fast(hyperjson::detail::skip_ws(vp + 1), lon) != hyperjson::Error::Ok) bad = true;
                s += lon;
            }
        }, true);
        return (e == hyperjson::Error::Ok && !bad) ? s : kBadDouble;
    };

    check_stage1("2a", sj, hp, geo_buf);
    check_double("2b", "baseline", sj_geo_q_fn(), geo_exp);
    check_double("2b", "hyperjson cursor", hj_geo_q_fn(), geo_exp);
    check_double("2c", "hyperjson fused", hj_geo_fused_fn(), geo_exp);
    if (g_failures != 0) return 1;

    Rate sj_geo_s1 = bench_gbps(geo_buf.size(), 40, [&]() { sj.stage1_avx512(geo_buf.ptr, geo_buf.size()); sink_u = sink_u + sj.num_indices; });
    Rate hj_geo_s1 = bench_gbps(geo_buf.size(), 40, [&]() { sink_u = sink_u + static_cast<uint64_t>(hp.scan(geo_buf, true)) + hp.index.struct_masks[0]; });
    print_row("2a. GeoJSON Stage-1 (2.8 MB)", sj_geo_s1, hj_geo_s1);

    Rate sj_geo_q = bench_gbps(geo_buf.size(), 40, [&]() { sink_d = sink_d + sj_geo_q_fn(); });
    Rate hj_geo_q = bench_gbps(geo_buf.size(), 40, [&]() { sink_d = sink_d + hj_geo_q_fn(); });
    Rate hj_geo_fused = bench_gbps(geo_buf.size(), 40, [&]() { sink_d = sink_d + hj_geo_fused_fn(); });
    print_row("2b. GeoJSON Query (On-Demand Cursor)", sj_geo_q, hj_geo_q);
    print_row("2c. GeoJSON Query (Zero-Tape Fused)", sj_geo_q, hj_geo_fused);

    // 3. Escape-Heavy Adversarial (2.0 MB)
    hyperjson::PaddedBuffer esc_buf(gen_escape_heavy(12000));
    check_stage1("3", sj, hp, esc_buf);
    if (g_failures != 0) return 1;
    Rate sj_esc = bench_gbps(esc_buf.size(), 40, [&]() { sj.stage1_avx512(esc_buf.ptr, esc_buf.size()); sink_u = sink_u + sj.num_indices; });
    Rate hj_esc = bench_gbps(esc_buf.size(), 40, [&]() { sink_u = sink_u + static_cast<uint64_t>(hp.scan(esc_buf, true)) + hp.index.struct_masks[0]; });
    print_row("3.  Escape-Heavy Stage-1 (2.0 MB)", sj_esc, hj_esc);

    // 4. Unicode / CJK / Emoji Heavy (2.5 MB)
    hyperjson::PaddedBuffer uni_buf(gen_unicode_heavy(15000));
    check_stage1("4", sj, hp, uni_buf);
    if (g_failures != 0) return 1;
    Rate sj_uni = bench_gbps(uni_buf.size(), 40, [&]() { sj.stage1_avx512(uni_buf.ptr, uni_buf.size()); sink_u = sink_u + sj.num_indices; });
    Rate hj_uni = bench_gbps(uni_buf.size(), 40, [&]() { sink_u = sink_u + static_cast<uint64_t>(hp.scan(uni_buf, true)) + hp.index.struct_masks[0]; });
    print_row("4.  Unicode CJK+Emoji Stage-1 (2.5MB)", sj_uni, hj_uni);

    // 5. Single-Emoji-in-4MB-ASCII Trap
    uint64_t tw_exp2 = 0;
    hyperjson::PaddedBuffer trap_buf(gen_twitter(12000, tw_exp2, true));
    check_stage1("5", sj, hp, trap_buf);
    if (g_failures != 0) return 1;
    Rate sj_trap = bench_gbps(trap_buf.size(), 40, [&]() { sj.stage1_avx512(trap_buf.ptr, trap_buf.size()); sink_u = sink_u + sj.num_indices; });
    Rate hj_trap = bench_gbps(trap_buf.size(), 40, [&]() { sink_u = sink_u + static_cast<uint64_t>(hp.scan(trap_buf, true)) + hp.index.struct_masks[0]; });
    print_row("5.  1-Emoji-in-4MB Trap (UTF-8)", sj_trap, hj_trap);

    // 6. Deeply Nested / Wide Object Skip (2.0 MB)
    uint64_t wide_exp = 0;
    hyperjson::PaddedBuffer wide_buf(gen_wide_nested(3500, wide_exp));
    auto sj_wide_fn = [&]() -> uint64_t {
        return sj.query_sum_u64(wide_buf.data(), wide_buf.size(), "target_val", 10);
    };
    // Each object's remaining fields are skipped with skip_rest_of_object(); find_field
    // already skips the nested fields that precede "target_val".
    auto hj_wide_cur_fn = [&]() -> uint64_t {
        if (hp.scan(wide_buf, true) != hyperjson::Error::Ok) return kBadU64;
        hyperjson::Cursor cur(hp.index);
        uint64_t s = 0;
        if (cur.find_field("items") != hyperjson::Error::Ok) return kBadU64;
        hyperjson::Error e = cur.for_each_array([&](hyperjson::Cursor& c) -> hyperjson::Error {
            hyperjson::Error fe = c.find_field("target_val");
            if (fe != hyperjson::Error::Ok) return fe;
            uint64_t v = 0;
            hyperjson::Error re = c.read_u64(v);
            if (re != hyperjson::Error::Ok) return re;
            s += v;
            return c.skip_rest_of_object();
        });
        return e == hyperjson::Error::Ok ? s : kBadU64;
    };
    auto hj_wide_fused_fn = [&]() -> uint64_t {
        uint64_t s = 0;
        bool bad = false;
        hyperjson::Error e = hp.fused_for_each_field(wide_buf, "target_val", [&](const char* vp) {
            uint64_t v = 0;
            if (hyperjson::detail::parse_u64_fast(vp, v) != hyperjson::Error::Ok) bad = true;
            s += v;
        }, true);
        return (e == hyperjson::Error::Ok && !bad) ? s : kBadU64;
    };
    check_u64("6a/6b", "baseline", sj_wide_fn(), wide_exp);
    check_u64("6a", "hyperjson cursor", hj_wide_cur_fn(), wide_exp);
    check_u64("6b", "hyperjson fused", hj_wide_fused_fn(), wide_exp);
    if (g_failures != 0) return 1;

    Rate sj_wide = bench_gbps(wide_buf.size(), 40, [&]() { sink_u = sink_u + sj_wide_fn(); });
    Rate hj_wide_cur = bench_gbps(wide_buf.size(), 40, [&]() { sink_u = sink_u + hj_wide_cur_fn(); });
    Rate hj_wide_fused = bench_gbps(wide_buf.size(), 40, [&]() { sink_u = sink_u + hj_wide_fused_fn(); });
    print_row("6a. Wide Nested Skip (Cursor)", sj_wide, hj_wide_cur);
    print_row("6b. Wide Nested Skip (Fused)", sj_wide, hj_wide_fused);

    // 7. Tiny RPC payloads (size computed from the buffer, repeated 20,000 times per call)
    hyperjson::PaddedBuffer tiny_buf("{\"jsonrpc\":\"2.0\",\"id\":42,\"method\":\"order.submit\",\"params\":{\"symbol\":\"BTC-USD\",\"side\":\"buy\",\"qty\":12500,\"price\":98450.25,\"tif\":\"IOC\"}}");
    check_stage1("7", sj, hp, tiny_buf);
    if (g_failures != 0) return 1;
    Rate sj_tiny = bench_gbps(tiny_buf.size() * 20000, 5, [&]() {
        for (int k = 0; k < 20000; ++k) { sj.stage1_avx512(tiny_buf.ptr, tiny_buf.size()); sink_u = sink_u + sj.num_indices; }
    });
    Rate hj_tiny = bench_gbps(tiny_buf.size() * 20000, 5, [&]() {
        for (int k = 0; k < 20000; ++k) { sink_u = sink_u + static_cast<uint64_t>(hp.scan(tiny_buf, true)) + hp.index.struct_masks[0]; }
    });
    print_row("7.  Tiny RPC Payload (" + std::to_string(tiny_buf.size()) + "B x 20k)", sj_tiny, hj_tiny);

    // 8. Dense Integer Array (250k u64s, ~2.5 MB)
    uint64_t arr_exp = 0;
    hyperjson::PaddedBuffer arr_buf(gen_int_array(250000, arr_exp));
    auto sj_arr_fn = [&]() -> uint64_t {
        if (sj.stage1_avx512(arr_buf.ptr, arr_buf.size()) != hyperjson::Error::Ok) return kBadU64;
        uint64_t s = 0;
        for (size_t i = 1; i < sj.num_indices; i += 2) {
            uint64_t v = 0;
            if (hyperjson::detail::parse_u64_fast(arr_buf.data() + sj.struct_indices[i], v) != hyperjson::Error::Ok) return kBadU64;
            s += v;
        }
        return s;
    };
    auto hj_arr_fn = [&]() -> uint64_t {
        if (hp.scan(arr_buf, true) != hyperjson::Error::Ok) return kBadU64;
        hyperjson::Cursor cur(hp.index);
        uint64_t s = 0;
        if (cur.for_each_u64_array([&](uint64_t v) { s += v; }) != hyperjson::Error::Ok) return kBadU64;
        return s;
    };
    check_u64("8", "baseline", sj_arr_fn(), arr_exp);
    check_u64("8", "hyperjson", hj_arr_fn(), arr_exp);
    if (g_failures != 0) return 1;

    Rate sj_arr = bench_gbps(arr_buf.size(), 30, [&]() { sink_u = sink_u + sj_arr_fn(); });
    Rate hj_arr = bench_gbps(arr_buf.size(), 30, [&]() { sink_u = sink_u + hj_arr_fn(); });
    print_row("8.  Dense 250k Int Array Parse", sj_arr, hj_arr);

    // 9. Minification (Twitter 4.1 MB): verify once against a scalar minifier, then time
    std::vector<char> min_out(tw_buf.size() + 64);
    size_t min_len = 0;
    hyperjson::Error min_err = hp.minify(tw_buf.data(), tw_buf.size(), min_out.data(), min_len);
    const std::string min_ref = scalar_minify(tw_buf.data(), tw_buf.size());
    if (min_err != hyperjson::Error::Ok || min_len != min_ref.size() ||
        std::memcmp(min_out.data(), min_ref.data(), min_ref.size()) != 0) {
        std::fprintf(stderr, "MISMATCH row 9 [hyperjson minify]: error %s, got %zu bytes, expected %zu bytes%s\n",
                     hyperjson::error_name(min_err), min_len, min_ref.size(),
                     (min_len == min_ref.size()) ? " (same length, different content)" : "");
        return 1;
    }
    Rate hj_min = bench_gbps(tw_buf.size(), 40, [&]() {
        hp.minify(tw_buf.data(), tw_buf.size(), min_out.data(), min_len);
        sink_u = sink_u + min_len;
    });
    std::cout << "  " << std::left << std::setw(38) << "9.  Minify AVX-512 VBMI2 (4.1 MB)"
              << std::right << std::setw(17) << "-" << "     "
              << std::setw(17) << fmt_rate(hj_min) << " GB/s\n";
    std::cout << "-------------------------------------------------------------------------------------------------\n";
    return 0;
}
