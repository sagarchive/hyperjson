/**
 * Exhaustive checks where the input space is small enough to enumerate (runs in about a minute):
 *   - parse_8_digits_swar on all 10^8 eight-digit strings
 *   - write_u64 on every integer below 10^8, and around every power of ten up to 2^64
 *   - the instruction-set UTF-8 validator against the scalar validator on every 1, 2 and 3 byte
 *     sequence (and 4-byte ones with a rare lead byte) at offsets that straddle 16/32/64-byte blocks
 * Pass "quick" to cut the UTF-8 part (for emulated instruction sets).
 */
#include "hyperjson/hyperjson_write.hpp"
#include <cstdio>
#include <cstring>
#include <string>

using namespace hyperjson;

static bool utf8_simd_ok(const uint8_t* p, size_t len) {  // len multiple of 64
    detail::Isa::Utf8 u;
    for (size_t i = 0; i < len; i += 64) u.block(p + i, detail::Isa::is_ascii(detail::Isa::load(p + i)));
    return u.is_ok();
}

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::string(argv[1]) == "quick";
    long bad = 0;

    // 1. eight digits
    for (uint32_t v = 0; v < 100000000u; ++v) {
        char t[8];
        uint32_t x = v;
        for (int i = 7; i >= 0; --i) { t[i] = char('0' + x % 10); x /= 10; }
        uint64_t chunk;
        std::memcpy(&chunk, t, 8);
        if (detail::parse_8_digits_swar(chunk) != v) { if (++bad < 5) std::printf("parse_8_digits_swar(%08u) wrong\n", v); }
    }
    std::printf("parse_8_digits_swar: all 10^8 strings checked\n");

    // 2. integer printing
    auto ref = [](uint64_t v, char* out) { return out + std::snprintf(out, 32, "%llu", (unsigned long long)v); };
    char a[48], b[48];
    auto chk = [&](uint64_t v) {
        *ref(v, a) = 0;
        *detail::write_u64(v, b) = 0;
        if (std::strcmp(a, b) != 0) { if (++bad < 5) std::printf("write_u64(%llu) = %s, want %s\n", (unsigned long long)v, b, a); }
    };
    for (uint64_t v = 0; v < 100000000ull; ++v) chk(v);
    uint64_t p = 1;
    for (int k = 0; k < 20; ++k) {
        for (uint64_t d = 0; d < 1000; ++d) { chk(p - 1 - d < p ? p - 1 - d : 0); chk(p + d); }
        if (p > UINT64_MAX / 10) break;
        p *= 10;
    }
    for (uint64_t d = 0; d < 100000; ++d) { chk(UINT64_MAX - d); chk((1ull << 63) + d); chk((1ull << 32) + d); chk((1ull << 53) + d); }
    std::printf("write_u64: all integers below 10^8 and the neighbourhood of every power of ten checked\n");

    // 3. UTF-8
    alignas(64) uint8_t buf[256];
    long seqs = 0;
    const size_t offsets[] = {0, 13, 14, 15, 16, 30, 31, 32, 61, 62, 63, 64};
    auto test = [&](const uint8_t* seq, size_t n, size_t off) {
        std::memset(buf, 'a', sizeof buf);
        std::memcpy(buf + off, seq, n);
        const bool want = detail::validate_utf8_range(buf, 192);
        const bool got = utf8_simd_ok(buf, 192);
        ++seqs;
        if (want != got) { if (++bad < 10) { std::printf("UTF-8 mismatch (simd %d, scalar %d) at offset %zu:", got, want, off); for (size_t i = 0; i < n; ++i) std::printf(" %02x", seq[i]); std::printf("\n"); } }
    };
    const size_t step3 = quick ? 17 : 1;
    for (unsigned b0 = 0; b0 < 256; ++b0) {
        for (size_t off : offsets) { const uint8_t s1[1] = {uint8_t(b0)}; test(s1, 1, off); }
        for (unsigned b1 = 0; b1 < 256; ++b1) {
            for (size_t off : offsets) { const uint8_t s2[2] = {uint8_t(b0), uint8_t(b1)}; test(s2, 2, off); }
            if (b0 < 0xC2 && b0 != 0) continue;  // a lone byte below 0xC2 followed by anything: covered by the 1-2 byte cases
            for (unsigned b2 = 0; b2 < 256; b2 += step3) {
                for (size_t off : {size_t(0), size_t(14), size_t(15), size_t(31), size_t(62), size_t(63)}) {
                    const uint8_t s3[3] = {uint8_t(b0), uint8_t(b1), uint8_t(b2)};
                    test(s3, 3, off);
                }
                if (!quick && (b0 == 0xF0 || b0 == 0xF1 || b0 == 0xF4 || b0 == 0xF5 || b0 == 0xE0 || b0 == 0xED)) {
                    for (unsigned b3 = 0; b3 < 256; b3 += 5) {
                        const uint8_t s4[4] = {uint8_t(b0), uint8_t(b1), uint8_t(b2), uint8_t(b3)};
                        test(s4, 4, 62); test(s4, 4, 15);
                    }
                }
            }
        }
    }
    std::printf("UTF-8 (%s): %ld sequence placements agree with the scalar validator\n", detail::Isa::name, seqs);
    std::printf(bad ? "FAILED: %ld mismatches\n" : "ALL EXHAUSTIVE CHECKS PASSED\n", bad);
    return bad ? 1 : 0;
}
