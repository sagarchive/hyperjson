#pragma once
/**
 * hyperjson.hpp — SIMD JSON for C++20.
 *
 * Core header: validation, single-pass SAX parsing, path queries, key extraction and an
 * index + cursor API. Optional headers add multi-core extraction (hyperjson_parallel.hpp),
 * a tree (hyperjson_dom.hpp), writing and editing (hyperjson_write.hpp), streams
 * (hyperjson_stream.hpp) and typed parsing (hyperjson_serde.hpp).
 *
 * Instruction sets, chosen at compile time from the flags the compiler was given:
 *   AVX-512 (BW+VL+VPCLMULQDQ), AVX2, SSE4.2+PCLMUL, ARM64 NEON, and a portable scalar
 *   fallback. Define HYPERJSON_FORCE_SCALAR to use the fallback on any CPU.
 *
 * Input must be readable for HYPERJSON_PADDING bytes past its end. Use PaddedBuffer, or the
 * std::string_view overloads, which copy only when the bytes after the input might be
 * unmapped.
 */

#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cfloat>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>
#include <limits>
#include <type_traits>
#include <utility>

#if defined(_MSC_VER)
  #include <intrin.h>
#endif

// ---------------------------------------------------------------------------------------
// Instruction-set selection. Exactly one of HYPERJSON_ISA_{AVX512,AVX2,SSE,NEON} is 1, or
// none (scalar). HYPERJSON_SIMDE_* selects an x86 tier emulated by SIMDe on any CPU, which
// is how the x86 kernels are tested on machines without them (see Makefile: test-simde).
// ---------------------------------------------------------------------------------------
#define HYPERJSON_ISA_AVX512 0
#define HYPERJSON_ISA_AVX2 0
#define HYPERJSON_ISA_SSE 0
#define HYPERJSON_ISA_NEON 0
#define HYPERJSON_SIMDE 0
#define HYPERJSON_PCLMUL 0
#define HYPERJSON_VPCLMUL 0
#define HYPERJSON_HAS_VBMI 0
#define HYPERJSON_HAS_VBMI2 0

#if defined(HYPERJSON_FORCE_SCALAR)
  // portable scalar kernels
#elif defined(HYPERJSON_SIMDE_AVX512) || defined(HYPERJSON_SIMDE_AVX2) || defined(HYPERJSON_SIMDE_SSE)
  #define SIMDE_ENABLE_NATIVE_ALIASES
  #include <simde/x86/avx512.h>
  #include <simde/x86/clmul.h>
  #undef HYPERJSON_SIMDE
  #define HYPERJSON_SIMDE 1
  #undef HYPERJSON_PCLMUL
  #define HYPERJSON_PCLMUL 1
  #if defined(HYPERJSON_SIMDE_AVX512)
    #undef HYPERJSON_ISA_AVX512
    #define HYPERJSON_ISA_AVX512 1
    #undef HYPERJSON_VPCLMUL
    #define HYPERJSON_VPCLMUL 1
    #if defined(HYPERJSON_SIMDE_VBMI)
      #undef HYPERJSON_HAS_VBMI
      #define HYPERJSON_HAS_VBMI 1
      #undef HYPERJSON_HAS_VBMI2
      #define HYPERJSON_HAS_VBMI2 1
    #endif
  #elif defined(HYPERJSON_SIMDE_AVX2)
    #undef HYPERJSON_ISA_AVX2
    #define HYPERJSON_ISA_AVX2 1
  #else
    #undef HYPERJSON_ISA_SSE
    #define HYPERJSON_ISA_SSE 1
  #endif
#elif defined(__x86_64__) || defined(_M_X64)
  #include <immintrin.h>
  #if defined(__PCLMUL__) || (defined(_MSC_VER) && defined(__AVX2__))
    #undef HYPERJSON_PCLMUL
    #define HYPERJSON_PCLMUL 1
  #endif
  #if defined(__AVX512F__) && defined(__AVX512BW__) && defined(__AVX512VL__)
    #undef HYPERJSON_ISA_AVX512
    #define HYPERJSON_ISA_AVX512 1
    #if defined(__VPCLMULQDQ__)
      #undef HYPERJSON_VPCLMUL
      #define HYPERJSON_VPCLMUL 1
    #endif
    #if defined(__AVX512VBMI__) && defined(HYPERJSON_PREFER_VBMI)
      #undef HYPERJSON_HAS_VBMI
      #define HYPERJSON_HAS_VBMI 1
    #endif
    #if defined(__AVX512VBMI2__)
      #undef HYPERJSON_HAS_VBMI2
      #define HYPERJSON_HAS_VBMI2 1
    #endif
  #elif defined(__AVX2__)
    #undef HYPERJSON_ISA_AVX2
    #define HYPERJSON_ISA_AVX2 1
  #elif defined(__SSE4_2__)
    #undef HYPERJSON_ISA_SSE
    #define HYPERJSON_ISA_SSE 1
  #endif
#elif (defined(__aarch64__) || defined(_M_ARM64)) && \
      (!defined(__BYTE_ORDER__) || __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
  #include <arm_neon.h>
  #undef HYPERJSON_ISA_NEON
  #define HYPERJSON_ISA_NEON 1
#endif

#define HYPERJSON_HAS_AVX512 HYPERJSON_ISA_AVX512
#define HYPERJSON_HAS_NEON HYPERJSON_ISA_NEON
#define HYPERJSON_HAS_X86 (HYPERJSON_ISA_AVX512 || HYPERJSON_ISA_AVX2 || HYPERJSON_ISA_SSE)
#define HYPERJSON_HAS_SIMD (HYPERJSON_HAS_X86 || HYPERJSON_ISA_NEON)

#if defined(HYPERJSON_NO_INT128) || !defined(__SIZEOF_INT128__)
  #define HYPERJSON_HAS_INT128 0
#else
  #define HYPERJSON_HAS_INT128 1
#endif

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  #define HYPERJSON_LITTLE_ENDIAN 0
#else
  #define HYPERJSON_LITTLE_ENDIAN 1
#endif

#if defined(__GNUC__) || defined(__clang__)
  #define HYPERJSON_INLINE __attribute__((always_inline)) inline
  #define HYPERJSON_LAMBDA_INLINE __attribute__((always_inline))
  #define HYPERJSON_NOINLINE __attribute__((noinline))
  #define HYPERJSON_LIKELY(x) __builtin_expect(!!(x), 1)
  #define HYPERJSON_UNLIKELY(x) __builtin_expect(!!(x), 0)
#elif defined(_MSC_VER)
  #define HYPERJSON_INLINE __forceinline
  #define HYPERJSON_LAMBDA_INLINE
  #define HYPERJSON_NOINLINE __declspec(noinline)
  #define HYPERJSON_LIKELY(x) (x)
  #define HYPERJSON_UNLIKELY(x) (x)
#else
  #define HYPERJSON_INLINE inline
  #define HYPERJSON_LAMBDA_INLINE
  #define HYPERJSON_NOINLINE
  #define HYPERJSON_LIKELY(x) (x)
  #define HYPERJSON_UNLIKELY(x) (x)
#endif

namespace hyperjson {

// Bytes past the end of the input that the parsers may read.
constexpr size_t PADDING = 128;

enum class Error : uint8_t {
    Ok = 0,
    UnclosedString,
    UnescapedControlChar,
    InvalidUtf8,
    InvalidSyntax,
    UnexpectedEnd,
    TypeMismatch,
    KeyNotFound,
    NumberOverflow,
    NestingTooDeep,
    OutOfMemory,
    PatchFailed
};

inline const char* error_name(Error e) noexcept {
    switch (e) {
        case Error::Ok: return "Ok";
        case Error::UnclosedString: return "UnclosedString";
        case Error::UnescapedControlChar: return "UnescapedControlChar";
        case Error::InvalidUtf8: return "InvalidUtf8";
        case Error::InvalidSyntax: return "InvalidSyntax";
        case Error::UnexpectedEnd: return "UnexpectedEnd";
        case Error::TypeMismatch: return "TypeMismatch";
        case Error::KeyNotFound: return "KeyNotFound";
        case Error::NumberOverflow: return "NumberOverflow";
        case Error::NestingTooDeep: return "NestingTooDeep";
        case Error::OutOfMemory: return "OutOfMemory";
        case Error::PatchFailed: return "PatchFailed";
    }
    return "Unknown";
}

// 64-byte aligned buffer with >= 128 bytes of padding for safe over-reads by SIMD loads
// and the scalar parsers. After the data come one space (a value delimiter, so a number at
// the very end still parses) and then NULs.
struct PaddedBuffer {
    uint8_t* ptr = nullptr;
    size_t len = 0;
    size_t cap = 0;

    PaddedBuffer() = default;
    explicit PaddedBuffer(size_t n) { allocate(n); }
    PaddedBuffer(const char* src, size_t n) { assign(src, n); }
    explicit PaddedBuffer(std::string_view sv) { assign(sv.data(), sv.size()); }

    ~PaddedBuffer() { release(); }

    PaddedBuffer(const PaddedBuffer&) = delete;
    PaddedBuffer& operator=(const PaddedBuffer&) = delete;

    PaddedBuffer(PaddedBuffer&& o) noexcept : ptr(o.ptr), len(o.len), cap(o.cap) {
        o.ptr = nullptr; o.len = 0; o.cap = 0;
    }
    PaddedBuffer& operator=(PaddedBuffer&& o) noexcept {
        if (this != &o) {
            release();
            ptr = o.ptr; len = o.len; cap = o.cap;
            o.ptr = nullptr; o.len = 0; o.cap = 0;
        }
        return *this;
    }

    // Makes room for n bytes (contents unspecified) and sets the padding.
    void allocate(size_t n) {
        const size_t need = ((n + PADDING + 255) & ~size_t(255));
        if (need > cap) {
            release();
#if defined(_MSC_VER)
            ptr = static_cast<uint8_t*>(_aligned_malloc(need, 64));
#else
            ptr = static_cast<uint8_t*>(std::aligned_alloc(64, need));
#endif
            cap = need;
        }
        len = n;
        if (ptr) {
            std::memset(ptr + n, 0, cap - n);
            ptr[n] = ' ';
        }
    }

    void assign(const char* src, size_t n) {
        allocate(n);
        if (n > 0) std::memcpy(ptr, src, n);
    }

    // Reads a whole file straight into padded memory. Returns false if it cannot be read.
    bool read_file(const char* path) {
        std::FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        std::fseek(f, 0, SEEK_END);
        const long sz = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (sz < 0) { std::fclose(f); return false; }
        allocate(static_cast<size_t>(sz));
        const bool ok = sz == 0 || std::fread(ptr, 1, static_cast<size_t>(sz), f) == static_cast<size_t>(sz);
        std::fclose(f);
        return ok;
    }

    const char* data() const noexcept { return reinterpret_cast<const char*>(ptr); }
    size_t size() const noexcept { return len; }
    std::string_view view() const noexcept { return std::string_view(data(), len); }

private:
    void release() noexcept {
        if (!ptr) return;
#if defined(_MSC_VER)
        _aligned_free(ptr);
#else
        std::free(ptr);
#endif
        ptr = nullptr;
    }
};

namespace detail {

// True if the bytes just past a document may be read without faulting. Then the parsers
// run on the caller's memory with no copy: they read at most kOverread bytes past the end,
// and a document ending in '}' or ']' never lets those bytes change the result, because
// every number or literal inside it is terminated before the end. The check is exact
// page arithmetic (4096 divides every real page size). Sanitizer builds always copy.
inline constexpr size_t kOverread = 64;
inline bool can_overread(const char* data, size_t len) noexcept {
#if defined(HYPERJSON_NO_OVERREAD) || defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    (void)data; (void)len;
    return false;
#else
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(memory_sanitizer) || __has_feature(thread_sanitizer)
    (void)data; (void)len;
    return false;
#endif
#endif
    if (HYPERJSON_UNLIKELY(len == 0)) return false;
    const char last_c = data[len - 1];
    if (HYPERJSON_UNLIKELY(last_c != '}' && last_c != ']')) {
        size_t n = len;
        while (n > 0 && (data[n - 1] == ' ' || data[n - 1] == '\n' || data[n - 1] == '\r' || data[n - 1] == '\t')) --n;
        if (n == 0 || (data[n - 1] != '}' && data[n - 1] != ']')) return false;
    }
    const uintptr_t last = reinterpret_cast<uintptr_t>(data) + len - 1;  // address of the last byte
    return (last & 4095) + 1 + kOverread <= 4096;                        // the next 64 bytes share its page
#endif
}

// A per-thread copy buffer for inputs that cannot be read in place. Large inputs get a
// one-off buffer instead so the thread does not keep a big allocation alive.
class InputGuard {
public:
    HYPERJSON_INLINE InputGuard(const char* data, size_t len) {
        if (HYPERJSON_LIKELY(can_overread(data, len))) { d_ = data; return; }
        init_copy(data, len);
    }
    const char* data() const noexcept { return d_; }
private:
    HYPERJSON_NOINLINE void init_copy(const char* data, size_t len) {
        PaddedBuffer* b = &local_;
        if (len <= (1u << 20)) { thread_local PaddedBuffer scratch; b = &scratch; }
        b->assign(data, len);
        d_ = b->data();
    }
    const char* d_;
    PaddedBuffer local_;
};

}  // namespace detail

namespace detail {

HYPERJSON_INLINE uint32_t ctz64(uint64_t x) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<uint32_t>(__builtin_ctzll(x));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long i;
    _BitScanForward64(&i, x);
    return static_cast<uint32_t>(i);
#else
    uint32_t c = 0;
    while ((x & 1ULL) == 0) { x >>= 1; ++c; }
    return c;
#endif
}

HYPERJSON_INLINE uint32_t clz64(uint64_t x) noexcept {  // x != 0
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<uint32_t>(__builtin_clzll(x));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long i;
    _BitScanReverse64(&i, x);
    return 63u - static_cast<uint32_t>(i);
#else
    uint32_t c = 0;
    while ((x & (1ULL << 63)) == 0) { x <<= 1; ++c; }
    return c;
#endif
}

HYPERJSON_INLINE uint32_t popcnt64(uint64_t x) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<uint32_t>(__builtin_popcountll(x));
#elif defined(_MSC_VER) && defined(_M_X64)
    return static_cast<uint32_t>(__popcnt64(x));
#elif defined(_MSC_VER) && defined(_M_ARM64)
    return static_cast<uint32_t>(_CountOneBits64(x));
#else
    uint32_t c = 0;
    while (x) { x &= x - 1; ++c; }
    return c;
#endif
}

// Little-endian 8-byte load, correct on any host. (Big-endian hosts, and builds with
// HYPERJSON_TEST_PORTABLE_LOADS, assemble the value from bytes.)
HYPERJSON_INLINE uint64_t load_le64(const void* p) noexcept {
#if HYPERJSON_LITTLE_ENDIAN && !defined(HYPERJSON_TEST_PORTABLE_LOADS)
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
#else
    const uint8_t* b = static_cast<const uint8_t*>(p);
    return uint64_t(b[0]) | uint64_t(b[1]) << 8 | uint64_t(b[2]) << 16 | uint64_t(b[3]) << 24 |
           uint64_t(b[4]) << 32 | uint64_t(b[5]) << 40 | uint64_t(b[6]) << 48 | uint64_t(b[7]) << 56;
#endif
}

#if HYPERJSON_SIMDE && HYPERJSON_ISA_AVX512
// Two AVX-512BW intrinsics SIMDe does not provide, written out byte by byte so the
// emulated build can run the kernels that use them (test builds only).
inline __m512i simde_mm512_alignr_epi8_shim(__m512i a, __m512i b, int n) noexcept {
    alignas(64) uint8_t A[64], B[64], R[64];
    _mm512_store_si512(A, a);
    _mm512_store_si512(B, b);
    for (int lane = 0; lane < 4; ++lane) {
        for (int i = 0; i < 16; ++i) {
            const int idx = i + n;
            R[lane * 16 + i] = idx < 16 ? B[lane * 16 + idx] : idx < 32 ? A[lane * 16 + idx - 16] : 0;
        }
    }
    return _mm512_load_si512(R);
}
inline __m512i simde_mm512_mask_loadu_epi8_shim(__m512i src, __mmask64 k, const void* ptr) noexcept {
    alignas(64) uint8_t S[64], R[64];
    _mm512_store_si512(S, src);
    const uint8_t* q = static_cast<const uint8_t*>(ptr);
    for (int i = 0; i < 64; ++i) R[i] = ((k >> i) & 1) ? q[i] : S[i];
    return _mm512_load_si512(R);
}
inline __m512i simde_mm512_maskz_compress_epi8_shim(__mmask64 k, __m512i a) noexcept {
    alignas(64) uint8_t A[64], R[64] = {};
    _mm512_store_si512(A, a);
    int j = 0;
    for (int i = 0; i < 64; ++i) if ((k >> i) & 1) R[j++] = A[i];
    return _mm512_load_si512(R);
}
#define _mm512_maskz_compress_epi8(k, a) ::hyperjson::detail::simde_mm512_maskz_compress_epi8_shim((k), (a))
#define _mm512_alignr_epi8(a, b, n) ::hyperjson::detail::simde_mm512_alignr_epi8_shim((a), (b), (n))
#define _mm512_mask_loadu_epi8(src, k, ptr) ::hyperjson::detail::simde_mm512_mask_loadu_epi8_shim((src), (k), (ptr))
#endif

// Full 64x64 -> 128 multiply: returns the low half, hi gets the high half.
HYPERJSON_INLINE uint64_t mul64(uint64_t a, uint64_t b, uint64_t& hi) noexcept {
#if HYPERJSON_HAS_INT128
    const unsigned __int128 p = static_cast<unsigned __int128>(a) * b;
    hi = static_cast<uint64_t>(p >> 64);
    return static_cast<uint64_t>(p);
#elif defined(_MSC_VER) && defined(_M_X64)
    return _umul128(a, b, &hi);
#elif defined(_MSC_VER) && defined(_M_ARM64)
    hi = __umulh(a, b);
    return a * b;
#else
    const uint64_t a0 = a & 0xFFFFFFFFULL, a1 = a >> 32, b0 = b & 0xFFFFFFFFULL, b1 = b >> 32;
    const uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const uint64_t mid = (p00 >> 32) + (p01 & 0xFFFFFFFFULL) + (p10 & 0xFFFFFFFFULL);
    hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
    return (mid << 32) | (p00 & 0xFFFFFFFFULL);
#endif
}

// Branchless exact escaped-character mask for a 64-byte block.
HYPERJSON_INLINE uint64_t compute_escaped_mask_branchless(uint64_t bs, uint64_t& prev_escaped) noexcept {
    constexpr uint64_t EVEN_BITS = 0x5555555555555555ULL;
    constexpr uint64_t ODD_BITS  = 0xAAAAAAAAAAAAAAAAULL;
    uint64_t bs_valid = bs & ~prev_escaped;
    uint64_t starts = bs_valid & ~(bs_valid << 1);
    uint64_t even_starts = starts & EVEN_BITS;
    uint64_t odd_starts  = starts & ODD_BITS;
    uint64_t even_end = bs_valid + even_starts;
    uint64_t odd_end  = bs_valid + odd_starts;
    uint64_t escaped = prev_escaped
                     | ((bs_valid ^ even_end) & ODD_BITS)
                     | ((bs_valid ^ odd_end)  & EVEN_BITS);
    prev_escaped = (odd_end < bs_valid) ? 1ULL : 0ULL;
    return escaped;
}

HYPERJSON_INLINE uint64_t compute_escaped_mask(uint64_t bs, uint64_t& prev_escaped) noexcept {
    if (HYPERJSON_LIKELY((bs | prev_escaped) == 0)) return 0;
    return compute_escaped_mask_branchless(bs, prev_escaped);
}

// Exact RFC 3629 scalar UTF-8 validator. Validates from i (a character boundary) until it
// reaches a boundary at or past `stop`, reading at most up to n. Returns that boundary,
// or SIZE_MAX if the bytes are invalid or a sequence is truncated at n.
inline size_t validate_utf8_until(const uint8_t* s, size_t i, size_t stop, size_t n) noexcept {
    while (i < stop) {
        if (i + 8 <= stop && (load_le64(s + i) & 0x8080808080808080ULL) == 0) { i += 8; continue; }  // 8 ASCII bytes
        uint8_t c = s[i];
        if (c < 0x80) {
            ++i;
        } else if ((c & 0xE0) == 0xC0) {
            if (i + 1 >= n) return SIZE_MAX;
            uint8_t c1 = s[i + 1];
            if ((c1 & 0xC0) != 0x80 || c < 0xC2) return SIZE_MAX;
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (i + 2 >= n) return SIZE_MAX;
            uint8_t c1 = s[i + 1], c2 = s[i + 2];
            if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) return SIZE_MAX;
            if ((c == 0xE0 && c1 < 0xA0) || (c == 0xED && c1 >= 0xA0)) return SIZE_MAX;
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            if (i + 3 >= n) return SIZE_MAX;
            uint8_t c1 = s[i + 1], c2 = s[i + 2], c3 = s[i + 3];
            if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80) return SIZE_MAX;
            if ((c == 0xF0 && c1 < 0x90) || (c == 0xF4 && c1 >= 0x90) || c > 0xF4) return SIZE_MAX;
            i += 4;
        } else {
            return SIZE_MAX;
        }
    }
    return i;
}

inline bool validate_utf8_range(const uint8_t* s, size_t n) noexcept {
    return validate_utf8_until(s, 0, n, n) != SIZE_MAX;
}

// The same verdict for a string's bytes s[0..n) where s[n] is its closing quote and the bytes
// after it are readable: a sequence is checked with one 4-byte load (the quote, being ASCII,
// fails any continuation test, so no sequence is read across it as valid).
inline bool validate_utf8_string(const uint8_t* s, size_t n) noexcept {
    size_t i = 0;
    while (i < n) {
        if ((load_le64(s + i) & 0x8080808080808080ULL) == 0) { i += 8; continue; }  // 8 ASCII bytes (any past n are too)
        const uint8_t c = s[i];
        if (c < 0x80) { ++i; continue; }
        uint32_t w;
        std::memcpy(&w, s + i, 4);
#if !HYPERJSON_LITTLE_ENDIAN
        w = __builtin_bswap32(w);
#endif
        const uint8_t c1 = static_cast<uint8_t>(w >> 8);
        if ((w & 0xC0E0u) == 0x80C0u) {                                  // 110xxxxx 10xxxxxx
            if (c < 0xC2) return false;
            i += 2;
        } else if ((w & 0xC0C0F0u) == 0x8080E0u) {                     // 1110xxxx 10xxxxxx 10xxxxxx
            if ((c == 0xE0 && c1 < 0xA0) || (c == 0xED && c1 >= 0xA0)) return false;
            i += 3;
        } else if ((w & 0xC0C0C0F8u) == 0x808080F0u) {                 // 11110xxx and three continuations
            if ((c == 0xF0 && c1 < 0x90) || (c == 0xF4 && c1 >= 0x90) || c > 0xF4) return false;
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

#if HYPERJSON_HAS_AVX512
/**
 * Keiser-Lemire AVX-512 SIMD UTF-8 Validator (64 bytes per call, branchless!).
 * Validates multi-byte UTF-8 sequences at full SIMD speed without ever falling back
 * to scalar validation on CJK/Emoji-heavy payloads or 1-emoji-in-4MB documents.
 */
struct Avx512Utf8Validator {
    __m512i prev_input = _mm512_setzero_si512();
    __m512i prev_incomplete = _mm512_setzero_si512();
    __m512i error = _mm512_setzero_si512();

    HYPERJSON_INLINE static __m512i prev1(__m512i curr, __m512i prev) noexcept {
        // Shift 1 byte right across 64-byte ZMM boundary using alignr + lane permute
        __m512i p = _mm512_permutex2var_epi64(prev, _mm512_setr_epi64(6, 7, 8, 9, 10, 11, 12, 13), curr);
        return _mm512_alignr_epi8(curr, p, 15);
    }

    HYPERJSON_INLINE static __m512i prev2(__m512i curr, __m512i prev) noexcept {
        __m512i p = _mm512_permutex2var_epi64(prev, _mm512_setr_epi64(6, 7, 8, 9, 10, 11, 12, 13), curr);
        return _mm512_alignr_epi8(curr, p, 14);
    }

    HYPERJSON_INLINE static __m512i prev3(__m512i curr, __m512i prev) noexcept {
        __m512i p = _mm512_permutex2var_epi64(prev, _mm512_setr_epi64(6, 7, 8, 9, 10, 11, 12, 13), curr);
        return _mm512_alignr_epi8(curr, p, 13);
    }

    HYPERJSON_INLINE static __m512i is_incomplete(__m512i v) noexcept {
        alignas(64) static constexpr uint8_t MAX_VAL[64] = {
            255,255,255,255,255,255,255,255, 255,255,255,255,255,255,255,255,
            255,255,255,255,255,255,255,255, 255,255,255,255,255,255,255,255,
            255,255,255,255,255,255,255,255, 255,255,255,255,255,255,255,255,
            255,255,255,255,255,255,255,255, 255,255,255,255,255,
            0xEF, 0xDF, 0xBF
        };
        return _mm512_subs_epu8(v, _mm512_load_si512(MAX_VAL));
    }

    HYPERJSON_INLINE void check_utf8_bytes(__m512i v) noexcept {
        alignas(64) static constexpr uint8_t BYTE1_HI[64] = {
            0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x80,0x80,0x80,0x80,0x11,0x01,0x25,0x49,
            0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x80,0x80,0x80,0x80,0x11,0x01,0x25,0x49,
            0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x80,0x80,0x80,0x80,0x11,0x01,0x25,0x49,
            0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x80,0x80,0x80,0x80,0x11,0x01,0x25,0x49
        };
        alignas(64) static constexpr uint8_t BYTE1_LO[64] = {
            0xD7,0x93,0x83,0x83,0x8B,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xEB,0xCB,0xCB,
            0xD7,0x93,0x83,0x83,0x8B,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xEB,0xCB,0xCB,
            0xD7,0x93,0x83,0x83,0x8B,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xEB,0xCB,0xCB,
            0xD7,0x93,0x83,0x83,0x8B,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xCB,0xEB,0xCB,0xCB
        };
        alignas(64) static constexpr uint8_t BYTE2_HI[64] = {
            0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0xD6,0x9E,0xBA,0xBA,0x01,0x01,0x01,0x01,
            0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0xD6,0x9E,0xBA,0xBA,0x01,0x01,0x01,0x01,
            0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0xD6,0x9E,0xBA,0xBA,0x01,0x01,0x01,0x01,
            0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0xD6,0x9E,0xBA,0xBA,0x01,0x01,0x01,0x01
        };
        const __m512i mask_0f = _mm512_set1_epi8(0x0F);
        __m512i p1 = prev1(v, prev_input);
        __m512i p1_hi = _mm512_and_si512(_mm512_srli_epi16(p1, 4), mask_0f);
        __m512i p1_lo = _mm512_and_si512(p1, mask_0f);
        __m512i v_hi  = _mm512_and_si512(_mm512_srli_epi16(v, 4), mask_0f);

        __m512i sc = _mm512_and_si512(
            _mm512_and_si512(_mm512_shuffle_epi8(_mm512_load_si512(BYTE1_HI), p1_hi),
                             _mm512_shuffle_epi8(_mm512_load_si512(BYTE1_LO), p1_lo)),
            _mm512_shuffle_epi8(_mm512_load_si512(BYTE2_HI), v_hi));

        __m512i p2 = prev2(v, prev_input);
        __m512i p3 = prev3(v, prev_input);
        __m512i is_3rd = _mm512_subs_epu8(p2, _mm512_set1_epi8(static_cast<char>(0xDF)));
        __m512i is_4th = _mm512_subs_epu8(p3, _mm512_set1_epi8(static_cast<char>(0xEF)));
        __mmask64 must23 = _mm512_test_epi8_mask(_mm512_or_si512(is_3rd, is_4th), _mm512_set1_epi8(-1));
        __m512i must23_vec = _mm512_maskz_set1_epi8(must23, static_cast<char>(0x80));
        error = _mm512_or_si512(error, _mm512_xor_si512(sc, must23_vec));
        prev_incomplete = is_incomplete(v);
        prev_input = v;
    }

    static constexpr size_t kSeed = 64;
    HYPERJSON_INLINE void block(const uint8_t* p, bool ascii) noexcept {
        const __m512i v = _mm512_loadu_si512(p);
        if (HYPERJSON_LIKELY(ascii)) check_ascii_fast(v); else check_utf8_bytes(v);
    }

    HYPERJSON_INLINE void check_ascii_fast(__m512i v) noexcept {
        // Pure ASCII block: only fails if previous block ended with incomplete multi-byte char
        error = _mm512_or_si512(error, prev_incomplete);
        prev_incomplete = _mm512_setzero_si512();
        prev_input = v;
    }

    // Start mid-document: the 64 bytes before the chunk are the context.
    HYPERJSON_INLINE void seed(const uint8_t* prev64) noexcept {
        prev_input = _mm512_loadu_si512(prev64);
        prev_incomplete = is_incomplete(prev_input);
    }

    HYPERJSON_INLINE bool body_ok() const noexcept { return _mm512_test_epi8_mask(error, error) == 0; }

    HYPERJSON_INLINE bool is_ok() const noexcept {
        __m512i final_err = _mm512_or_si512(error, prev_incomplete);
        return _mm512_test_epi8_mask(final_err, final_err) == 0;
    }
};
#endif

#if HYPERJSON_HAS_NEON
// Keiser-Lemire UTF-8 validator for ARM64 NEON (16 bytes per step, same tables as the
// AVX-512 validator above). ASCII-only 64-byte blocks cost one OR-reduce.
struct NeonUtf8Validator {
    uint8x16_t prev_input = vdupq_n_u8(0);
    uint8x16_t prev_incomplete = vdupq_n_u8(0);
    uint8x16_t error = vdupq_n_u8(0);

    HYPERJSON_INLINE void check16(uint8x16_t in) noexcept {
        static constexpr uint8_t BYTE1_HI[16] = {0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
                                                 0x80, 0x80, 0x80, 0x80, 0x11, 0x01, 0x25, 0x49};
        static constexpr uint8_t BYTE1_LO[16] = {0xD7, 0x93, 0x83, 0x83, 0x8B, 0xCB, 0xCB, 0xCB,
                                                 0xCB, 0xCB, 0xCB, 0xCB, 0xCB, 0xEB, 0xCB, 0xCB};
        static constexpr uint8_t BYTE2_HI[16] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
                                                 0xD6, 0x9E, 0xBA, 0xBA, 0x01, 0x01, 0x01, 0x01};
        static constexpr uint8_t MAX_VAL[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                                255, 255, 255, 255, 255, 0xEF, 0xDF, 0xBF};
        const uint8x16_t p1 = vextq_u8(prev_input, in, 15);
        const uint8x16_t sc = vandq_u8(
            vandq_u8(vqtbl1q_u8(vld1q_u8(BYTE1_HI), vshrq_n_u8(p1, 4)),
                     vqtbl1q_u8(vld1q_u8(BYTE1_LO), vandq_u8(p1, vdupq_n_u8(0x0F)))),
            vqtbl1q_u8(vld1q_u8(BYTE2_HI), vshrq_n_u8(in, 4)));
        const uint8x16_t p2 = vextq_u8(prev_input, in, 14);
        const uint8x16_t p3 = vextq_u8(prev_input, in, 13);
        const uint8x16_t must23 = vorrq_u8(vcgeq_u8(p2, vdupq_n_u8(0xE0)), vcgeq_u8(p3, vdupq_n_u8(0xF0)));
        error = vorrq_u8(error, veorq_u8(vandq_u8(must23, vdupq_n_u8(0x80)), sc));
        prev_incomplete = vcgtq_u8(in, vld1q_u8(MAX_VAL));
        prev_input = in;
    }

    HYPERJSON_INLINE void check_block(const uint8x16x4_t& v) noexcept {
        const uint8x16_t any = vorrq_u8(vorrq_u8(v.val[0], v.val[1]), vorrq_u8(v.val[2], v.val[3]));
        if (HYPERJSON_LIKELY(vmaxvq_u8(any) < 0x80)) {
            error = vorrq_u8(error, prev_incomplete);  // ASCII can't continue a multi-byte char
            prev_incomplete = vdupq_n_u8(0);
            prev_input = v.val[3];
        } else {
            check16(v.val[0]); check16(v.val[1]); check16(v.val[2]); check16(v.val[3]);
        }
    }

    static constexpr size_t kSeed = 16;
    HYPERJSON_INLINE void block(const uint8_t* p, bool ascii) noexcept {
        if (HYPERJSON_LIKELY(ascii)) {
            ascii_block(vld1q_u8(p + 48));
        } else {
            check16(vld1q_u8(p)); check16(vld1q_u8(p + 16)); check16(vld1q_u8(p + 32)); check16(vld1q_u8(p + 48));
        }
    }

    // A 64-byte block already known to be ASCII; last16 = its final 16 bytes in order.
    HYPERJSON_INLINE void ascii_block(uint8x16_t last16) noexcept {
        error = vorrq_u8(error, prev_incomplete);
        prev_incomplete = vdupq_n_u8(0);
        prev_input = last16;
    }

    // Start mid-document: the 16 bytes before the chunk are the context.
    HYPERJSON_INLINE void seed(const uint8_t* prev16) noexcept {
        static constexpr uint8_t MAX_VAL[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                                255, 255, 255, 255, 255, 0xEF, 0xDF, 0xBF};
        prev_input = vld1q_u8(prev16);
        prev_incomplete = vcgtq_u8(prev_input, vld1q_u8(MAX_VAL));
    }

    // Errors so far, not counting a character left unfinished at the end (the next chunk,
    // seeded with these bytes, checks it).
    HYPERJSON_INLINE bool body_ok() const noexcept { return vmaxvq_u8(error) == 0; }

    HYPERJSON_INLINE bool is_ok() const noexcept {
        return vmaxvq_u8(vorrq_u8(error, prev_incomplete)) == 0;
    }
};
#endif

#if HYPERJSON_ISA_SSE
// Keiser-Lemire UTF-8 validation, 16 bytes per step (SSSE3/SSE4.1).
struct SseUtf8Validator {
    static constexpr size_t kSeed = 16;
    __m128i prev_input = _mm_setzero_si128();
    __m128i prev_incomplete = _mm_setzero_si128();
    __m128i error = _mm_setzero_si128();

    static HYPERJSON_INLINE __m128i is_incomplete(__m128i v) noexcept {
        return _mm_subs_epu8(v, _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                              static_cast<char>(0xEF), static_cast<char>(0xDF), static_cast<char>(0xBF)));
    }

    HYPERJSON_INLINE void check16(__m128i in) noexcept {
        const __m128i b1hi = _mm_setr_epi8(0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, static_cast<char>(0x80),
                                           static_cast<char>(0x80), static_cast<char>(0x80), static_cast<char>(0x80), 0x11, 0x01, 0x25, 0x49);
        const __m128i b1lo = _mm_setr_epi8(static_cast<char>(0xD7), static_cast<char>(0x93), static_cast<char>(0x83),
                                           static_cast<char>(0x83), static_cast<char>(0x8B), static_cast<char>(0xCB), static_cast<char>(0xCB),
                                           static_cast<char>(0xCB), static_cast<char>(0xCB), static_cast<char>(0xCB), static_cast<char>(0xCB),
                                           static_cast<char>(0xCB), static_cast<char>(0xCB), static_cast<char>(0xEB), static_cast<char>(0xCB),
                                           static_cast<char>(0xCB));
        const __m128i b2hi = _mm_setr_epi8(0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, static_cast<char>(0xD6),
                                           static_cast<char>(0x9E), static_cast<char>(0xBA), static_cast<char>(0xBA), 0x01, 0x01, 0x01, 0x01);
        const __m128i m0f = _mm_set1_epi8(0x0F);
        const __m128i p1 = _mm_alignr_epi8(in, prev_input, 15);
        const __m128i sc = _mm_and_si128(
            _mm_and_si128(_mm_shuffle_epi8(b1hi, _mm_and_si128(_mm_srli_epi16(p1, 4), m0f)),
                          _mm_shuffle_epi8(b1lo, _mm_and_si128(p1, m0f))),
            _mm_shuffle_epi8(b2hi, _mm_and_si128(_mm_srli_epi16(in, 4), m0f)));
        const __m128i p2 = _mm_alignr_epi8(in, prev_input, 14);
        const __m128i p3 = _mm_alignr_epi8(in, prev_input, 13);
        // MSB set iff p2 >= 0xE0 (3rd byte of a 3/4-byte sequence) or p3 >= 0xF0 (4th byte).
        const __m128i must23 = _mm_and_si128(
            _mm_or_si128(_mm_subs_epu8(p2, _mm_set1_epi8(0x60)), _mm_subs_epu8(p3, _mm_set1_epi8(0x70))),
            _mm_set1_epi8(static_cast<char>(0x80)));
        error = _mm_or_si128(error, _mm_xor_si128(must23, sc));
        prev_incomplete = is_incomplete(in);
        prev_input = in;
    }

    HYPERJSON_INLINE void block(const uint8_t* p, bool ascii) noexcept {
        if (HYPERJSON_LIKELY(ascii)) {
            error = _mm_or_si128(error, prev_incomplete);  // ASCII cannot continue a multi-byte character
            prev_incomplete = _mm_setzero_si128();
            prev_input = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p + 48));
        } else {
            for (int i = 0; i < 4; ++i) check16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p + 16 * i)));
        }
    }

    HYPERJSON_INLINE void seed(const uint8_t* prev) noexcept {
        prev_input = _mm_loadu_si128(reinterpret_cast<const __m128i*>(prev));
        prev_incomplete = is_incomplete(prev_input);
    }
    HYPERJSON_INLINE bool body_ok() const noexcept { return _mm_testz_si128(error, error) != 0; }
    HYPERJSON_INLINE bool is_ok() const noexcept {
        const __m128i e = _mm_or_si128(error, prev_incomplete);
        return _mm_testz_si128(e, e) != 0;
    }
};
#endif

#if HYPERJSON_ISA_AVX2
// Keiser-Lemire UTF-8 validation, 32 bytes per step.
struct Avx2Utf8Validator {
    static constexpr size_t kSeed = 32;
    __m256i prev_input = _mm256_setzero_si256();
    __m256i prev_incomplete = _mm256_setzero_si256();
    __m256i error = _mm256_setzero_si256();

    static HYPERJSON_INLINE __m256i is_incomplete(__m256i v) noexcept {
        return _mm256_subs_epu8(v, _mm256_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                                    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                                    static_cast<char>(0xEF), static_cast<char>(0xDF), static_cast<char>(0xBF)));
    }

    template <int N>
    static HYPERJSON_INLINE __m256i prev(__m256i in, __m256i prev_in) noexcept {
        return _mm256_alignr_epi8(in, _mm256_permute2x128_si256(prev_in, in, 0x21), 16 - N);
    }

    HYPERJSON_INLINE void check32(__m256i in) noexcept {
        const __m128i b1hi128 = _mm_setr_epi8(0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, static_cast<char>(0x80),
                                              static_cast<char>(0x80), static_cast<char>(0x80), static_cast<char>(0x80), 0x11, 0x01, 0x25, 0x49);
        const __m128i b1lo128 = _mm_setr_epi8(static_cast<char>(0xD7), static_cast<char>(0x93), static_cast<char>(0x83),
                                              static_cast<char>(0x83), static_cast<char>(0x8B), static_cast<char>(0xCB), static_cast<char>(0xCB),
                                              static_cast<char>(0xCB), static_cast<char>(0xCB), static_cast<char>(0xCB), static_cast<char>(0xCB),
                                              static_cast<char>(0xCB), static_cast<char>(0xCB), static_cast<char>(0xEB), static_cast<char>(0xCB),
                                              static_cast<char>(0xCB));
        const __m128i b2hi128 = _mm_setr_epi8(0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, static_cast<char>(0xD6),
                                              static_cast<char>(0x9E), static_cast<char>(0xBA), static_cast<char>(0xBA), 0x01, 0x01, 0x01, 0x01);
        const __m256i b1hi = _mm256_broadcastsi128_si256(b1hi128), b1lo = _mm256_broadcastsi128_si256(b1lo128),
                      b2hi = _mm256_broadcastsi128_si256(b2hi128);
        const __m256i m0f = _mm256_set1_epi8(0x0F);
        const __m256i p1 = prev<1>(in, prev_input);
        const __m256i sc = _mm256_and_si256(
            _mm256_and_si256(_mm256_shuffle_epi8(b1hi, _mm256_and_si256(_mm256_srli_epi16(p1, 4), m0f)),
                             _mm256_shuffle_epi8(b1lo, _mm256_and_si256(p1, m0f))),
            _mm256_shuffle_epi8(b2hi, _mm256_and_si256(_mm256_srli_epi16(in, 4), m0f)));
        const __m256i p2 = prev<2>(in, prev_input);
        const __m256i p3 = prev<3>(in, prev_input);
        const __m256i must23 = _mm256_and_si256(
            _mm256_or_si256(_mm256_subs_epu8(p2, _mm256_set1_epi8(0x60)), _mm256_subs_epu8(p3, _mm256_set1_epi8(0x70))),
            _mm256_set1_epi8(static_cast<char>(0x80)));
        error = _mm256_or_si256(error, _mm256_xor_si256(must23, sc));
        prev_incomplete = is_incomplete(in);
        prev_input = in;
    }

    HYPERJSON_INLINE void block(const uint8_t* p, bool ascii) noexcept {
        if (HYPERJSON_LIKELY(ascii)) {
            error = _mm256_or_si256(error, prev_incomplete);
            prev_incomplete = _mm256_setzero_si256();
            prev_input = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p + 32));
        } else {
            check32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)));
            check32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p + 32)));
        }
    }

    HYPERJSON_INLINE void seed(const uint8_t* prev) noexcept {
        prev_input = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(prev));
        prev_incomplete = is_incomplete(prev_input);
    }
    HYPERJSON_INLINE bool body_ok() const noexcept { return _mm256_testz_si256(error, error) != 0; }
    HYPERJSON_INLINE bool is_ok() const noexcept {
        const __m256i e = _mm256_or_si256(error, prev_incomplete);
        return _mm256_testz_si256(e, e) != 0;
    }
};
#endif

// ---------------------------------------------------------------------------------------
// Instruction-set layer. Every kernel below is written once against this interface:
//   Block   64 input bytes in registers; load(p) reads them (NEON deinterleaves with ld4,
//           so lane order is private to the backend and masks come out in byte order)
//   eq / eq_or20   bit i of the result = (byte i == c) / ((byte i | 0x20) == c)
//   classify / cmask / cany   one table lookup gives each byte its class bits (CLS_*);
//           cmask(bits) = bytes in any of those classes, cany = OR of all class bytes
//   is_ascii, prefix_xor, Utf8 (incremental validator; kSeed bytes of left context)
// ---------------------------------------------------------------------------------------
inline constexpr uint8_t CLS_SEP = 0x01;      // , :   (also * and <, which are invalid outside strings)
inline constexpr uint8_t CLS_QUOTE = 0x02;    // "
inline constexpr uint8_t CLS_BRACKET = 0x04;  // [ ] { }
inline constexpr uint8_t CLS_SPACE = 0x08;    // space
inline constexpr uint8_t CLS_WS = 0x10;       // \t \n \r
inline constexpr uint8_t CLS_BS = 0x20;       // backslash
inline constexpr uint8_t CLS_CTRL = 0x40;     // < 0x20
inline constexpr uint8_t CLS_HIGH = 0x80;     // >= 0x80
alignas(16) inline constexpr uint8_t CLS_LO[16] = {0xC8, 0xC0, 0xC2, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0,
                                                   0xC0, 0xD0, 0xD1, 0xC4, 0xE1, 0xD4, 0xC0, 0xC0};
alignas(16) inline constexpr uint8_t CLS_HI[16] = {0x50, 0x40, 0x0B, 0x01, 0x00, 0x24, 0x00, 0x04,
                                                   0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
constexpr uint64_t bytes_of(uint8_t b) noexcept { return b * 0x0101010101010101ULL; }

// Shift-xor ladder: bit i = x[0] ^ ... ^ x[i].
HYPERJSON_INLINE uint64_t prefix_xor_ladder(uint64_t x) noexcept {
    x ^= x << 1; x ^= x << 2; x ^= x << 4; x ^= x << 8; x ^= x << 16; x ^= x << 32;
    return x;
}

#if HYPERJSON_HAS_X86
HYPERJSON_INLINE uint64_t prefix_xor_x86(uint64_t x) noexcept {
#if HYPERJSON_PCLMUL
    return static_cast<uint64_t>(_mm_cvtsi128_si64(_mm_clmulepi64_si128(
        _mm_cvtsi64_si128(static_cast<long long>(x)), _mm_set1_epi8(static_cast<char>(0xFF)), 0)));
#else
    return prefix_xor_ladder(x);
#endif
}
#endif

// The portable tier: no intrinsics, eight bytes per 64-bit word (SWAR). A byte's class comes
// from one 256-entry table; a mask over 64 bytes is built word by word with an exact
// zero-byte test and a multiply that gathers the eight flag bits into one byte.
struct ClsTable256 {
    uint8_t v[256];
    constexpr ClsTable256() : v{} { for (int i = 0; i < 256; ++i) v[i] = static_cast<uint8_t>(CLS_LO[i & 15] & CLS_HI[i >> 4]); }
};
inline constexpr ClsTable256 CLS_256{};

struct IsaScalar {
    static constexpr const char* name = "scalar";
    static constexpr bool kIncrementalUtf8 = false;
    struct Block { const uint8_t* p; };
    struct Cls { uint64_t w[8]; };   // the class byte of input byte 8*i + j is byte j of w[i]
    struct Utf8 {
        static constexpr size_t kSeed = 0;
        void block(const uint8_t*, bool) noexcept {}
        void seed(const uint8_t*) noexcept {}
        bool body_ok() const noexcept { return true; }
        bool is_ok() const noexcept { return true; }
    };
    // Bit j of the result = byte j of x is nonzero (exact: no borrow crosses bytes).
    static HYPERJSON_INLINE uint64_t nonzero_bits(uint64_t x) noexcept {
        const uint64_t h = (((x & bytes_of(0x7F)) + bytes_of(0x7F)) | x) & bytes_of(0x80);
        return ((h >> 7) * 0x0102040810204080ULL) >> 56;   // bits 7, 15, .. 63 -> bits 0..7
    }
    static HYPERJSON_INLINE Block load(const uint8_t* p) noexcept { return {p}; }
    static HYPERJSON_INLINE uint64_t eq(const Block& b, uint8_t c) noexcept {
        uint64_t m = 0;
        for (int i = 0; i < 8; ++i) m |= (~nonzero_bits(load_le64(b.p + 8 * i) ^ bytes_of(c)) & 0xFF) << (8 * i);
        return m;
    }
    static HYPERJSON_INLINE uint64_t eq_or20(const Block& b, uint8_t c) noexcept {
        uint64_t m = 0;
        for (int i = 0; i < 8; ++i) m |= (~nonzero_bits((load_le64(b.p + 8 * i) | bytes_of(0x20)) ^ bytes_of(c)) & 0xFF) << (8 * i);
        return m;
    }
    static HYPERJSON_INLINE Cls classify(const Block& b) noexcept {
        Cls r;
        for (int i = 0; i < 8; ++i) {
            const uint8_t* q = b.p + 8 * i;
            uint64_t v = 0;
            for (int j = 0; j < 8; ++j) v |= static_cast<uint64_t>(CLS_256.v[q[j]]) << (8 * j);
            r.w[i] = v;
        }
        return r;
    }
    static HYPERJSON_INLINE uint64_t cmask(const Cls& c, uint8_t bits) noexcept {
        uint64_t m = 0;
        for (int i = 0; i < 8; ++i) m |= nonzero_bits(c.w[i] & bytes_of(bits)) << (8 * i);
        return m;
    }
    static HYPERJSON_INLINE uint64_t cany(const Cls& c) noexcept {
        uint64_t a = 0;
        for (int i = 0; i < 8; ++i) a |= c.w[i];
        return a;
    }
    static HYPERJSON_INLINE bool is_ascii(const Block& b) noexcept {
        uint64_t a = 0;
        for (int i = 0; i < 8; ++i) a |= load_le64(b.p + 8 * i);
        return (a & bytes_of(0x80)) == 0;
    }
    static HYPERJSON_INLINE uint64_t prefix_xor(uint64_t x) noexcept { return prefix_xor_ladder(x); }
};

#if HYPERJSON_ISA_NEON
struct IsaNeon {
    static constexpr const char* name = "NEON";
    static constexpr bool kIncrementalUtf8 = true;
    struct Block { uint8x16x4_t v; };
    struct Cls { uint8x16_t c[4]; };
    using Utf8 = NeonUtf8Validator;

    static HYPERJSON_INLINE Block load(const uint8_t* p) noexcept { return {vld4q_u8(p)}; }

    // Lane i of register k holds input byte 4*i + k. Three shift-inserts gather the four
    // masks into the top nibble of each byte, a fourth mirrors it down, and a narrowing
    // shift packs two bytes into one: bit j of the result is input byte j.
    static HYPERJSON_INLINE uint64_t movemask(uint8x16_t a0, uint8x16_t a1, uint8x16_t a2, uint8x16_t a3) noexcept {
        const uint8x16_t t0 = vsriq_n_u8(a1, a0, 1), t1 = vsriq_n_u8(a3, a2, 1);
        const uint8x16_t t2 = vsriq_n_u8(t1, t0, 2);
        const uint8x16_t t3 = vsriq_n_u8(t2, t2, 4);
        return vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(t3), 4)), 0);
    }
    static HYPERJSON_INLINE uint64_t eq(const Block& b, uint8_t c) noexcept {
        const uint8x16_t k = vdupq_n_u8(c);
        return movemask(vceqq_u8(b.v.val[0], k), vceqq_u8(b.v.val[1], k), vceqq_u8(b.v.val[2], k), vceqq_u8(b.v.val[3], k));
    }
    static HYPERJSON_INLINE uint64_t eq_or20(const Block& b, uint8_t c) noexcept {
        const uint8x16_t k = vdupq_n_u8(c), f = vdupq_n_u8(0x20);
        return movemask(vceqq_u8(vorrq_u8(b.v.val[0], f), k), vceqq_u8(vorrq_u8(b.v.val[1], f), k),
                        vceqq_u8(vorrq_u8(b.v.val[2], f), k), vceqq_u8(vorrq_u8(b.v.val[3], f), k));
    }
    static HYPERJSON_INLINE Cls classify(const Block& b) noexcept {
        const uint8x16_t lo = vld1q_u8(CLS_LO), hi = vld1q_u8(CLS_HI), m0f = vdupq_n_u8(0x0F);
        Cls r;
        for (int i = 0; i < 4; ++i) {
            const uint8x16_t x = b.v.val[i];
            r.c[i] = vandq_u8(vqtbl1q_u8(lo, vandq_u8(x, m0f)), vqtbl1q_u8(hi, vshrq_n_u8(x, 4)));
        }
        return r;
    }
    static HYPERJSON_INLINE uint64_t cmask(const Cls& c, uint8_t bits) noexcept {
        const uint8x16_t k = vdupq_n_u8(bits);
        return movemask(vtstq_u8(c.c[0], k), vtstq_u8(c.c[1], k), vtstq_u8(c.c[2], k), vtstq_u8(c.c[3], k));
    }
    static HYPERJSON_INLINE uint64_t cany(const Cls& c) noexcept {
        const uint64x2_t o = vreinterpretq_u64_u8(vorrq_u8(vorrq_u8(c.c[0], c.c[1]), vorrq_u8(c.c[2], c.c[3])));
        return vgetq_lane_u64(o, 0) | vgetq_lane_u64(o, 1);
    }
    static HYPERJSON_INLINE bool is_ascii(const Block& b) noexcept {
        return vmaxvq_u8(vorrq_u8(vorrq_u8(b.v.val[0], b.v.val[1]), vorrq_u8(b.v.val[2], b.v.val[3]))) < 0x80;
    }
    // The six-step ladder measured faster than PMULL here: the move into and out of a SIMD
    // register costs more than the shifts.
    static HYPERJSON_INLINE uint64_t prefix_xor(uint64_t x) noexcept { return prefix_xor_ladder(x); }
};
using Isa = IsaNeon;
#elif HYPERJSON_ISA_AVX512
struct IsaAvx512 {
    static constexpr const char* name = "AVX-512";
    static constexpr bool kIncrementalUtf8 = true;
    struct Block { __m512i v; };
    struct Cls { __m512i c; };
    using Utf8 = Avx512Utf8Validator;

    static HYPERJSON_INLINE Block load(const uint8_t* p) noexcept { return {_mm512_loadu_si512(p)}; }
    static HYPERJSON_INLINE uint64_t eq(const Block& b, uint8_t c) noexcept {
        return static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(b.v, _mm512_set1_epi8(static_cast<char>(c))));
    }
    static HYPERJSON_INLINE uint64_t eq_or20(const Block& b, uint8_t c) noexcept {
        return static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(_mm512_or_si512(b.v, _mm512_set1_epi8(0x20)),
                                                            _mm512_set1_epi8(static_cast<char>(c))));
    }
    static HYPERJSON_INLINE Cls classify(const Block& b) noexcept {
        const __m512i lo = _mm512_broadcast_i32x4(_mm_load_si128(reinterpret_cast<const __m128i*>(CLS_LO)));
        const __m512i hi = _mm512_broadcast_i32x4(_mm_load_si128(reinterpret_cast<const __m128i*>(CLS_HI)));
        const __m512i m0f = _mm512_set1_epi8(0x0F);
        return {_mm512_and_si512(_mm512_shuffle_epi8(lo, _mm512_and_si512(b.v, m0f)),
                                 _mm512_shuffle_epi8(hi, _mm512_and_si512(_mm512_srli_epi16(b.v, 4), m0f)))};
    }
    static HYPERJSON_INLINE uint64_t cmask(const Cls& c, uint8_t bits) noexcept {
        return static_cast<uint64_t>(_mm512_test_epi8_mask(c.c, _mm512_set1_epi8(static_cast<char>(bits))));
    }
    static HYPERJSON_INLINE uint64_t cany(const Cls& c) noexcept {
        const __m256i h = _mm256_or_si256(_mm512_castsi512_si256(c.c), _mm512_extracti64x4_epi64(c.c, 1));
        const __m128i o = _mm_or_si128(_mm256_castsi256_si128(h), _mm256_extracti128_si256(h, 1));
        return static_cast<uint64_t>(_mm_cvtsi128_si64(o)) | static_cast<uint64_t>(_mm_extract_epi64(o, 1));
    }
    static HYPERJSON_INLINE bool is_ascii(const Block& b) noexcept { return _mm512_movepi8_mask(b.v) == 0; }
    static HYPERJSON_INLINE uint64_t prefix_xor(uint64_t x) noexcept { return prefix_xor_x86(x); }
};
using Isa = IsaAvx512;
#elif HYPERJSON_ISA_AVX2
struct IsaAvx2 {
    static constexpr const char* name = "AVX2";
    static constexpr bool kIncrementalUtf8 = true;
    struct Block { __m256i v[2]; };
    struct Cls { __m256i c[2]; };
    using Utf8 = Avx2Utf8Validator;

    static HYPERJSON_INLINE Block load(const uint8_t* p) noexcept {
        return {{_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)),
                 _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p + 32))}};
    }
    static HYPERJSON_INLINE uint64_t mask2(__m256i a, __m256i b) noexcept {
        return static_cast<uint64_t>(static_cast<uint32_t>(_mm256_movemask_epi8(a))) |
               (static_cast<uint64_t>(static_cast<uint32_t>(_mm256_movemask_epi8(b))) << 32);
    }
    static HYPERJSON_INLINE uint64_t eq(const Block& b, uint8_t c) noexcept {
        const __m256i k = _mm256_set1_epi8(static_cast<char>(c));
        return mask2(_mm256_cmpeq_epi8(b.v[0], k), _mm256_cmpeq_epi8(b.v[1], k));
    }
    static HYPERJSON_INLINE uint64_t eq_or20(const Block& b, uint8_t c) noexcept {
        const __m256i k = _mm256_set1_epi8(static_cast<char>(c)), f = _mm256_set1_epi8(0x20);
        return mask2(_mm256_cmpeq_epi8(_mm256_or_si256(b.v[0], f), k), _mm256_cmpeq_epi8(_mm256_or_si256(b.v[1], f), k));
    }
    static HYPERJSON_INLINE Cls classify(const Block& b) noexcept {
        const __m256i lo = _mm256_broadcastsi128_si256(_mm_load_si128(reinterpret_cast<const __m128i*>(CLS_LO)));
        const __m256i hi = _mm256_broadcastsi128_si256(_mm_load_si128(reinterpret_cast<const __m128i*>(CLS_HI)));
        const __m256i m0f = _mm256_set1_epi8(0x0F);
        Cls r;
        for (int i = 0; i < 2; ++i) {
            const __m256i x = b.v[i];
            r.c[i] = _mm256_and_si256(_mm256_shuffle_epi8(lo, _mm256_and_si256(x, m0f)),
                                      _mm256_shuffle_epi8(hi, _mm256_and_si256(_mm256_srli_epi16(x, 4), m0f)));
        }
        return r;
    }
    static HYPERJSON_INLINE uint64_t cmask(const Cls& c, uint8_t bits) noexcept {
        const __m256i k = _mm256_set1_epi8(static_cast<char>(bits)), z = _mm256_setzero_si256();
        return ~mask2(_mm256_cmpeq_epi8(_mm256_and_si256(c.c[0], k), z), _mm256_cmpeq_epi8(_mm256_and_si256(c.c[1], k), z));
    }
    static HYPERJSON_INLINE uint64_t cany(const Cls& c) noexcept {
        const __m256i h = _mm256_or_si256(c.c[0], c.c[1]);
        const __m128i o = _mm_or_si128(_mm256_castsi256_si128(h), _mm256_extracti128_si256(h, 1));
        return static_cast<uint64_t>(_mm_cvtsi128_si64(o)) | static_cast<uint64_t>(_mm_extract_epi64(o, 1));
    }
    static HYPERJSON_INLINE bool is_ascii(const Block& b) noexcept {
        return _mm256_movemask_epi8(_mm256_or_si256(b.v[0], b.v[1])) == 0;
    }
    static HYPERJSON_INLINE uint64_t prefix_xor(uint64_t x) noexcept { return prefix_xor_x86(x); }
};
using Isa = IsaAvx2;
#elif HYPERJSON_ISA_SSE
struct IsaSse {
    static constexpr const char* name = "SSE4.2";
    static constexpr bool kIncrementalUtf8 = true;
    struct Block { __m128i v[4]; };
    struct Cls { __m128i c[4]; };
    using Utf8 = SseUtf8Validator;

    static HYPERJSON_INLINE Block load(const uint8_t* p) noexcept {
        Block b;
        for (int i = 0; i < 4; ++i) b.v[i] = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p + 16 * i));
        return b;
    }
    static HYPERJSON_INLINE uint64_t mask4(__m128i a, __m128i b, __m128i c, __m128i d) noexcept {
        return static_cast<uint64_t>(static_cast<uint32_t>(_mm_movemask_epi8(a))) |
               (static_cast<uint64_t>(static_cast<uint32_t>(_mm_movemask_epi8(b))) << 16) |
               (static_cast<uint64_t>(static_cast<uint32_t>(_mm_movemask_epi8(c))) << 32) |
               (static_cast<uint64_t>(static_cast<uint32_t>(_mm_movemask_epi8(d))) << 48);
    }
    static HYPERJSON_INLINE uint64_t eq(const Block& b, uint8_t c) noexcept {
        const __m128i k = _mm_set1_epi8(static_cast<char>(c));
        return mask4(_mm_cmpeq_epi8(b.v[0], k), _mm_cmpeq_epi8(b.v[1], k), _mm_cmpeq_epi8(b.v[2], k), _mm_cmpeq_epi8(b.v[3], k));
    }
    static HYPERJSON_INLINE uint64_t eq_or20(const Block& b, uint8_t c) noexcept {
        const __m128i k = _mm_set1_epi8(static_cast<char>(c)), f = _mm_set1_epi8(0x20);
        return mask4(_mm_cmpeq_epi8(_mm_or_si128(b.v[0], f), k), _mm_cmpeq_epi8(_mm_or_si128(b.v[1], f), k),
                     _mm_cmpeq_epi8(_mm_or_si128(b.v[2], f), k), _mm_cmpeq_epi8(_mm_or_si128(b.v[3], f), k));
    }
    static HYPERJSON_INLINE Cls classify(const Block& b) noexcept {
        const __m128i lo = _mm_load_si128(reinterpret_cast<const __m128i*>(CLS_LO));
        const __m128i hi = _mm_load_si128(reinterpret_cast<const __m128i*>(CLS_HI));
        const __m128i m0f = _mm_set1_epi8(0x0F);
        Cls r;
        for (int i = 0; i < 4; ++i) {
            const __m128i x = b.v[i];
            r.c[i] = _mm_and_si128(_mm_shuffle_epi8(lo, _mm_and_si128(x, m0f)),
                                   _mm_shuffle_epi8(hi, _mm_and_si128(_mm_srli_epi16(x, 4), m0f)));
        }
        return r;
    }
    static HYPERJSON_INLINE uint64_t cmask(const Cls& c, uint8_t bits) noexcept {
        const __m128i k = _mm_set1_epi8(static_cast<char>(bits)), z = _mm_setzero_si128();
        return ~mask4(_mm_cmpeq_epi8(_mm_and_si128(c.c[0], k), z), _mm_cmpeq_epi8(_mm_and_si128(c.c[1], k), z),
                      _mm_cmpeq_epi8(_mm_and_si128(c.c[2], k), z), _mm_cmpeq_epi8(_mm_and_si128(c.c[3], k), z));
    }
    static HYPERJSON_INLINE uint64_t cany(const Cls& c) noexcept {
        const __m128i o = _mm_or_si128(_mm_or_si128(c.c[0], c.c[1]), _mm_or_si128(c.c[2], c.c[3]));
        return static_cast<uint64_t>(_mm_cvtsi128_si64(o)) | static_cast<uint64_t>(_mm_extract_epi64(o, 1));
    }
    static HYPERJSON_INLINE bool is_ascii(const Block& b) noexcept {
        return _mm_movemask_epi8(_mm_or_si128(_mm_or_si128(b.v[0], b.v[1]), _mm_or_si128(b.v[2], b.v[3]))) == 0;
    }
    static HYPERJSON_INLINE uint64_t prefix_xor(uint64_t x) noexcept { return prefix_xor_x86(x); }
};
using Isa = IsaSse;
#else
using Isa = IsaScalar;
#define HYPERJSON_ISA_SCALAR 1  // sax_run finds events byte by byte instead of through Stage1
#endif
#ifndef HYPERJSON_ISA_SCALAR
#define HYPERJSON_ISA_SCALAR 0
#endif

HYPERJSON_INLINE uint64_t prefix_xor(uint64_t x) noexcept { return Isa::prefix_xor(x); }

// End-of-input UTF-8 verdict: incremental validators answer from their state; the scalar
// backend validates the whole input here.
template <class I>
HYPERJSON_INLINE bool utf8_final_ok(const typename I::Utf8& u, const uint8_t* data, size_t len) noexcept {
    if constexpr (I::kIncrementalUtf8) { (void)data; (void)len; return u.is_ok(); }
    else { (void)u; return validate_utf8_range(data, len); }
}

// Stage 1 of one 64-byte block, shared by the index builder and the SAX parser. Carries
// the state that crosses blocks: an odd backslash run, being inside a string, whether the
// previous byte could continue a scalar, and the first control-character-in-string error.
template <class I>
struct Stage1 {
    uint64_t prev_escaped = 0, prev_in_string = 0, prev_non_scalar = 1, ctrl_err = 0;
    typename I::Utf8 utf8;

    // structural: token starts (brackets, separators, opening quotes, first byte of a
    //   scalar); closeq: closing quotes; escaped: the byte after each backslash (to
    //   validate); bs: backslash positions (0 when the block has none).
    HYPERJSON_INLINE void block(const uint8_t* p, bool validate_utf8, uint64_t& structural, uint64_t& closeq,
                                uint64_t& escaped, uint64_t& bs) noexcept {
        const auto b = I::load(p);
        const auto cls = I::classify(b);
        const uint64_t any = I::cany(cls);
        if (validate_utf8) utf8.block(p, (any & bytes_of(CLS_HIGH)) == 0);
        const uint64_t op = I::cmask(cls, CLS_SEP | CLS_BRACKET), ws = I::cmask(cls, CLS_SPACE | CLS_WS);
        if (prev_in_string == 0 && prev_escaped == 0 && (any & bytes_of(CLS_QUOTE | CLS_BS)) == 0) {
            // No quote, no backslash, not inside a string: there are no strings, escapes or
            // control characters to look for.
            const uint64_t non_scalar = ws | op;
            const uint64_t follows = (non_scalar << 1) | prev_non_scalar;
            prev_non_scalar = non_scalar >> 63;
            structural = op | (~non_scalar & follows);
            closeq = 0;
            escaped = 0;
            bs = 0;
            return;
        }
        bs = (any & bytes_of(CLS_BS)) ? I::cmask(cls, CLS_BS) : 0;
        const uint64_t ct = (any & bytes_of(CLS_CTRL)) ? I::cmask(cls, CLS_CTRL) : 0;
        uint64_t q = I::cmask(cls, CLS_QUOTE);
        // The carry trick may also flag backslashes inside a run, which are always valid
        // escapes, so backslash positions are dropped from `escaped`.
        escaped = compute_escaped_mask(bs, prev_escaped);
        q &= ~escaped;
        escaped &= ~bs;
        const uint64_t s = I::prefix_xor(q) ^ prev_in_string;
        prev_in_string = static_cast<uint64_t>(static_cast<int64_t>(s) >> 63);
        ctrl_err |= ct & s;
        const uint64_t str_all = s | q;
        const uint64_t non_scalar = ws | op | str_all;
        const uint64_t follows = (non_scalar << 1) | prev_non_scalar;
        prev_non_scalar = non_scalar >> 63;
        structural = (op & ~str_all) | (q & s) | (~non_scalar & follows);
        closeq = q & ~s;
    }
};


// Fast SWAR 8-digit unsigned integer parser
HYPERJSON_INLINE bool is_8_digits(uint64_t v) noexcept {
    uint64_t a = v + 0x4646464646464646ULL;
    uint64_t b = v - 0x3030303030303030ULL;
    return ((a | b) & 0x8080808080808080ULL) == 0;
}

HYPERJSON_INLINE uint64_t parse_8_digits_swar(uint64_t v) noexcept {
    v = (v & 0x0F0F0F0F0F0F0F0FULL);
    v = (v * 2561ULL) >> 8;
    v = (v & 0x00FF00FF00FF00FFULL) * 6553601ULL >> 16;
    return ((v & 0x0000FFFF0000FFFFULL) * 42949672960001ULL) >> 32;
}

// Parses an unsigned integer and advances p past it. Rejects leading zeros, overflow,
// and non-integer tails: "1.5" / "1e3" -> TypeMismatch, "12ab" -> InvalidSyntax.
HYPERJSON_INLINE Error parse_u64_advance(const char*& p, uint64_t& out) noexcept {
    uint8_t c0 = static_cast<uint8_t>(p[0]);
    if (HYPERJSON_UNLIKELY(c0 < '0' || c0 > '9')) return Error::TypeMismatch;
    uint64_t val = 0;
    if (c0 == '0') {
        ++p;
        if (HYPERJSON_UNLIKELY(static_cast<uint8_t>(*p - '0') <= 9)) return Error::InvalidSyntax;
    } else {
        uint64_t chunk = load_le64(p);
        if (is_8_digits(chunk)) {
            val = parse_8_digits_swar(chunk);
            p += 8;
            chunk = load_le64(p);
            if (is_8_digits(chunk)) {
                val = val * 100000000ULL + parse_8_digits_swar(chunk);
                p += 8;
            }
        }
        while (true) {
            uint8_t d = static_cast<uint8_t>(*p - '0');
            if (d > 9) break;
            if (HYPERJSON_UNLIKELY(val > 1844674407370955161ULL ||
                (val == 1844674407370955161ULL && d > 5))) {
                return Error::NumberOverflow;
            }
            val = val * 10 + d;
            ++p;
        }
    }
    char c = *p;
    if (HYPERJSON_UNLIKELY(c == '.' || c == 'e' || c == 'E')) return Error::TypeMismatch;
    if (HYPERJSON_UNLIKELY(c != ',' && c != '}' && c != ']' && c != ' ' &&
                           c != '\n' && c != '\r' && c != '\t')) {
        return Error::InvalidSyntax;
    }
    out = val;
    return Error::Ok;
}

HYPERJSON_INLINE Error parse_u64_fast(const char* p, uint64_t& out) noexcept {
    return parse_u64_advance(p, out);
}

HYPERJSON_INLINE Error parse_i64_fast(const char* p, int64_t& out) noexcept {
    bool neg = (*p == '-');
    if (neg) ++p;
    uint64_t u = 0;
    Error err = parse_u64_fast(p, u);
    if (HYPERJSON_UNLIKELY(err != Error::Ok)) return err;
    if (neg) {
        if (HYPERJSON_UNLIKELY(u > 9223372036854775808ULL)) return Error::NumberOverflow;
        out = (u == 9223372036854775808ULL) ? std::numeric_limits<int64_t>::min()
                                            : -static_cast<int64_t>(u);
    } else {
        if (HYPERJSON_UNLIKELY(u > 9223372036854775807ULL)) return Error::NumberOverflow;
        out = static_cast<int64_t>(u);
    }
    return Error::Ok;
}

// 128-bit truncated 5^q for q in [-342, 308]: {high, low} pairs (generated, fast_float method).
inline constexpr uint64_t POW5_128[1302] = {
    0xeef453d6923bd65aULL, 0x113faa2906a13b3fULL, 0x9558b4661b6565f8ULL, 0x4ac7ca59a424c507ULL,
    0xbaaee17fa23ebf76ULL, 0x5d79bcf00d2df649ULL, 0xe95a99df8ace6f53ULL, 0xf4d82c2c107973dcULL,
    0x91d8a02bb6c10594ULL, 0x79071b9b8a4be869ULL, 0xb64ec836a47146f9ULL, 0x9748e2826cdee284ULL,
    0xe3e27a444d8d98b7ULL, 0xfd1b1b2308169b25ULL, 0x8e6d8c6ab0787f72ULL, 0xfe30f0f5e50e20f7ULL,
    0xb208ef855c969f4fULL, 0xbdbd2d335e51a935ULL, 0xde8b2b66b3bc4723ULL, 0xad2c788035e61382ULL,
    0x8b16fb203055ac76ULL, 0x4c3bcb5021afcc31ULL, 0xaddcb9e83c6b1793ULL, 0xdf4abe242a1bbf3dULL,
    0xd953e8624b85dd78ULL, 0xd71d6dad34a2af0dULL, 0x87d4713d6f33aa6bULL, 0x8672648c40e5ad68ULL,
    0xa9c98d8ccb009506ULL, 0x680efdaf511f18c2ULL, 0xd43bf0effdc0ba48ULL, 0x0212bd1b2566def2ULL,
    0x84a57695fe98746dULL, 0x014bb630f7604b57ULL, 0xa5ced43b7e3e9188ULL, 0x419ea3bd35385e2dULL,
    0xcf42894a5dce35eaULL, 0x52064cac828675b9ULL, 0x818995ce7aa0e1b2ULL, 0x7343efebd1940993ULL,
    0xa1ebfb4219491a1fULL, 0x1014ebe6c5f90bf8ULL, 0xca66fa129f9b60a6ULL, 0xd41a26e077774ef6ULL,
    0xfd00b897478238d0ULL, 0x8920b098955522b4ULL, 0x9e20735e8cb16382ULL, 0x55b46e5f5d5535b0ULL,
    0xc5a890362fddbc62ULL, 0xeb2189f734aa831dULL, 0xf712b443bbd52b7bULL, 0xa5e9ec7501d523e4ULL,
    0x9a6bb0aa55653b2dULL, 0x47b233c92125366eULL, 0xc1069cd4eabe89f8ULL, 0x999ec0bb696e840aULL,
    0xf148440a256e2c76ULL, 0xc00670ea43ca250dULL, 0x96cd2a865764dbcaULL, 0x380406926a5e5728ULL,
    0xbc807527ed3e12bcULL, 0xc605083704f5ecf2ULL, 0xeba09271e88d976bULL, 0xf7864a44c633682eULL,
    0x93445b8731587ea3ULL, 0x7ab3ee6afbe0211dULL, 0xb8157268fdae9e4cULL, 0x5960ea05bad82964ULL,
    0xe61acf033d1a45dfULL, 0x6fb92487298e33bdULL, 0x8fd0c16206306babULL, 0xa5d3b6d479f8e056ULL,
    0xb3c4f1ba87bc8696ULL, 0x8f48a4899877186cULL, 0xe0b62e2929aba83cULL, 0x331acdabfe94de87ULL,
    0x8c71dcd9ba0b4925ULL, 0x9ff0c08b7f1d0b14ULL, 0xaf8e5410288e1b6fULL, 0x07ecf0ae5ee44dd9ULL,
    0xdb71e91432b1a24aULL, 0xc9e82cd9f69d6150ULL, 0x892731ac9faf056eULL, 0xbe311c083a225cd2ULL,
    0xab70fe17c79ac6caULL, 0x6dbd630a48aaf406ULL, 0xd64d3d9db981787dULL, 0x092cbbccdad5b108ULL,
    0x85f0468293f0eb4eULL, 0x25bbf56008c58ea5ULL, 0xa76c582338ed2621ULL, 0xaf2af2b80af6f24eULL,
    0xd1476e2c07286faaULL, 0x1af5af660db4aee1ULL, 0x82cca4db847945caULL, 0x50d98d9fc890ed4dULL,
    0xa37fce126597973cULL, 0xe50ff107bab528a0ULL, 0xcc5fc196fefd7d0cULL, 0x1e53ed49a96272c8ULL,
    0xff77b1fcbebcdc4fULL, 0x25e8e89c13bb0f7aULL, 0x9faacf3df73609b1ULL, 0x77b191618c54e9acULL,
    0xc795830d75038c1dULL, 0xd59df5b9ef6a2417ULL, 0xf97ae3d0d2446f25ULL, 0x4b0573286b44ad1dULL,
    0x9becce62836ac577ULL, 0x4ee367f9430aec32ULL, 0xc2e801fb244576d5ULL, 0x229c41f793cda73fULL,
    0xf3a20279ed56d48aULL, 0x6b43527578c1110fULL, 0x9845418c345644d6ULL, 0x830a13896b78aaa9ULL,
    0xbe5691ef416bd60cULL, 0x23cc986bc656d553ULL, 0xedec366b11c6cb8fULL, 0x2cbfbe86b7ec8aa8ULL,
    0x94b3a202eb1c3f39ULL, 0x7bf7d71432f3d6a9ULL, 0xb9e08a83a5e34f07ULL, 0xdaf5ccd93fb0cc53ULL,
    0xe858ad248f5c22c9ULL, 0xd1b3400f8f9cff68ULL, 0x91376c36d99995beULL, 0x23100809b9c21fa1ULL,
    0xb58547448ffffb2dULL, 0xabd40a0c2832a78aULL, 0xe2e69915b3fff9f9ULL, 0x16c90c8f323f516cULL,
    0x8dd01fad907ffc3bULL, 0xae3da7d97f6792e3ULL, 0xb1442798f49ffb4aULL, 0x99cd11cfdf41779cULL,
    0xdd95317f31c7fa1dULL, 0x40405643d711d583ULL, 0x8a7d3eef7f1cfc52ULL, 0x482835ea666b2572ULL,
    0xad1c8eab5ee43b66ULL, 0xda3243650005eecfULL, 0xd863b256369d4a40ULL, 0x90bed43e40076a82ULL,
    0x873e4f75e2224e68ULL, 0x5a7744a6e804a291ULL, 0xa90de3535aaae202ULL, 0x711515d0a205cb36ULL,
    0xd3515c2831559a83ULL, 0x0d5a5b44ca873e03ULL, 0x8412d9991ed58091ULL, 0xe858790afe9486c2ULL,
    0xa5178fff668ae0b6ULL, 0x626e974dbe39a872ULL, 0xce5d73ff402d98e3ULL, 0xfb0a3d212dc8128fULL,
    0x80fa687f881c7f8eULL, 0x7ce66634bc9d0b99ULL, 0xa139029f6a239f72ULL, 0x1c1fffc1ebc44e80ULL,
    0xc987434744ac874eULL, 0xa327ffb266b56220ULL, 0xfbe9141915d7a922ULL, 0x4bf1ff9f0062baa8ULL,
    0x9d71ac8fada6c9b5ULL, 0x6f773fc3603db4a9ULL, 0xc4ce17b399107c22ULL, 0xcb550fb4384d21d3ULL,
    0xf6019da07f549b2bULL, 0x7e2a53a146606a48ULL, 0x99c102844f94e0fbULL, 0x2eda7444cbfc426dULL,
    0xc0314325637a1939ULL, 0xfa911155fefb5308ULL, 0xf03d93eebc589f88ULL, 0x793555ab7eba27caULL,
    0x96267c7535b763b5ULL, 0x4bc1558b2f3458deULL, 0xbbb01b9283253ca2ULL, 0x9eb1aaedfb016f16ULL,
    0xea9c227723ee8bcbULL, 0x465e15a979c1cadcULL, 0x92a1958a7675175fULL, 0x0bfacd89ec191ec9ULL,
    0xb749faed14125d36ULL, 0xcef980ec671f667bULL, 0xe51c79a85916f484ULL, 0x82b7e12780e7401aULL,
    0x8f31cc0937ae58d2ULL, 0xd1b2ecb8b0908810ULL, 0xb2fe3f0b8599ef07ULL, 0x861fa7e6dcb4aa15ULL,
    0xdfbdcece67006ac9ULL, 0x67a791e093e1d49aULL, 0x8bd6a141006042bdULL, 0xe0c8bb2c5c6d24e0ULL,
    0xaecc49914078536dULL, 0x58fae9f773886e18ULL, 0xda7f5bf590966848ULL, 0xaf39a475506a899eULL,
    0x888f99797a5e012dULL, 0x6d8406c952429603ULL, 0xaab37fd7d8f58178ULL, 0xc8e5087ba6d33b83ULL,
    0xd5605fcdcf32e1d6ULL, 0xfb1e4a9a90880a64ULL, 0x855c3be0a17fcd26ULL, 0x5cf2eea09a55067fULL,
    0xa6b34ad8c9dfc06fULL, 0xf42faa48c0ea481eULL, 0xd0601d8efc57b08bULL, 0xf13b94daf124da26ULL,
    0x823c12795db6ce57ULL, 0x76c53d08d6b70858ULL, 0xa2cb1717b52481edULL, 0x54768c4b0c64ca6eULL,
    0xcb7ddcdda26da268ULL, 0xa9942f5dcf7dfd09ULL, 0xfe5d54150b090b02ULL, 0xd3f93b35435d7c4cULL,
    0x9efa548d26e5a6e1ULL, 0xc47bc5014a1a6dafULL, 0xc6b8e9b0709f109aULL, 0x359ab6419ca1091bULL,
    0xf867241c8cc6d4c0ULL, 0xc30163d203c94b62ULL, 0x9b407691d7fc44f8ULL, 0x79e0de63425dcf1dULL,
    0xc21094364dfb5636ULL, 0x985915fc12f542e4ULL, 0xf294b943e17a2bc4ULL, 0x3e6f5b7b17b2939dULL,
    0x979cf3ca6cec5b5aULL, 0xa705992ceecf9c42ULL, 0xbd8430bd08277231ULL, 0x50c6ff782a838353ULL,
    0xece53cec4a314ebdULL, 0xa4f8bf5635246428ULL, 0x940f4613ae5ed136ULL, 0x871b7795e136be99ULL,
    0xb913179899f68584ULL, 0x28e2557b59846e3fULL, 0xe757dd7ec07426e5ULL, 0x331aeada2fe589cfULL,
    0x9096ea6f3848984fULL, 0x3ff0d2c85def7621ULL, 0xb4bca50b065abe63ULL, 0x0fed077a756b53a9ULL,
    0xe1ebce4dc7f16dfbULL, 0xd3e8495912c62894ULL, 0x8d3360f09cf6e4bdULL, 0x64712dd7abbbd95cULL,
    0xb080392cc4349decULL, 0xbd8d794d96aacfb3ULL, 0xdca04777f541c567ULL, 0xecf0d7a0fc5583a0ULL,
    0x89e42caaf9491b60ULL, 0xf41686c49db57244ULL, 0xac5d37d5b79b6239ULL, 0x311c2875c522ced5ULL,
    0xd77485cb25823ac7ULL, 0x7d633293366b828bULL, 0x86a8d39ef77164bcULL, 0xae5dff9c02033197ULL,
    0xa8530886b54dbdebULL, 0xd9f57f830283fdfcULL, 0xd267caa862a12d66ULL, 0xd072df63c324fd7bULL,
    0x8380dea93da4bc60ULL, 0x4247cb9e59f71e6dULL, 0xa46116538d0deb78ULL, 0x52d9be85f074e608ULL,
    0xcd795be870516656ULL, 0x67902e276c921f8bULL, 0x806bd9714632dff6ULL, 0x00ba1cd8a3db53b6ULL,
    0xa086cfcd97bf97f3ULL, 0x80e8a40eccd228a4ULL, 0xc8a883c0fdaf7df0ULL, 0x6122cd128006b2cdULL,
    0xfad2a4b13d1b5d6cULL, 0x796b805720085f81ULL, 0x9cc3a6eec6311a63ULL, 0xcbe3303674053bb0ULL,
    0xc3f490aa77bd60fcULL, 0xbedbfc4411068a9cULL, 0xf4f1b4d515acb93bULL, 0xee92fb5515482d44ULL,
    0x991711052d8bf3c5ULL, 0x751bdd152d4d1c4aULL, 0xbf5cd54678eef0b6ULL, 0xd262d45a78a0635dULL,
    0xef340a98172aace4ULL, 0x86fb897116c87c34ULL, 0x9580869f0e7aac0eULL, 0xd45d35e6ae3d4da0ULL,
    0xbae0a846d2195712ULL, 0x8974836059cca109ULL, 0xe998d258869facd7ULL, 0x2bd1a438703fc94bULL,
    0x91ff83775423cc06ULL, 0x7b6306a34627ddcfULL, 0xb67f6455292cbf08ULL, 0x1a3bc84c17b1d542ULL,
    0xe41f3d6a7377eecaULL, 0x20caba5f1d9e4a93ULL, 0x8e938662882af53eULL, 0x547eb47b7282ee9cULL,
    0xb23867fb2a35b28dULL, 0xe99e619a4f23aa43ULL, 0xdec681f9f4c31f31ULL, 0x6405fa00e2ec94d4ULL,
    0x8b3c113c38f9f37eULL, 0xde83bc408dd3dd04ULL, 0xae0b158b4738705eULL, 0x9624ab50b148d445ULL,
    0xd98ddaee19068c76ULL, 0x3badd624dd9b0957ULL, 0x87f8a8d4cfa417c9ULL, 0xe54ca5d70a80e5d6ULL,
    0xa9f6d30a038d1dbcULL, 0x5e9fcf4ccd211f4cULL, 0xd47487cc8470652bULL, 0x7647c3200069671fULL,
    0x84c8d4dfd2c63f3bULL, 0x29ecd9f40041e073ULL, 0xa5fb0a17c777cf09ULL, 0xf468107100525890ULL,
    0xcf79cc9db955c2ccULL, 0x7182148d4066eeb4ULL, 0x81ac1fe293d599bfULL, 0xc6f14cd848405530ULL,
    0xa21727db38cb002fULL, 0xb8ada00e5a506a7cULL, 0xca9cf1d206fdc03bULL, 0xa6d90811f0e4851cULL,
    0xfd442e4688bd304aULL, 0x908f4a166d1da663ULL, 0x9e4a9cec15763e2eULL, 0x9a598e4e043287feULL,
    0xc5dd44271ad3cdbaULL, 0x40eff1e1853f29fdULL, 0xf7549530e188c128ULL, 0xd12bee59e68ef47cULL,
    0x9a94dd3e8cf578b9ULL, 0x82bb74f8301958ceULL, 0xc13a148e3032d6e7ULL, 0xe36a52363c1faf01ULL,
    0xf18899b1bc3f8ca1ULL, 0xdc44e6c3cb279ac1ULL, 0x96f5600f15a7b7e5ULL, 0x29ab103a5ef8c0b9ULL,
    0xbcb2b812db11a5deULL, 0x7415d448f6b6f0e7ULL, 0xebdf661791d60f56ULL, 0x111b495b3464ad21ULL,
    0x936b9fcebb25c995ULL, 0xcab10dd900beec34ULL, 0xb84687c269ef3bfbULL, 0x3d5d514f40eea742ULL,
    0xe65829b3046b0afaULL, 0x0cb4a5a3112a5112ULL, 0x8ff71a0fe2c2e6dcULL, 0x47f0e785eaba72abULL,
    0xb3f4e093db73a093ULL, 0x59ed216765690f56ULL, 0xe0f218b8d25088b8ULL, 0x306869c13ec3532cULL,
    0x8c974f7383725573ULL, 0x1e414218c73a13fbULL, 0xafbd2350644eeacfULL, 0xe5d1929ef90898faULL,
    0xdbac6c247d62a583ULL, 0xdf45f746b74abf39ULL, 0x894bc396ce5da772ULL, 0x6b8bba8c328eb783ULL,
    0xab9eb47c81f5114fULL, 0x066ea92f3f326564ULL, 0xd686619ba27255a2ULL, 0xc80a537b0efefebdULL,
    0x8613fd0145877585ULL, 0xbd06742ce95f5f36ULL, 0xa798fc4196e952e7ULL, 0x2c48113823b73704ULL,
    0xd17f3b51fca3a7a0ULL, 0xf75a15862ca504c5ULL, 0x82ef85133de648c4ULL, 0x9a984d73dbe722fbULL,
    0xa3ab66580d5fdaf5ULL, 0xc13e60d0d2e0ebbaULL, 0xcc963fee10b7d1b3ULL, 0x318df905079926a8ULL,
    0xffbbcfe994e5c61fULL, 0xfdf17746497f7052ULL, 0x9fd561f1fd0f9bd3ULL, 0xfeb6ea8bedefa633ULL,
    0xc7caba6e7c5382c8ULL, 0xfe64a52ee96b8fc0ULL, 0xf9bd690a1b68637bULL, 0x3dfdce7aa3c673b0ULL,
    0x9c1661a651213e2dULL, 0x06bea10ca65c084eULL, 0xc31bfa0fe5698db8ULL, 0x486e494fcff30a62ULL,
    0xf3e2f893dec3f126ULL, 0x5a89dba3c3efccfaULL, 0x986ddb5c6b3a76b7ULL, 0xf89629465a75e01cULL,
    0xbe89523386091465ULL, 0xf6bbb397f1135823ULL, 0xee2ba6c0678b597fULL, 0x746aa07ded582e2cULL,
    0x94db483840b717efULL, 0xa8c2a44eb4571cdcULL, 0xba121a4650e4ddebULL, 0x92f34d62616ce413ULL,
    0xe896a0d7e51e1566ULL, 0x77b020baf9c81d17ULL, 0x915e2486ef32cd60ULL, 0x0ace1474dc1d122eULL,
    0xb5b5ada8aaff80b8ULL, 0x0d819992132456baULL, 0xe3231912d5bf60e6ULL, 0x10e1fff697ed6c69ULL,
    0x8df5efabc5979c8fULL, 0xca8d3ffa1ef463c1ULL, 0xb1736b96b6fd83b3ULL, 0xbd308ff8a6b17cb2ULL,
    0xddd0467c64bce4a0ULL, 0xac7cb3f6d05ddbdeULL, 0x8aa22c0dbef60ee4ULL, 0x6bcdf07a423aa96bULL,
    0xad4ab7112eb3929dULL, 0x86c16c98d2c953c6ULL, 0xd89d64d57a607744ULL, 0xe871c7bf077ba8b7ULL,
    0x87625f056c7c4a8bULL, 0x11471cd764ad4972ULL, 0xa93af6c6c79b5d2dULL, 0xd598e40d3dd89bcfULL,
    0xd389b47879823479ULL, 0x4aff1d108d4ec2c3ULL, 0x843610cb4bf160cbULL, 0xcedf722a585139baULL,
    0xa54394fe1eedb8feULL, 0xc2974eb4ee658828ULL, 0xce947a3da6a9273eULL, 0x733d226229feea32ULL,
    0x811ccc668829b887ULL, 0x0806357d5a3f525fULL, 0xa163ff802a3426a8ULL, 0xca07c2dcb0cf26f7ULL,
    0xc9bcff6034c13052ULL, 0xfc89b393dd02f0b5ULL, 0xfc2c3f3841f17c67ULL, 0xbbac2078d443ace2ULL,
    0x9d9ba7832936edc0ULL, 0xd54b944b84aa4c0dULL, 0xc5029163f384a931ULL, 0x0a9e795e65d4df11ULL,
    0xf64335bcf065d37dULL, 0x4d4617b5ff4a16d5ULL, 0x99ea0196163fa42eULL, 0x504bced1bf8e4e45ULL,
    0xc06481fb9bcf8d39ULL, 0xe45ec2862f71e1d6ULL, 0xf07da27a82c37088ULL, 0x5d767327bb4e5a4cULL,
    0x964e858c91ba2655ULL, 0x3a6a07f8d510f86fULL, 0xbbe226efb628afeaULL, 0x890489f70a55368bULL,
    0xeadab0aba3b2dbe5ULL, 0x2b45ac74ccea842eULL, 0x92c8ae6b464fc96fULL, 0x3b0b8bc90012929dULL,
    0xb77ada0617e3bbcbULL, 0x09ce6ebb40173744ULL, 0xe55990879ddcaabdULL, 0xcc420a6a101d0515ULL,
    0x8f57fa54c2a9eab6ULL, 0x9fa946824a12232dULL, 0xb32df8e9f3546564ULL, 0x47939822dc96abf9ULL,
    0xdff9772470297ebdULL, 0x59787e2b93bc56f7ULL, 0x8bfbea76c619ef36ULL, 0x57eb4edb3c55b65aULL,
    0xaefae51477a06b03ULL, 0xede622920b6b23f1ULL, 0xdab99e59958885c4ULL, 0xe95fab368e45ecedULL,
    0x88b402f7fd75539bULL, 0x11dbcb0218ebb414ULL, 0xaae103b5fcd2a881ULL, 0xd652bdc29f26a119ULL,
    0xd59944a37c0752a2ULL, 0x4be76d3346f0495fULL, 0x857fcae62d8493a5ULL, 0x6f70a4400c562ddbULL,
    0xa6dfbd9fb8e5b88eULL, 0xcb4ccd500f6bb952ULL, 0xd097ad07a71f26b2ULL, 0x7e2000a41346a7a7ULL,
    0x825ecc24c873782fULL, 0x8ed400668c0c28c8ULL, 0xa2f67f2dfa90563bULL, 0x728900802f0f32faULL,
    0xcbb41ef979346bcaULL, 0x4f2b40a03ad2ffb9ULL, 0xfea126b7d78186bcULL, 0xe2f610c84987bfa8ULL,
    0x9f24b832e6b0f436ULL, 0x0dd9ca7d2df4d7c9ULL, 0xc6ede63fa05d3143ULL, 0x91503d1c79720dbbULL,
    0xf8a95fcf88747d94ULL, 0x75a44c6397ce912aULL, 0x9b69dbe1b548ce7cULL, 0xc986afbe3ee11abaULL,
    0xc24452da229b021bULL, 0xfbe85badce996168ULL, 0xf2d56790ab41c2a2ULL, 0xfae27299423fb9c3ULL,
    0x97c560ba6b0919a5ULL, 0xdccd879fc967d41aULL, 0xbdb6b8e905cb600fULL, 0x5400e987bbc1c920ULL,
    0xed246723473e3813ULL, 0x290123e9aab23b68ULL, 0x9436c0760c86e30bULL, 0xf9a0b6720aaf6521ULL,
    0xb94470938fa89bceULL, 0xf808e40e8d5b3e69ULL, 0xe7958cb87392c2c2ULL, 0xb60b1d1230b20e04ULL,
    0x90bd77f3483bb9b9ULL, 0xb1c6f22b5e6f48c2ULL, 0xb4ecd5f01a4aa828ULL, 0x1e38aeb6360b1af3ULL,
    0xe2280b6c20dd5232ULL, 0x25c6da63c38de1b0ULL, 0x8d590723948a535fULL, 0x579c487e5a38ad0eULL,
    0xb0af48ec79ace837ULL, 0x2d835a9df0c6d851ULL, 0xdcdb1b2798182244ULL, 0xf8e431456cf88e65ULL,
    0x8a08f0f8bf0f156bULL, 0x1b8e9ecb641b58ffULL, 0xac8b2d36eed2dac5ULL, 0xe272467e3d222f3fULL,
    0xd7adf884aa879177ULL, 0x5b0ed81dcc6abb0fULL, 0x86ccbb52ea94baeaULL, 0x98e947129fc2b4e9ULL,
    0xa87fea27a539e9a5ULL, 0x3f2398d747b36224ULL, 0xd29fe4b18e88640eULL, 0x8eec7f0d19a03aadULL,
    0x83a3eeeef9153e89ULL, 0x1953cf68300424acULL, 0xa48ceaaab75a8e2bULL, 0x5fa8c3423c052dd7ULL,
    0xcdb02555653131b6ULL, 0x3792f412cb06794dULL, 0x808e17555f3ebf11ULL, 0xe2bbd88bbee40bd0ULL,
    0xa0b19d2ab70e6ed6ULL, 0x5b6aceaeae9d0ec4ULL, 0xc8de047564d20a8bULL, 0xf245825a5a445275ULL,
    0xfb158592be068d2eULL, 0xeed6e2f0f0d56712ULL, 0x9ced737bb6c4183dULL, 0x55464dd69685606bULL,
    0xc428d05aa4751e4cULL, 0xaa97e14c3c26b886ULL, 0xf53304714d9265dfULL, 0xd53dd99f4b3066a8ULL,
    0x993fe2c6d07b7fabULL, 0xe546a8038efe4029ULL, 0xbf8fdb78849a5f96ULL, 0xde98520472bdd033ULL,
    0xef73d256a5c0f77cULL, 0x963e66858f6d4440ULL, 0x95a8637627989aadULL, 0xdde7001379a44aa8ULL,
    0xbb127c53b17ec159ULL, 0x5560c018580d5d52ULL, 0xe9d71b689dde71afULL, 0xaab8f01e6e10b4a6ULL,
    0x9226712162ab070dULL, 0xcab3961304ca70e8ULL, 0xb6b00d69bb55c8d1ULL, 0x3d607b97c5fd0d22ULL,
    0xe45c10c42a2b3b05ULL, 0x8cb89a7db77c506aULL, 0x8eb98a7a9a5b04e3ULL, 0x77f3608e92adb242ULL,
    0xb267ed1940f1c61cULL, 0x55f038b237591ed3ULL, 0xdf01e85f912e37a3ULL, 0x6b6c46dec52f6688ULL,
    0x8b61313bbabce2c6ULL, 0x2323ac4b3b3da015ULL, 0xae397d8aa96c1b77ULL, 0xabec975e0a0d081aULL,
    0xd9c7dced53c72255ULL, 0x96e7bd358c904a21ULL, 0x881cea14545c7575ULL, 0x7e50d64177da2e54ULL,
    0xaa242499697392d2ULL, 0xdde50bd1d5d0b9e9ULL, 0xd4ad2dbfc3d07787ULL, 0x955e4ec64b44e864ULL,
    0x84ec3c97da624ab4ULL, 0xbd5af13bef0b113eULL, 0xa6274bbdd0fadd61ULL, 0xecb1ad8aeacdd58eULL,
    0xcfb11ead453994baULL, 0x67de18eda5814af2ULL, 0x81ceb32c4b43fcf4ULL, 0x80eacf948770ced7ULL,
    0xa2425ff75e14fc31ULL, 0xa1258379a94d028dULL, 0xcad2f7f5359a3b3eULL, 0x096ee45813a04330ULL,
    0xfd87b5f28300ca0dULL, 0x8bca9d6e188853fcULL, 0x9e74d1b791e07e48ULL, 0x775ea264cf55347eULL,
    0xc612062576589ddaULL, 0x95364afe032a819eULL, 0xf79687aed3eec551ULL, 0x3a83ddbd83f52205ULL,
    0x9abe14cd44753b52ULL, 0xc4926a9672793543ULL, 0xc16d9a0095928a27ULL, 0x75b7053c0f178294ULL,
    0xf1c90080baf72cb1ULL, 0x5324c68b12dd6339ULL, 0x971da05074da7beeULL, 0xd3f6fc16ebca5e04ULL,
    0xbce5086492111aeaULL, 0x88f4bb1ca6bcf585ULL, 0xec1e4a7db69561a5ULL, 0x2b31e9e3d06c32e6ULL,
    0x9392ee8e921d5d07ULL, 0x3aff322e62439fd0ULL, 0xb877aa3236a4b449ULL, 0x09befeb9fad487c3ULL,
    0xe69594bec44de15bULL, 0x4c2ebe687989a9b4ULL, 0x901d7cf73ab0acd9ULL, 0x0f9d37014bf60a11ULL,
    0xb424dc35095cd80fULL, 0x538484c19ef38c95ULL, 0xe12e13424bb40e13ULL, 0x2865a5f206b06fbaULL,
    0x8cbccc096f5088cbULL, 0xf93f87b7442e45d4ULL, 0xafebff0bcb24aafeULL, 0xf78f69a51539d749ULL,
    0xdbe6fecebdedd5beULL, 0xb573440e5a884d1cULL, 0x89705f4136b4a597ULL, 0x31680a88f8953031ULL,
    0xabcc77118461cefcULL, 0xfdc20d2b36ba7c3eULL, 0xd6bf94d5e57a42bcULL, 0x3d32907604691b4dULL,
    0x8637bd05af6c69b5ULL, 0xa63f9a49c2c1b110ULL, 0xa7c5ac471b478423ULL, 0x0fcf80dc33721d54ULL,
    0xd1b71758e219652bULL, 0xd3c36113404ea4a9ULL, 0x83126e978d4fdf3bULL, 0x645a1cac083126eaULL,
    0xa3d70a3d70a3d70aULL, 0x3d70a3d70a3d70a4ULL, 0xccccccccccccccccULL, 0xcccccccccccccccdULL,
    0x8000000000000000ULL, 0x0000000000000000ULL, 0xa000000000000000ULL, 0x0000000000000000ULL,
    0xc800000000000000ULL, 0x0000000000000000ULL, 0xfa00000000000000ULL, 0x0000000000000000ULL,
    0x9c40000000000000ULL, 0x0000000000000000ULL, 0xc350000000000000ULL, 0x0000000000000000ULL,
    0xf424000000000000ULL, 0x0000000000000000ULL, 0x9896800000000000ULL, 0x0000000000000000ULL,
    0xbebc200000000000ULL, 0x0000000000000000ULL, 0xee6b280000000000ULL, 0x0000000000000000ULL,
    0x9502f90000000000ULL, 0x0000000000000000ULL, 0xba43b74000000000ULL, 0x0000000000000000ULL,
    0xe8d4a51000000000ULL, 0x0000000000000000ULL, 0x9184e72a00000000ULL, 0x0000000000000000ULL,
    0xb5e620f480000000ULL, 0x0000000000000000ULL, 0xe35fa931a0000000ULL, 0x0000000000000000ULL,
    0x8e1bc9bf04000000ULL, 0x0000000000000000ULL, 0xb1a2bc2ec5000000ULL, 0x0000000000000000ULL,
    0xde0b6b3a76400000ULL, 0x0000000000000000ULL, 0x8ac7230489e80000ULL, 0x0000000000000000ULL,
    0xad78ebc5ac620000ULL, 0x0000000000000000ULL, 0xd8d726b7177a8000ULL, 0x0000000000000000ULL,
    0x878678326eac9000ULL, 0x0000000000000000ULL, 0xa968163f0a57b400ULL, 0x0000000000000000ULL,
    0xd3c21bcecceda100ULL, 0x0000000000000000ULL, 0x84595161401484a0ULL, 0x0000000000000000ULL,
    0xa56fa5b99019a5c8ULL, 0x0000000000000000ULL, 0xcecb8f27f4200f3aULL, 0x0000000000000000ULL,
    0x813f3978f8940984ULL, 0x4000000000000000ULL, 0xa18f07d736b90be5ULL, 0x5000000000000000ULL,
    0xc9f2c9cd04674edeULL, 0xa400000000000000ULL, 0xfc6f7c4045812296ULL, 0x4d00000000000000ULL,
    0x9dc5ada82b70b59dULL, 0xf020000000000000ULL, 0xc5371912364ce305ULL, 0x6c28000000000000ULL,
    0xf684df56c3e01bc6ULL, 0xc732000000000000ULL, 0x9a130b963a6c115cULL, 0x3c7f400000000000ULL,
    0xc097ce7bc90715b3ULL, 0x4b9f100000000000ULL, 0xf0bdc21abb48db20ULL, 0x1e86d40000000000ULL,
    0x96769950b50d88f4ULL, 0x1314448000000000ULL, 0xbc143fa4e250eb31ULL, 0x17d955a000000000ULL,
    0xeb194f8e1ae525fdULL, 0x5dcfab0800000000ULL, 0x92efd1b8d0cf37beULL, 0x5aa1cae500000000ULL,
    0xb7abc627050305adULL, 0xf14a3d9e40000000ULL, 0xe596b7b0c643c719ULL, 0x6d9ccd05d0000000ULL,
    0x8f7e32ce7bea5c6fULL, 0xe4820023a2000000ULL, 0xb35dbf821ae4f38bULL, 0xdda2802c8a800000ULL,
    0xe0352f62a19e306eULL, 0xd50b2037ad200000ULL, 0x8c213d9da502de45ULL, 0x4526f422cc340000ULL,
    0xaf298d050e4395d6ULL, 0x9670b12b7f410000ULL, 0xdaf3f04651d47b4cULL, 0x3c0cdd765f114000ULL,
    0x88d8762bf324cd0fULL, 0xa5880a69fb6ac800ULL, 0xab0e93b6efee0053ULL, 0x8eea0d047a457a00ULL,
    0xd5d238a4abe98068ULL, 0x72a4904598d6d880ULL, 0x85a36366eb71f041ULL, 0x47a6da2b7f864750ULL,
    0xa70c3c40a64e6c51ULL, 0x999090b65f67d924ULL, 0xd0cf4b50cfe20765ULL, 0xfff4b4e3f741cf6dULL,
    0x82818f1281ed449fULL, 0xbff8f10e7a8921a4ULL, 0xa321f2d7226895c7ULL, 0xaff72d52192b6a0dULL,
    0xcbea6f8ceb02bb39ULL, 0x9bf4f8a69f764490ULL, 0xfee50b7025c36a08ULL, 0x02f236d04753d5b4ULL,
    0x9f4f2726179a2245ULL, 0x01d762422c946590ULL, 0xc722f0ef9d80aad6ULL, 0x424d3ad2b7b97ef5ULL,
    0xf8ebad2b84e0d58bULL, 0xd2e0898765a7deb2ULL, 0x9b934c3b330c8577ULL, 0x63cc55f49f88eb2fULL,
    0xc2781f49ffcfa6d5ULL, 0x3cbf6b71c76b25fbULL, 0xf316271c7fc3908aULL, 0x8bef464e3945ef7aULL,
    0x97edd871cfda3a56ULL, 0x97758bf0e3cbb5acULL, 0xbde94e8e43d0c8ecULL, 0x3d52eeed1cbea317ULL,
    0xed63a231d4c4fb27ULL, 0x4ca7aaa863ee4bddULL, 0x945e455f24fb1cf8ULL, 0x8fe8caa93e74ef6aULL,
    0xb975d6b6ee39e436ULL, 0xb3e2fd538e122b44ULL, 0xe7d34c64a9c85d44ULL, 0x60dbbca87196b616ULL,
    0x90e40fbeea1d3a4aULL, 0xbc8955e946fe31cdULL, 0xb51d13aea4a488ddULL, 0x6babab6398bdbe41ULL,
    0xe264589a4dcdab14ULL, 0xc696963c7eed2dd1ULL, 0x8d7eb76070a08aecULL, 0xfc1e1de5cf543ca2ULL,
    0xb0de65388cc8ada8ULL, 0x3b25a55f43294bcbULL, 0xdd15fe86affad912ULL, 0x49ef0eb713f39ebeULL,
    0x8a2dbf142dfcc7abULL, 0x6e3569326c784337ULL, 0xacb92ed9397bf996ULL, 0x49c2c37f07965404ULL,
    0xd7e77a8f87daf7fbULL, 0xdc33745ec97be906ULL, 0x86f0ac99b4e8dafdULL, 0x69a028bb3ded71a3ULL,
    0xa8acd7c0222311bcULL, 0xc40832ea0d68ce0cULL, 0xd2d80db02aabd62bULL, 0xf50a3fa490c30190ULL,
    0x83c7088e1aab65dbULL, 0x792667c6da79e0faULL, 0xa4b8cab1a1563f52ULL, 0x577001b891185938ULL,
    0xcde6fd5e09abcf26ULL, 0xed4c0226b55e6f86ULL, 0x80b05e5ac60b6178ULL, 0x544f8158315b05b4ULL,
    0xa0dc75f1778e39d6ULL, 0x696361ae3db1c721ULL, 0xc913936dd571c84cULL, 0x03bc3a19cd1e38e9ULL,
    0xfb5878494ace3a5fULL, 0x04ab48a04065c723ULL, 0x9d174b2dcec0e47bULL, 0x62eb0d64283f9c76ULL,
    0xc45d1df942711d9aULL, 0x3ba5d0bd324f8394ULL, 0xf5746577930d6500ULL, 0xca8f44ec7ee36479ULL,
    0x9968bf6abbe85f20ULL, 0x7e998b13cf4e1ecbULL, 0xbfc2ef456ae276e8ULL, 0x9e3fedd8c321a67eULL,
    0xefb3ab16c59b14a2ULL, 0xc5cfe94ef3ea101eULL, 0x95d04aee3b80ece5ULL, 0xbba1f1d158724a12ULL,
    0xbb445da9ca61281fULL, 0x2a8a6e45ae8edc97ULL, 0xea1575143cf97226ULL, 0xf52d09d71a3293bdULL,
    0x924d692ca61be758ULL, 0x593c2626705f9c56ULL, 0xb6e0c377cfa2e12eULL, 0x6f8b2fb00c77836cULL,
    0xe498f455c38b997aULL, 0x0b6dfb9c0f956447ULL, 0x8edf98b59a373fecULL, 0x4724bd4189bd5eacULL,
    0xb2977ee300c50fe7ULL, 0x58edec91ec2cb657ULL, 0xdf3d5e9bc0f653e1ULL, 0x2f2967b66737e3edULL,
    0x8b865b215899f46cULL, 0xbd79e0d20082ee74ULL, 0xae67f1e9aec07187ULL, 0xecd8590680a3aa11ULL,
    0xda01ee641a708de9ULL, 0xe80e6f4820cc9495ULL, 0x884134fe908658b2ULL, 0x3109058d147fdcddULL,
    0xaa51823e34a7eedeULL, 0xbd4b46f0599fd415ULL, 0xd4e5e2cdc1d1ea96ULL, 0x6c9e18ac7007c91aULL,
    0x850fadc09923329eULL, 0x03e2cf6bc604ddb0ULL, 0xa6539930bf6bff45ULL, 0x84db8346b786151cULL,
    0xcfe87f7cef46ff16ULL, 0xe612641865679a63ULL, 0x81f14fae158c5f6eULL, 0x4fcb7e8f3f60c07eULL,
    0xa26da3999aef7749ULL, 0xe3be5e330f38f09dULL, 0xcb090c8001ab551cULL, 0x5cadf5bfd3072cc5ULL,
    0xfdcb4fa002162a63ULL, 0x73d9732fc7c8f7f6ULL, 0x9e9f11c4014dda7eULL, 0x2867e7fddcdd9afaULL,
    0xc646d63501a1511dULL, 0xb281e1fd541501b8ULL, 0xf7d88bc24209a565ULL, 0x1f225a7ca91a4226ULL,
    0x9ae757596946075fULL, 0x3375788de9b06958ULL, 0xc1a12d2fc3978937ULL, 0x0052d6b1641c83aeULL,
    0xf209787bb47d6b84ULL, 0xc0678c5dbd23a49aULL, 0x9745eb4d50ce6332ULL, 0xf840b7ba963646e0ULL,
    0xbd176620a501fbffULL, 0xb650e5a93bc3d898ULL, 0xec5d3fa8ce427affULL, 0xa3e51f138ab4cebeULL,
    0x93ba47c980e98cdfULL, 0xc66f336c36b10137ULL, 0xb8a8d9bbe123f017ULL, 0xb80b0047445d4184ULL,
    0xe6d3102ad96cec1dULL, 0xa60dc059157491e5ULL, 0x9043ea1ac7e41392ULL, 0x87c89837ad68db2fULL,
    0xb454e4a179dd1877ULL, 0x29babe4598c311fbULL, 0xe16a1dc9d8545e94ULL, 0xf4296dd6fef3d67aULL,
    0x8ce2529e2734bb1dULL, 0x1899e4a65f58660cULL, 0xb01ae745b101e9e4ULL, 0x5ec05dcff72e7f8fULL,
    0xdc21a1171d42645dULL, 0x76707543f4fa1f73ULL, 0x899504ae72497ebaULL, 0x6a06494a791c53a8ULL,
    0xabfa45da0edbde69ULL, 0x0487db9d17636892ULL, 0xd6f8d7509292d603ULL, 0x45a9d2845d3c42b6ULL,
    0x865b86925b9bc5c2ULL, 0x0b8a2392ba45a9b2ULL, 0xa7f26836f282b732ULL, 0x8e6cac7768d7141eULL,
    0xd1ef0244af2364ffULL, 0x3207d795430cd926ULL, 0x8335616aed761f1fULL, 0x7f44e6bd49e807b8ULL,
    0xa402b9c5a8d3a6e7ULL, 0x5f16206c9c6209a6ULL, 0xcd036837130890a1ULL, 0x36dba887c37a8c0fULL,
    0x802221226be55a64ULL, 0xc2494954da2c9789ULL, 0xa02aa96b06deb0fdULL, 0xf2db9baa10b7bd6cULL,
    0xc83553c5c8965d3dULL, 0x6f92829494e5acc7ULL, 0xfa42a8b73abbf48cULL, 0xcb772339ba1f17f9ULL,
    0x9c69a97284b578d7ULL, 0xff2a760414536efbULL, 0xc38413cf25e2d70dULL, 0xfef5138519684abaULL,
    0xf46518c2ef5b8cd1ULL, 0x7eb258665fc25d69ULL, 0x98bf2f79d5993802ULL, 0xef2f773ffbd97a61ULL,
    0xbeeefb584aff8603ULL, 0xaafb550ffacfd8faULL, 0xeeaaba2e5dbf6784ULL, 0x95ba2a53f983cf38ULL,
    0x952ab45cfa97a0b2ULL, 0xdd945a747bf26183ULL, 0xba756174393d88dfULL, 0x94f971119aeef9e4ULL,
    0xe912b9d1478ceb17ULL, 0x7a37cd5601aab85dULL, 0x91abb422ccb812eeULL, 0xac62e055c10ab33aULL,
    0xb616a12b7fe617aaULL, 0x577b986b314d6009ULL, 0xe39c49765fdf9d94ULL, 0xed5a7e85fda0b80bULL,
    0x8e41ade9fbebc27dULL, 0x14588f13be847307ULL, 0xb1d219647ae6b31cULL, 0x596eb2d8ae258fc8ULL,
    0xde469fbd99a05fe3ULL, 0x6fca5f8ed9aef3bbULL, 0x8aec23d680043beeULL, 0x25de7bb9480d5854ULL,
    0xada72ccc20054ae9ULL, 0xaf561aa79a10ae6aULL, 0xd910f7ff28069da4ULL, 0x1b2ba1518094da04ULL,
    0x87aa9aff79042286ULL, 0x90fb44d2f05d0842ULL, 0xa99541bf57452b28ULL, 0x353a1607ac744a53ULL,
    0xd3fa922f2d1675f2ULL, 0x42889b8997915ce8ULL, 0x847c9b5d7c2e09b7ULL, 0x69956135febada11ULL,
    0xa59bc234db398c25ULL, 0x43fab9837e699095ULL, 0xcf02b2c21207ef2eULL, 0x94f967e45e03f4bbULL,
    0x8161afb94b44f57dULL, 0x1d1be0eebac278f5ULL, 0xa1ba1ba79e1632dcULL, 0x6462d92a69731732ULL,
    0xca28a291859bbf93ULL, 0x7d7b8f7503cfdcfeULL, 0xfcb2cb35e702af78ULL, 0x5cda735244c3d43eULL,
    0x9defbf01b061adabULL, 0x3a0888136afa64a7ULL, 0xc56baec21c7a1916ULL, 0x088aaa1845b8fdd0ULL,
    0xf6c69a72a3989f5bULL, 0x8aad549e57273d45ULL, 0x9a3c2087a63f6399ULL, 0x36ac54e2f678864bULL,
    0xc0cb28a98fcf3c7fULL, 0x84576a1bb416a7ddULL, 0xf0fdf2d3f3c30b9fULL, 0x656d44a2a11c51d5ULL,
    0x969eb7c47859e743ULL, 0x9f644ae5a4b1b325ULL, 0xbc4665b596706114ULL, 0x873d5d9f0dde1feeULL,
    0xeb57ff22fc0c7959ULL, 0xa90cb506d155a7eaULL, 0x9316ff75dd87cbd8ULL, 0x09a7f12442d588f2ULL,
    0xb7dcbf5354e9beceULL, 0x0c11ed6d538aeb2fULL, 0xe5d3ef282a242e81ULL, 0x8f1668c8a86da5faULL,
    0x8fa475791a569d10ULL, 0xf96e017d694487bcULL, 0xb38d92d760ec4455ULL, 0x37c981dcc395a9acULL,
    0xe070f78d3927556aULL, 0x85bbe253f47b1417ULL, 0x8c469ab843b89562ULL, 0x93956d7478ccec8eULL,
    0xaf58416654a6babbULL, 0x387ac8d1970027b2ULL, 0xdb2e51bfe9d0696aULL, 0x06997b05fcc0319eULL,
    0x88fcf317f22241e2ULL, 0x441fece3bdf81f03ULL, 0xab3c2fddeeaad25aULL, 0xd527e81cad7626c3ULL,
    0xd60b3bd56a5586f1ULL, 0x8a71e223d8d3b074ULL, 0x85c7056562757456ULL, 0xf6872d5667844e49ULL,
    0xa738c6bebb12d16cULL, 0xb428f8ac016561dbULL, 0xd106f86e69d785c7ULL, 0xe13336d701beba52ULL,
    0x82a45b450226b39cULL, 0xecc0024661173473ULL, 0xa34d721642b06084ULL, 0x27f002d7f95d0190ULL,
    0xcc20ce9bd35c78a5ULL, 0x31ec038df7b441f4ULL, 0xff290242c83396ceULL, 0x7e67047175a15271ULL,
    0x9f79a169bd203e41ULL, 0x0f0062c6e984d386ULL, 0xc75809c42c684dd1ULL, 0x52c07b78a3e60868ULL,
    0xf92e0c3537826145ULL, 0xa7709a56ccdf8a82ULL, 0x9bbcc7a142b17ccbULL, 0x88a66076400bb691ULL,
    0xc2abf989935ddbfeULL, 0x6acff893d00ea435ULL, 0xf356f7ebf83552feULL, 0x0583f6b8c4124d43ULL,
    0x98165af37b2153deULL, 0xc3727a337a8b704aULL, 0xbe1bf1b059e9a8d6ULL, 0x744f18c0592e4c5cULL,
    0xeda2ee1c7064130cULL, 0x1162def06f79df73ULL, 0x9485d4d1c63e8be7ULL, 0x8addcb5645ac2ba8ULL,
    0xb9a74a0637ce2ee1ULL, 0x6d953e2bd7173692ULL, 0xe8111c87c5c1ba99ULL, 0xc8fa8db6ccdd0437ULL,
    0x910ab1d4db9914a0ULL, 0x1d9c9892400a22a2ULL, 0xb54d5e4a127f59c8ULL, 0x2503beb6d00cab4bULL,
    0xe2a0b5dc971f303aULL, 0x2e44ae64840fd61dULL, 0x8da471a9de737e24ULL, 0x5ceaecfed289e5d2ULL,
    0xb10d8e1456105dadULL, 0x7425a83e872c5f47ULL, 0xdd50f1996b947518ULL, 0xd12f124e28f77719ULL,
    0x8a5296ffe33cc92fULL, 0x82bd6b70d99aaa6fULL, 0xace73cbfdc0bfb7bULL, 0x636cc64d1001550bULL,
    0xd8210befd30efa5aULL, 0x3c47f7e05401aa4eULL, 0x8714a775e3e95c78ULL, 0x65acfaec34810a71ULL,
    0xa8d9d1535ce3b396ULL, 0x7f1839a741a14d0dULL, 0xd31045a8341ca07cULL, 0x1ede48111209a050ULL,
    0x83ea2b892091e44dULL, 0x934aed0aab460432ULL, 0xa4e4b66b68b65d60ULL, 0xf81da84d5617853fULL,
    0xce1de40642e3f4b9ULL, 0x36251260ab9d668eULL, 0x80d2ae83e9ce78f3ULL, 0xc1d72b7c6b426019ULL,
    0xa1075a24e4421730ULL, 0xb24cf65b8612f81fULL, 0xc94930ae1d529cfcULL, 0xdee033f26797b627ULL,
    0xfb9b7cd9a4a7443cULL, 0x169840ef017da3b1ULL, 0x9d412e0806e88aa5ULL, 0x8e1f289560ee864eULL,
    0xc491798a08a2ad4eULL, 0xf1a6f2bab92a27e2ULL, 0xf5b5d7ec8acb58a2ULL, 0xae10af696774b1dbULL,
    0x9991a6f3d6bf1765ULL, 0xacca6da1e0a8ef29ULL, 0xbff610b0cc6edd3fULL, 0x17fd090a58d32af3ULL,
    0xeff394dcff8a948eULL, 0xddfc4b4cef07f5b0ULL, 0x95f83d0a1fb69cd9ULL, 0x4abdaf101564f98eULL,
    0xbb764c4ca7a4440fULL, 0x9d6d1ad41abe37f1ULL, 0xea53df5fd18d5513ULL, 0x84c86189216dc5edULL,
    0x92746b9be2f8552cULL, 0x32fd3cf5b4e49bb4ULL, 0xb7118682dbb66a77ULL, 0x3fbc8c33221dc2a1ULL,
    0xe4d5e82392a40515ULL, 0x0fabaf3feaa5334aULL, 0x8f05b1163ba6832dULL, 0x29cb4d87f2a7400eULL,
    0xb2c71d5bca9023f8ULL, 0x743e20e9ef511012ULL, 0xdf78e4b2bd342cf6ULL, 0x914da9246b255416ULL,
    0x8bab8eefb6409c1aULL, 0x1ad089b6c2f7548eULL, 0xae9672aba3d0c320ULL, 0xa184ac2473b529b1ULL,
    0xda3c0f568cc4f3e8ULL, 0xc9e5d72d90a2741eULL, 0x8865899617fb1871ULL, 0x7e2fa67c7a658892ULL,
    0xaa7eebfb9df9de8dULL, 0xddbb901b98feeab7ULL, 0xd51ea6fa85785631ULL, 0x552a74227f3ea565ULL,
    0x8533285c936b35deULL, 0xd53a88958f87275fULL, 0xa67ff273b8460356ULL, 0x8a892abaf368f137ULL,
    0xd01fef10a657842cULL, 0x2d2b7569b0432d85ULL, 0x8213f56a67f6b29bULL, 0x9c3b29620e29fc73ULL,
    0xa298f2c501f45f42ULL, 0x8349f3ba91b47b8fULL, 0xcb3f2f7642717713ULL, 0x241c70a936219a73ULL,
    0xfe0efb53d30dd4d7ULL, 0xed238cd383aa0110ULL, 0x9ec95d1463e8a506ULL, 0xf4363804324a40aaULL,
    0xc67bb4597ce2ce48ULL, 0xb143c6053edcd0d5ULL, 0xf81aa16fdc1b81daULL, 0xdd94b7868e94050aULL,
    0x9b10a4e5e9913128ULL, 0xca7cf2b4191c8326ULL, 0xc1d4ce1f63f57d72ULL, 0xfd1c2f611f63a3f0ULL,
    0xf24a01a73cf2dccfULL, 0xbc633b39673c8cecULL, 0x976e41088617ca01ULL, 0xd5be0503e085d813ULL,
    0xbd49d14aa79dbc82ULL, 0x4b2d8644d8a74e18ULL, 0xec9c459d51852ba2ULL, 0xddf8e7d60ed1219eULL,
    0x93e1ab8252f33b45ULL, 0xcabb90e5c942b503ULL, 0xb8da1662e7b00a17ULL, 0x3d6a751f3b936243ULL,
    0xe7109bfba19c0c9dULL, 0x0cc512670a783ad4ULL, 0x906a617d450187e2ULL, 0x27fb2b80668b24c5ULL,
    0xb484f9dc9641e9daULL, 0xb1f9f660802dedf6ULL, 0xe1a63853bbd26451ULL, 0x5e7873f8a0396973ULL,
    0x8d07e33455637eb2ULL, 0xdb0b487b6423e1e8ULL, 0xb049dc016abc5e5fULL, 0x91ce1a9a3d2cda62ULL,
    0xdc5c5301c56b75f7ULL, 0x7641a140cc7810fbULL, 0x89b9b3e11b6329baULL, 0xa9e904c87fcb0a9dULL,
    0xac2820d9623bf429ULL, 0x546345fa9fbdcd44ULL, 0xd732290fbacaf133ULL, 0xa97c177947ad4095ULL,
    0x867f59a9d4bed6c0ULL, 0x49ed8eabcccc485dULL, 0xa81f301449ee8c70ULL, 0x5c68f256bfff5a74ULL,
    0xd226fc195c6a2f8cULL, 0x73832eec6fff3111ULL, 0x83585d8fd9c25db7ULL, 0xc831fd53c5ff7eabULL,
    0xa42e74f3d032f525ULL, 0xba3e7ca8b77f5e55ULL, 0xcd3a1230c43fb26fULL, 0x28ce1bd2e55f35ebULL,
    0x80444b5e7aa7cf85ULL, 0x7980d163cf5b81b3ULL, 0xa0555e361951c366ULL, 0xd7e105bcc332621fULL,
    0xc86ab5c39fa63440ULL, 0x8dd9472bf3fefaa7ULL, 0xfa856334878fc150ULL, 0xb14f98f6f0feb951ULL,
    0x9c935e00d4b9d8d2ULL, 0x6ed1bf9a569f33d3ULL, 0xc3b8358109e84f07ULL, 0x0a862f80ec4700c8ULL,
    0xf4a642e14c6262c8ULL, 0xcd27bb612758c0faULL, 0x98e7e9cccfbd7dbdULL, 0x8038d51cb897789cULL,
    0xbf21e44003acdd2cULL, 0xe0470a63e6bd56c3ULL, 0xeeea5d5004981478ULL, 0x1858ccfce06cac74ULL,
    0x95527a5202df0ccbULL, 0x0f37801e0c43ebc8ULL, 0xbaa718e68396cffdULL, 0xd30560258f54e6baULL,
    0xe950df20247c83fdULL, 0x47c6b82ef32a2069ULL, 0x91d28b7416cdd27eULL, 0x4cdc331d57fa5441ULL,
    0xb6472e511c81471dULL, 0xe0133fe4adf8e952ULL, 0xe3d8f9e563a198e5ULL, 0x58180fddd97723a6ULL,
    0x8e679c2f5e44ff8fULL, 0x570f09eaa7ea7648ULL,
};

// Eisel-Lemire: correctly rounded (+/-) w * 10^q for an exact decimal mantissa w != 0.
// Returns false (caller falls back to strtod) only for subnormal results.
HYPERJSON_INLINE bool eisel_lemire(uint64_t w, int64_t q, bool neg, double& out) noexcept {
    if (q < -342) { out = neg ? -0.0 : 0.0; return true; }
    if (q > 308) { out = neg ? -HUGE_VAL : HUGE_VAL; return true; }
    const int lz = static_cast<int>(clz64(w));
    w <<= lz;
    const size_t idx = 2 * static_cast<size_t>(q + 342);
    uint64_t hi;
    uint64_t lo = mul64(w, POW5_128[idx], hi);
    if ((hi & 0x1FF) == 0x1FF) {  // not enough bits yet: refine with the low half of 5^q
        uint64_t hi2;
        (void)mul64(w, POW5_128[idx + 1], hi2);
        lo += hi2;
        if (hi2 > lo) ++hi;
    }
    const int upperbit = static_cast<int>(hi >> 63);
    const int shift = upperbit + 9;
    uint64_t mant = hi >> shift;
    int64_t power2 = (((152170 + 65536) * q) >> 16) + 63 + upperbit - lz + 1023;
    if (power2 <= 0) return false;
    if (lo <= 1 && q >= -4 && q <= 23 && (mant & 3) == 1 && (mant << shift) == hi) mant &= ~1ULL;  // ties-to-even
    mant += mant & 1;
    mant >>= 1;
    if (mant >= (2ULL << 52)) { mant = 1ULL << 52; ++power2; }
    mant &= ~(1ULL << 52);
    if (power2 >= 0x7FF) { out = neg ? -HUGE_VAL : HUGE_VAL; return true; }
    uint64_t bits = mant | (static_cast<uint64_t>(power2) << 52) | (static_cast<uint64_t>(neg) << 63);
    std::memcpy(&out, &bits, 8);
    return true;
}

HYPERJSON_INLINE bool is_digit(char c) noexcept { return static_cast<uint8_t>(c - '0') <= 9; }

// Number of leading '0'..'9' bytes in an 8-byte chunk (0..8). Exact up to the first
// non-digit byte (digits neither borrow nor carry), which is all it reports.
HYPERJSON_INLINE unsigned leading_digits(uint64_t chunk) noexcept {
    const uint64_t nondigit = ((chunk + 0x4646464646464646ULL) | (chunk - 0x3030303030303030ULL)) &
                              0x8080808080808080ULL;
    return nondigit ? ctz64(nondigit) >> 3 : 8;
}

// Value of the first n (1..8) digit bytes of chunk.
HYPERJSON_INLINE uint64_t chunk_value(uint64_t chunk, unsigned n) noexcept {
    if (n < 8) {  // left-align the n digits, fill the low bytes with '0'
        const unsigned s = (8 - n) * 8;
        chunk = (chunk << s) | (0x3030303030303030ULL >> (64 - s));
    }
    return parse_8_digits_swar(chunk);
}

// True for the bytes that may follow a JSON number: , } ] and the 4 whitespace bytes.
// One table load instead of a 7-way compare chain on every number.
HYPERJSON_INLINE bool ends_number(char c) noexcept {
    static constexpr struct T {
        bool v[256] = {};
        constexpr T() { v[','] = v['}'] = v[']'] = v[' '] = v['\n'] = v['\r'] = v['\t'] = true; }
    } table{};
    return table.v[static_cast<uint8_t>(c)];
}

// w = w * 10^n + (the n digits at p), advancing p past every digit. Reads 16 bytes per
// step and counts both halves independently, so up to 16 digits cost one dependent step.
// Needs readable bytes past the digit run (padding).
inline constexpr uint64_t POW10_U64[9] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000};

HYPERJSON_INLINE void accumulate_digits_swar(const char*& p, uint64_t& w) noexcept {
    constexpr const uint64_t (&POW10)[9] = POW10_U64;
    while (true) {
        const uint64_t c1 = load_le64(p), c2 = load_le64(p + 8);
        const unsigned n1 = leading_digits(c1);
        if (n1 < 8) {
            if (n1) { w = w * POW10[n1] + chunk_value(c1, n1); p += n1; }
            return;
        }
        const unsigned n2 = leading_digits(c2);
        w = w * POW10[8] + parse_8_digits_swar(c1);
        if (n2) w = w * POW10[n2] + chunk_value(c2, n2);
        p += 8 + n2;
        if (n2 < 8) return;
    }
}

// Strict RFC 8259 number -> correctly rounded double. Handles any digit count; used
// directly for numbers with >19 significant digits (parse_double_fast handles the rest).
inline Error parse_double_long(const char* p, double& out) noexcept {
    static constexpr double pow10_pos[23] = {
        1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
        1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
    };
    const char* start = p;
    const bool neg = (*p == '-');
    if (neg) ++p;
    if (HYPERJSON_UNLIKELY(!is_digit(*p))) return Error::TypeMismatch;
    if (HYPERJSON_UNLIKELY(*p == '0' && is_digit(p[1]))) return Error::InvalidSyntax;

    uint64_t w = 0;        // first 19 significant digits
    int sig = 0;
    int64_t exp10 = 0;
    bool truncated = false;
    for (; is_digit(*p); ++p) {
        if (sig < 19) { w = w * 10 + static_cast<uint64_t>(*p - '0'); sig += (w != 0); }
        else { ++exp10; truncated |= (*p != '0'); }
    }
    if (*p == '.') {
        ++p;
        if (HYPERJSON_UNLIKELY(!is_digit(*p))) return Error::InvalidSyntax;
        for (; is_digit(*p); ++p) {
            if (sig < 19) { w = w * 10 + static_cast<uint64_t>(*p - '0'); sig += (w != 0); --exp10; }
            else truncated |= (*p != '0');
        }
    }
    if (*p == 'e' || *p == 'E') {
        ++p;
        const bool eneg = (*p == '-');
        if (*p == '-' || *p == '+') ++p;
        if (HYPERJSON_UNLIKELY(!is_digit(*p))) return Error::InvalidSyntax;
        int64_t e = 0;
        for (; is_digit(*p); ++p) if (e < 100000) e = e * 10 + (*p - '0');
        exp10 += eneg ? -e : e;
    }
    const char c = *p;
    if (HYPERJSON_UNLIKELY(c != ',' && c != '}' && c != ']' && c != ' ' &&
                           c != '\n' && c != '\r' && c != '\t')) {
        return Error::InvalidSyntax;
    }

    if (w == 0) { out = neg ? -0.0 : 0.0; return Error::Ok; }
    if (HYPERJSON_LIKELY(!truncated)) {
        if (w <= (1ULL << 53) && exp10 >= -22 && exp10 <= 22) {  // Clinger: one exact rounding
            double v = static_cast<double>(w);
            v = exp10 >= 0 ? v * pow10_pos[exp10] : v / pow10_pos[-exp10];
            out = neg ? -v : v;
            return Error::Ok;
        }
        if (HYPERJSON_LIKELY(eisel_lemire(w, exp10, neg, out))) {
            return std::isinf(out) ? Error::NumberOverflow : Error::Ok;
        }
    } else {
        // >19 significant digits: the true value lies in [w, w+1) * 10^exp10.
        double a, b;
        if (eisel_lemire(w, exp10, neg, a) && eisel_lemire(w + 1, exp10, neg, b) && a == b) {
            out = a;
            return std::isinf(out) ? Error::NumberOverflow : Error::Ok;
        }
    }
    // Rare: subnormals, ambiguous truncation. ponytail: strtod is locale-dependent;
    // switch to std::from_chars once macOS < 26 support can be dropped.
    char* endp = nullptr;
    out = std::strtod(start, &endp);
    if (HYPERJSON_UNLIKELY(endp != p)) return Error::InvalidSyntax;
    return std::isinf(out) ? Error::NumberOverflow : Error::Ok;
}

// Exponent "e[+-]d{1,3}" at t, followed by a number terminator; adds it to exp10. False for
// anything else (more digits, junk), which the general path then decides.
HYPERJSON_INLINE bool parse_exponent_short(const char* t, int64_t& exp10) noexcept {
    if (*t != 'e' && *t != 'E') return false;
    ++t;
    const bool eneg = (*t == '-');
    t += (*t == '-' || *t == '+');
    const uint64_t c = load_le64(t);  // up to 3 digits at once: no per-digit branches
    const unsigned n = leading_digits(c);
    if (n == 0 || n > 3 || !ends_number(t[n])) return false;
    const int64_t ex = static_cast<int64_t>(chunk_value(c, n));
    exp10 += eneg ? -ex : ex;
    return true;
}

#if HYPERJSON_HAS_NEON
// Fast path for the common decimal form int.frac (<= 19 significant digits, no exponent):
// two fixed 16-byte loads, the '.' found by one compare, a table lookup that drops the
// '.' and right-aligns the digits, then 16 digits -> integer in three multiply/pairwise-add
// steps. Returns false (caller takes the general path) for anything else.
HYPERJSON_INLINE bool parse_decimal_neon(const char* q0, bool neg, double& out) noexcept {
    const uint8x16_t r0 = vld1q_u8(reinterpret_cast<const uint8_t*>(q0));
    const uint8x16_t r1 = vld1q_u8(reinterpret_cast<const uint8_t*>(q0) + 16);
    const uint8x16_t d0 = vsubq_u8(r0, vdupq_n_u8('0')), d1 = vsubq_u8(r1, vdupq_n_u8('0'));
    // 4 bits per byte: set where the byte is not a digit
    const uint64_t m0 = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(vcgtq_u8(d0, vdupq_n_u8(9))), 4)), 0);
    if (HYPERJSON_UNLIKELY(m0 == 0)) return false;               // 16+ integer digits
    const unsigned k1 = ctz64(m0) >> 2;                          // first non-digit: '.', 'e' or 'E'
    const char t1 = q0[k1];
    if (k1 == 0 || (q0[0] == '0' && k1 > 1) || (t1 != '.' && t1 != 'e' && t1 != 'E')) return false;
    unsigned k2 = k1, nfrac = 0;                                 // k2: the first byte after the mantissa
    if (t1 == '.') {
        const uint64_t after = (k1 == 15) ? 0 : (m0 & ~((1ULL << (4 * k1 + 4)) - 1));
        if (after) {
            k2 = ctz64(after) >> 2;
        } else {
            const uint64_t m1 = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(vcgtq_u8(d1, vdupq_n_u8(9))), 4)), 0);
            if (m1 == 0) return false;
            k2 = 16 + (ctz64(m1) >> 2);
        }
        nfrac = k2 - k1 - 1;
        if (nfrac == 0) return false;
    }
    const unsigned n = k1 + nfrac;
    if (n > 19) return false;                                    // too many digits for one 64-bit mantissa
    int64_t exp10 = -static_cast<int64_t>(nfrac);
    if (!ends_number(q0[k2]) && !parse_exponent_short(q0 + k2, exp10)) return false;  // junk or a long exponent

    // Lane i of the output holds digit number (n - 16 + i); lanes before the first digit
    // index out of range and read as 0. Digits at or after the '.' sit one byte later.
    static constexpr uint8_t IOTA[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    const uint8x16_t j = vaddq_u8(vld1q_u8(IOTA), vdupq_n_u8(static_cast<uint8_t>(n - 16)));
    const uint8x16_t src = vqaddq_u8(j, vandq_u8(vcgeq_u8(j, vdupq_n_u8(static_cast<uint8_t>(k1))), vdupq_n_u8(1)));
    uint8x16x2_t tab;
    tab.val[0] = d0;
    tab.val[1] = d1;
    const uint8x16_t dig = vqtbl2q_u8(tab, src);
    static constexpr uint8_t W1[16] = {10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1};
    static constexpr uint16_t W2[8] = {100, 1, 100, 1, 100, 1, 100, 1};
    static constexpr uint32_t W3[4] = {10000, 1, 10000, 1};
    const uint16x8_t p1 = vpaddlq_u8(vmulq_u8(dig, vld1q_u8(W1)));
    const uint32x4_t p2 = vpaddlq_u16(vmulq_u16(p1, vld1q_u16(W2)));
    const uint64x2_t p3 = vpaddlq_u32(vmulq_u32(p2, vld1q_u32(W3)));
    uint64_t w = vgetq_lane_u64(p3, 0) * 100000000ULL + vgetq_lane_u64(p3, 1);
    // 0-3 leading digits above the 16 done in SIMD, without a branch on n (canada-like
    // data mixes 16 and 17 digits, so `if (n > 16)` mispredicts about half the time).
    const unsigned r = n > 16 ? n - 16 : 0;
    uint64_t hi = 0;
    for (unsigned t = 0; t < 3; ++t) {
        const uint64_t dgt = static_cast<uint64_t>(static_cast<uint8_t>(q0[t + (t >= k1)] - '0'));
        hi = (t < r) ? hi * 10 + dgt : hi;
    }
    w += hi * 10000000000000000ULL;
    if (w == 0) { out = neg ? -0.0 : 0.0; return true; }
    return eisel_lemire(w, exp10, neg, out);
}
#endif

// Short decimals, by Clinger's fast path. When a token is n integer digits, '.', f fraction
// digits and no exponent with n + f <= 15, all its digits read as one integer m < 10^15 < 2^53,
// so m and 10^f (f <= 7 here) are exact doubles and IEEE 754 rounds the single division m / 10^f
// correctly: the result is the correctly rounded value of the token, as Eisel-Lemire would give,
// for a division instead of a 128-bit multiply. Needs double arithmetic without extended
// intermediates (FLT_EVAL_METHOD == 0); elsewhere the general paths handle every number.
HYPERJSON_INLINE double clinger(uint64_t m, unsigned f, bool neg) noexcept {
    static constexpr double P10[8] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7};
    const double v = static_cast<double>(m) / P10[f];
    return neg ? -v : v;
}
// 1-7 integer digits (k1 of them, the first 8 bytes in c), '.', 1-7 fraction digits, then a
// number delimiter. false for anything else.
HYPERJSON_INLINE bool short_decimal(const char* p, uint64_t c, unsigned k1, bool neg, double& out) noexcept {
#if !defined(FLT_EVAL_METHOD) || FLT_EVAL_METHOD == 0
    if (k1 >= 8 || p[k1] != '.') return false;
    const uint64_t c2 = load_le64(p + k1 + 1);
    const unsigned f = leading_digits(c2);
    if (f - 1 >= 7 || !ends_number(p[k1 + 1 + f])) return false;
    out = clinger(chunk_value(c, k1) * POW10_U64[f] + chunk_value(c2, f), f, neg);
    return true;
#else
    (void)p; (void)c; (void)k1; (void)neg; (void)out;
    return false;
#endif
}

#if HYPERJSON_HAS_NEON
// The 16 fraction digits of a left-aligned window (digits beyond the first L zeroed), as an
// integer: digit i weighs 10^(15-i).
HYPERJSON_INLINE uint64_t window_value(uint8x16_t d, unsigned L) noexcept {
    static constexpr uint8_t KEEP[32] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
                                         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    static constexpr uint8_t W1[16] = {10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1, 10, 1};
    static constexpr uint16_t W2[8] = {100, 1, 100, 1, 100, 1, 100, 1};
    static constexpr uint32_t W3[4] = {10000, 1, 10000, 1};
    const uint8x16_t dig = vandq_u8(d, vld1q_u8(KEEP + 16 - L));
    const uint16x8_t p1 = vpaddlq_u8(vmulq_u8(dig, vld1q_u8(W1)));
    const uint32x4_t p2 = vpaddlq_u16(vmulq_u16(p1, vld1q_u16(W2)));
    const uint64x2_t p3 = vpaddlq_u32(vmulq_u32(p2, vld1q_u32(W3)));
    return vgetq_lane_u64(p3, 0) * 100000000ULL + vgetq_lane_u64(p3, 1);
}

// int.frac with 1..3 integer digits and 1..15 fraction digits (the common coordinate /
// price form). The fraction is read left-aligned in one fixed 16-byte window, so with
// W = int * 10^16 + window the number is exactly W * 10^-16 (W < 10^19 fits 64 bits): no
// per-number shuffle, no digit-count branch, and Eisel-Lemire runs with a constant
// exponent. c = the 8 bytes at p, k1 = its leading digit count. Anything else, including a
// number with an exponent, returns false (the caller tries the other forms).
HYPERJSON_INLINE bool parse_decimal_window(const char* p, uint64_t c, unsigned k1, bool neg, double& out) noexcept {
    if (k1 > 3 || p[k1] != '.') return false;
    const uint8_t* f = reinterpret_cast<const uint8_t*>(p) + k1 + 1;
    const uint8x16_t d = vsubq_u8(vld1q_u8(f), vdupq_n_u8('0'));
    const uint64_t nd = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(vcgtq_u8(d, vdupq_n_u8(9))), 4)), 0);
    if (HYPERJSON_UNLIKELY(nd == 0)) return false;  // 16+ fraction digits
    const unsigned L = ctz64(nd) >> 2;
    if (HYPERJSON_UNLIKELY(L == 0 || !ends_number(static_cast<char>(f[L])))) return false;
#if !defined(FLT_EVAL_METHOD) || FLT_EVAL_METHOD == 0
    if (L <= 7) {  // at most 3 + 7 digits: exact by Clinger (see short_decimal)
        out = clinger(chunk_value(c, k1) * POW10_U64[L] + chunk_value(load_le64(f), L), L, neg);
        return true;
    }
#endif
    const uint64_t W = chunk_value(c, k1) * 10000000000000000ULL + window_value(d, L);
    if (W == 0) { out = neg ? -0.0 : 0.0; return true; }
    return eisel_lemire(W, -16, neg, out);
}
#endif

// An integer token of 8 or more leading digits (c = the first 8 bytes, all digits): true
// and the exact magnitude if the whole token is digits, at most 20 of them, and fits uint64.
HYPERJSON_INLINE bool integer_magnitude(const char* p, uint64_t c, uint64_t& mag) noexcept {
    const uint64_t c2 = load_le64(p + 8);
    const unsigned k2 = leading_digits(c2);
    mag = parse_8_digits_swar(c);
    if (k2 != 0) mag = mag * POW10_U64[k2] + chunk_value(c2, k2);  // up to 16 digits: < 10^16
    const char* q = p + 8 + k2;
    if (HYPERJSON_UNLIKELY(k2 == 8)) {  // 17th digit onwards: overflow-checked
        for (; is_digit(*q); ++q) {
            const uint64_t dg = static_cast<uint64_t>(*q - '0');
            if (mag > (UINT64_MAX - dg) / 10) return false;  // beyond uint64
            mag = mag * 10 + dg;
        }
    }
    return ends_number(*q);
}

// Everything after the integer fast paths: the fixed-window and 16-byte decimal forms, then
// the general digit loop. start = the token (with its sign), p = the first digit, c = the 8
// bytes at p, k1 = how many of them are leading digits.
HYPERJSON_INLINE Error parse_double_rest(const char* start, const char* p, bool neg, uint64_t c, unsigned k1, double& out) noexcept {
#if HYPERJSON_HAS_NEON
    if (parse_decimal_window(p, c, k1, neg, out)) return Error::Ok;  // < 1000: cannot overflow
    if (short_decimal(p, c, k1, neg, out)) return Error::Ok;         // 4 to 7 integer digits
    if (parse_decimal_neon(p, neg, out)) return std::isinf(out) ? Error::NumberOverflow : Error::Ok;
#else
    if (short_decimal(p, c, k1, neg, out)) return Error::Ok;
#endif
    const char* const int_start = p;

    uint64_t w = 0;  // may wrap when >19 digits; that case is re-parsed by parse_double_long
    accumulate_digits_swar(p, w);
    int64_t ndig = p - int_start;
    int64_t exp10 = 0;
    if (*p == '.') {
        const char* const frac_start = ++p;
        accumulate_digits_swar(p, w);
        if (HYPERJSON_UNLIKELY(p == frac_start)) return Error::InvalidSyntax;
        exp10 = frac_start - p;
        ndig += p - frac_start;
    }
    if (*p == 'e' || *p == 'E') {
        ++p;
        const bool eneg = (*p == '-');
        if (*p == '-' || *p == '+') ++p;
        if (HYPERJSON_UNLIKELY(!is_digit(*p))) return Error::InvalidSyntax;
        int64_t e = 0;
        for (; is_digit(*p); ++p) if (e < 100000) e = e * 10 + (*p - '0');
        exp10 += eneg ? -e : e;
    }
    if (HYPERJSON_UNLIKELY(!ends_number(*p))) return Error::InvalidSyntax;
    if (HYPERJSON_UNLIKELY(ndig > 19)) {
        for (const char* z = int_start; *z == '0' || *z == '.'; ++z) ndig -= (*z == '0');  // leading zeros
        if (ndig > 19) return parse_double_long(start, out);
    }
    if (w == 0) { out = neg ? -0.0 : 0.0; return Error::Ok; }
    // Eisel-Lemire for every exact mantissa: no data-dependent Clinger branch to mispredict.
    if (HYPERJSON_LIKELY(eisel_lemire(w, exp10, neg, out))) {
        return std::isinf(out) ? Error::NumberOverflow : Error::Ok;
    }
    return parse_double_long(start, out);  // subnormal
}

// Strict RFC 8259 number -> correctly rounded double. Fraction digits are read 8 at a
// time (SWAR); needs 32 readable bytes from the start of the number (PaddedBuffer guarantees far more).
HYPERJSON_INLINE Error parse_double_fast(const char* p, double& out) noexcept {
    const char* const start = p;
    const bool neg = (*p == '-');
    if (neg) ++p;
    if (HYPERJSON_UNLIKELY(!is_digit(*p))) return Error::TypeMismatch;
    if (HYPERJSON_UNLIKELY(*p == '0' && is_digit(p[1]))) return Error::InvalidSyntax;
    const uint64_t c = load_le64(p);
    const unsigned k1 = leading_digits(c);
    if (k1 < 8) {
        if (ends_number(p[k1])) {  // integer of 1..7 digits: exact
            const double v = static_cast<double>(chunk_value(c, k1));
            out = neg ? -v : v;
            return Error::Ok;
        }
    } else {
        uint64_t mag;
        if (integer_magnitude(p, c, mag)) {  // an integer of up to 20 digits: one correctly rounded conversion
            out = neg ? -static_cast<double>(mag) : static_cast<double>(mag);
            return Error::Ok;
        }
    }
    return parse_double_rest(start, p, neg, c, k1, out);
}

// A parsed JSON number: an exact 64-bit integer when the token is an integer that fits,
// otherwise the correctly rounded double.
enum class NumKind : uint8_t { Int64, UInt64, Double };
struct Number {
    NumKind kind = NumKind::Double;
    union {
        int64_t i;
        uint64_t u;
        double d;
    };
    Number() : d(0) {}
};

// Strict RFC 8259 number. Integer tokens (no '.', no exponent) up to 20 digits are exact:
// Int64 if they fit int64, UInt64 if they only fit uint64; "-0" and everything else is a
// Double. Needs 32 readable bytes from the start of the token, like parse_double_fast.
HYPERJSON_INLINE Error parse_number(const char* p, Number& out) noexcept {
    const char* const start = p;
    const bool neg = (*p == '-');
    if (neg) ++p;
    if (HYPERJSON_UNLIKELY(!is_digit(*p))) return Error::TypeMismatch;
    if (HYPERJSON_UNLIKELY(*p == '0' && is_digit(p[1]))) return Error::InvalidSyntax;
    const uint64_t c = load_le64(p);
    const unsigned k1 = leading_digits(c);
    uint64_t mag;
    if (k1 < 8) {
        if (HYPERJSON_UNLIKELY(!ends_number(p[k1]))) goto as_double;  // fraction, exponent or junk
        mag = chunk_value(c, k1);
    } else {
        if (HYPERJSON_UNLIKELY(!integer_magnitude(p, c, mag))) goto as_double;  // fraction, exponent, junk or beyond uint64
    }
    if (!neg) {
        if (mag <= static_cast<uint64_t>(INT64_MAX)) { out.kind = NumKind::Int64; out.i = static_cast<int64_t>(mag); }
        else { out.kind = NumKind::UInt64; out.u = mag; }
        return Error::Ok;
    }
    if (mag == 0) { out.kind = NumKind::Double; out.d = -0.0; return Error::Ok; }
    if (mag <= (1ULL << 63)) { out.kind = NumKind::Int64; out.i = static_cast<int64_t>(0 - mag); return Error::Ok; }
as_double:
    out.kind = NumKind::Double;
    return parse_double_rest(start, p, neg, c, k1, out.d);
}

// Open ('{' '[') and close ('}' ']') bracket bits among the structural bits m of the 64
// bytes at p. `full`: all 64 bytes are readable; otherwise only the bits of m are visited.
HYPERJSON_INLINE void bracket_bits(const char* p, bool full, uint64_t m, uint64_t& open, uint64_t& close) noexcept {
    if (HYPERJSON_LIKELY(full)) {
        const auto b = Isa::load(reinterpret_cast<const uint8_t*>(p));
        open = Isa::eq_or20(b, '{') & m;  // '[' | 0x20 == '{', ']' | 0x20 == '}'
        close = Isa::eq_or20(b, '}') & m;
        return;
    }
    open = close = 0;
    for (uint64_t b = m; b; b &= b - 1) {
        const char ch = static_cast<char>(p[ctz64(b)] | 0x20);
        if (ch == '{') open |= b & (0 - b);
        else if (ch == '}') close |= b & (0 - b);
    }
}

HYPERJSON_INLINE const char* skip_ws(const char* p) noexcept {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    return p;
}

// Index builder: bit i of out[w] marks the token starts among bytes 64w .. 64w+63.
// Never reads past len (the last block goes through a space-padded stack copy).
template <class I>
Error scan_generic(const uint8_t* data, size_t len, uint64_t* out, bool validate_utf8) noexcept {
    Stage1<I> st;
    alignas(64) uint8_t tail[64];
    size_t w = 0;
    for (size_t idx = 0; idx < len; idx += 64, ++w) {
        const uint8_t* p = data + idx;
        if (len - idx < 64) {
            std::memset(tail, ' ', 64);
            std::memcpy(tail, p, len - idx);
            p = tail;
        }
        uint64_t structural, closeq, escaped, bs;
        st.block(p, validate_utf8, structural, closeq, escaped, bs);
        out[w] = structural;
    }
    out[w] = 0;
    out[w + 1] = 0;
    if (HYPERJSON_UNLIKELY(st.prev_in_string != 0)) return Error::UnclosedString;
    if (HYPERJSON_UNLIKELY(st.ctrl_err != 0)) return Error::UnescapedControlChar;
    if (HYPERJSON_UNLIKELY(validate_utf8 && !utf8_final_ok<I>(st.utf8, data, len))) return Error::InvalidUtf8;
    return Error::Ok;
}

// Single-pass key extraction, no index: tracks strings and escapes per 64-byte block,
// validates UTF-8, and checks the key only at opening quotes whose next byte matches its
// first byte. fn(const char* value) is called for every `"key" : value`.
template <class I, typename Fn>
Error fused_generic(const uint8_t* data, size_t len, std::string_view key, Fn&& fn, bool validate_utf8) noexcept {
    const size_t klen = key.size();
    const char* const kdata = key.data();
    const char* const d = reinterpret_cast<const char*>(data);
    const uint8_t k0 = static_cast<uint8_t>(kdata[0]);
    uint64_t prev_escaped = 0, prev_in_string = 0;
    typename I::Utf8 utf8;
    alignas(64) uint8_t tail[64];

    for (size_t idx = 0; idx < len; idx += 64) {
        const uint8_t* p = data + idx;
        if (len - idx < 64) {
            std::memset(tail, ' ', 64);
            std::memcpy(tail, p, len - idx);
            p = tail;
        }
        const auto b = I::load(p);
        if (validate_utf8) utf8.block(p, I::is_ascii(b));
        uint64_t q = I::eq(b, '"');
        const uint64_t bs = I::eq(b, '\\');
        const uint64_t k0m = I::eq(b, k0);
        if (HYPERJSON_UNLIKELY((bs | prev_escaped) != 0)) q &= ~compute_escaped_mask_branchless(bs, prev_escaped);
        const uint64_t s = I::prefix_xor(q) ^ prev_in_string;
        prev_in_string = static_cast<uint64_t>(static_cast<int64_t>(s) >> 63);

        // Opening quotes whose next byte is the key's first byte (bit 63's next byte is in
        // the next block, so it stays a candidate). Most blocks end up with none.
        const uint64_t open = q & s;
        for (uint64_t cand = open & ((k0m >> 1) | (1ULL << 63)); cand; cand &= cand - 1) {
            const size_t pos = idx + ctz64(cand);
            if (d[pos + 1] == kdata[0] && pos + klen + 2 < len && d[pos + 1 + klen] == '"' &&
                std::memcmp(d + pos + 1, kdata, klen) == 0) {
                const char* after = skip_ws(d + pos + klen + 2);
                if (*after == ':') fn(skip_ws(after + 1));
            }
        }
    }
    if (HYPERJSON_UNLIKELY(prev_in_string != 0)) return Error::UnclosedString;
    if (HYPERJSON_UNLIKELY(validate_utf8 && !utf8_final_ok<I>(utf8, data, len))) return Error::InvalidUtf8;
    return Error::Ok;
}

} // namespace detail

// Runtime limits and switches for the parsers.
struct Options {
    bool validate_utf8 = true;  // false: skip UTF-8 validation (the grammar is still checked)
    size_t max_depth = 1024;    // containers nested deeper than this fail with NestingTooDeep
    // Lenient input, as in yyjson's read flags. Strict parsing pays nothing for them.
    bool allow_comments = false;          // /* ... */ and // ... wherever whitespace may be
    bool allow_trailing_commas = false;   // [1,2,] and {"a":1,}
    bool allow_nan_inf = false;           // NaN, Infinity, -Infinity, inf, nan in any case (not +); a number beyond double range is infinity
    bool allow_invalid_unicode = false;   // invalid UTF-8 and raw control characters inside strings (a lone \ud800 escape is still an error)
    bool single_pass = true;              // Document: false never tries the single-pass tree builder (it reads compact, short-token JSON faster); same result either way
};

/**
 * Compact Bitmask Index (Stage 1 output):
 * Stores ONLY 1 bit per input byte (12.5% of input size) — zero uint32_t materialization!
 */
struct BitmaskIndex {
    std::vector<uint64_t> struct_masks;
    const char* data = nullptr;
    size_t len = 0;
    size_t num_words = 0;

    void reserve_for(size_t input_bytes) {
        size_t words = (input_bytes + 63) / 64 + 4;
        if (struct_masks.size() < words) {
            struct_masks.resize(words);
        }
    }
};

/**
 * High-speed AVX-512 (256-byte superblock) + Portable Fallback Parser Engine.
 */
class Parser {
public:
    BitmaskIndex index;

    Error scan(const PaddedBuffer& buf, bool validate_utf8 = true) noexcept {
        return scan(buf.data(), buf.size(), validate_utf8);
    }

    Error scan(const char* data, size_t len, bool validate_utf8 = true) noexcept {
        index.data = data;
        index.len = len;
        size_t words = (len + 63) / 64;
        index.num_words = words;
        if (HYPERJSON_UNLIKELY(index.struct_masks.size() < words + 4)) {
            index.struct_masks.resize(words + 4);
        }
        if (HYPERJSON_UNLIKELY(len == 0)) return Error::UnexpectedEnd;

#if HYPERJSON_ISA_AVX512 && HYPERJSON_VPCLMUL
        if (validate_utf8) {
            return scan_avx512<true>(reinterpret_cast<const uint8_t*>(data), len);
        } else {
            return scan_avx512<false>(reinterpret_cast<const uint8_t*>(data), len);
        }
#else
        return detail::scan_generic<detail::Isa>(reinterpret_cast<const uint8_t*>(data), len, index.struct_masks.data(),
                                                 validate_utf8);
#endif
    }

    /**
     * Zero-Tape Single-Pass Fused Field Extractor:
     * Streams 256 bytes/iter via AVX-512 + VPCLMULQDQ, tracks exact JSON string/escape
     * boundaries, validates UTF-8 per-block, and invokes `fn(const char* value_ptr)`
     * for every matching `"key": <value>` occurrence WITHOUT writing any index to RAM!
     */
    template <typename Fn>
    Error fused_for_each_field(const PaddedBuffer& buf, std::string_view key, Fn&& fn, bool validate_utf8 = true) noexcept {
        return fused_for_each_field(buf.data(), buf.size(), key, std::forward<Fn>(fn), validate_utf8);
    }

    // Any memory: in place when the bytes after the document are readable, else on a copy.
    template <typename Fn>
    Error fused_for_each_field(std::string_view json, std::string_view key, Fn&& fn, bool validate_utf8 = true) noexcept {
        detail::InputGuard in(json.data(), json.size());
        return fused_for_each_field(in.data(), json.size(), key, std::forward<Fn>(fn), validate_utf8);
    }

    template <typename Fn>
    Error fused_for_each_field(const char* data, size_t len, std::string_view key, Fn&& fn, bool validate_utf8 = true) noexcept {
        if (len == 0 || key.empty()) return Error::UnexpectedEnd;
        return detail::fused_generic<detail::Isa>(reinterpret_cast<const uint8_t*>(data), len, key, std::forward<Fn>(fn),
                                                  validate_utf8);
    }

    /**
     * Single-pass validating SAX parser: Stage 1 and the RFC 8259 grammar automaton fused,
     * so no index is written. Calls on the visitor (all must exist):
     *   on_object_begin(), on_object_end(), on_array_begin(), on_array_end(),
     *   on_key(std::string_view raw), on_string(std::string_view raw),
     *   on_number(double value, const char* raw), on_bool(bool), on_null().
     * Strings are passed raw (escapes not decoded, but validated).
     */
    template <typename V>
    Error parse_sax(const PaddedBuffer& buf, V& vis, bool validate_utf8 = true) noexcept;
    template <typename V>
    Error parse_sax(const PaddedBuffer& buf, V& vis, const Options& opt) noexcept;

    /**
     * Hardware-accelerated JSON minifier using AVX-512 VBMI2 `_mm512_maskz_compress_epi8`.
     */
    Error minify(const char* src, size_t len, char* dst, size_t& out_len) noexcept {
#if HYPERJSON_ISA_AVX512 && HYPERJSON_VPCLMUL && HYPERJSON_HAS_VBMI2
        return minify_avx512_vbmi2(reinterpret_cast<const uint8_t*>(src), len,
                                   reinterpret_cast<uint8_t*>(dst), out_len);
#else
        return minify_scalar(reinterpret_cast<const uint8_t*>(src), len,
                             reinterpret_cast<uint8_t*>(dst), out_len);
#endif
    }

private:
    // Nibble classification LUTs (vpshufb / vqtbl1q), 16 bytes repeated per 128-bit lane:
    // (lo[c & 0xF] & hi[c >> 4]) & 0x07 -> operator, & 0x18 -> whitespace.
    alignas(64) static constexpr uint8_t LO_LUT_BYTES[64] = {
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00,
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00,
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00,
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x12, 0x04, 0x01, 0x14, 0x00, 0x00
    };
    alignas(64) static constexpr uint8_t HI_LUT_BYTES[64] = {
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x10, 0x00, 0x09, 0x02, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };

#if HYPERJSON_ISA_AVX512 && HYPERJSON_VPCLMUL
    // 128-byte ASCII classification LUT for AVX-512 VBMI `vpermi2b`:
    //   0x01: Operator (',' ':' '[' ']' '{' '}')
    //   0x02: Whitespace (' ' '\t' '\n' '\r')
    //   0x04: Quote ('"')
    //   0x08: Backslash ('\\')
    //   0x10: Control char (0x00..0x1F)
    alignas(64) static constexpr uint8_t ASCII_LUT_LO[64] = {
        0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10, 0x10,0x12,0x12,0x10,0x10,0x12,0x10,0x10, // 0x00..0x0F (\t,\n,\r)
        0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10, 0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10, // 0x10..0x1F
        0x02,0x00,0x04,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00, // 0x20..0x2F (' ', '"', ',')
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00  // 0x30..0x3F (':')
    };
    alignas(64) static constexpr uint8_t ASCII_LUT_HI[64] = {
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, // 0x40..0x4F
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x01,0x08,0x01,0x00,0x00, // 0x50..0x5F ('[', '\\', ']')
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, // 0x60..0x6F
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x01,0x00,0x01,0x00,0x00  // 0x70..0x7F ('{', '}')
    };

    template <bool ValidateUtf8>
    Error scan_avx512(const uint8_t* data, size_t len) noexcept {
        const __m512i all_ones = _mm512_set1_epi64(-1LL);
#if HYPERJSON_HAS_VBMI
        const __m512i lut_lo   = _mm512_load_si512(ASCII_LUT_LO);
        const __m512i lut_hi   = _mm512_load_si512(ASCII_LUT_HI);
        const __m512i b_op     = _mm512_set1_epi8(0x01);
        const __m512i b_ws     = _mm512_set1_epi8(0x02);
        const __m512i b_quote  = _mm512_set1_epi8(0x04);
        const __m512i b_bs     = _mm512_set1_epi8(0x08);
        const __m512i b_ctrl   = _mm512_set1_epi8(0x10);
#else
        const __m512i lo_lut   = _mm512_load_si512(LO_LUT_BYTES);
        const __m512i hi_lut   = _mm512_load_si512(HI_LUT_BYTES);
        const __m512i mask_0f  = _mm512_set1_epi8(0x0F);
        const __m512i op_bits  = _mm512_set1_epi8(0x07);
        const __m512i ws_bits  = _mm512_set1_epi8(0x18);
        const __m512i v_quote  = _mm512_set1_epi8('"');
        const __m512i v_bs     = _mm512_set1_epi8('\\');
        const __m512i v_ctrl   = _mm512_set1_epi8(0x20);
#endif

        uint64_t* out = index.struct_masks.data();
        uint64_t prev_escaped = 0;
        uint64_t prev_in_string = 0;
        uint64_t prev_non_scalar = 1;
        uint64_t ctrl_err = 0;
        detail::Avx512Utf8Validator utf8;

        size_t idx = 0;
        size_t w = 0;

        for (; idx + 256 <= len; idx += 256, w += 4) {
            __m512i v0 = _mm512_loadu_si512(data + idx);
            __m512i v1 = _mm512_loadu_si512(data + idx + 64);
            __m512i v2 = _mm512_loadu_si512(data + idx + 128);
            __m512i v3 = _mm512_loadu_si512(data + idx + 192);

            __m512i or_all = _mm512_or_si512(_mm512_or_si512(v0, v1), _mm512_or_si512(v2, v3));
            __mmask64 any_non_ascii = _mm512_movepi8_mask(or_all);

            if constexpr (ValidateUtf8) {
                if (HYPERJSON_LIKELY(any_non_ascii == 0)) {
                    utf8.check_ascii_fast(v3);
                } else {
                    utf8.check_utf8_bytes(v0);
                    utf8.check_utf8_bytes(v1);
                    utf8.check_utf8_bytes(v2);
                    utf8.check_utf8_bytes(v3);
                }
            }

            uint64_t op0, ws0, q0, bs0, ct0;
            uint64_t op1, ws1, q1, bs1, ct1;
            uint64_t op2, ws2, q2, bs2, ct2;
            uint64_t op3, ws3, q3, bs3, ct3;

#if HYPERJSON_HAS_VBMI
            auto extract_masks = [&](__m512i cls, uint64_t& op, uint64_t& ws, uint64_t& q, uint64_t& bs, uint64_t& ct) {
                op = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_op));
                ws = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_ws));
                q  = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_quote));
                bs = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_bs));
                ct = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_ctrl));
            };
            __m512i c0, c1, c2, c3;
            if (HYPERJSON_LIKELY(any_non_ascii == 0)) {
                c0 = _mm512_permutex2var_epi8(lut_lo, v0, lut_hi);
                c1 = _mm512_permutex2var_epi8(lut_lo, v1, lut_hi);
                c2 = _mm512_permutex2var_epi8(lut_lo, v2, lut_hi);
                c3 = _mm512_permutex2var_epi8(lut_lo, v3, lut_hi);
            } else {
                c0 = _mm512_maskz_permutex2var_epi8(~_mm512_movepi8_mask(v0), lut_lo, v0, lut_hi);
                c1 = _mm512_maskz_permutex2var_epi8(~_mm512_movepi8_mask(v1), lut_lo, v1, lut_hi);
                c2 = _mm512_maskz_permutex2var_epi8(~_mm512_movepi8_mask(v2), lut_lo, v2, lut_hi);
                c3 = _mm512_maskz_permutex2var_epi8(~_mm512_movepi8_mask(v3), lut_lo, v3, lut_hi);
            }
            extract_masks(c0, op0, ws0, q0, bs0, ct0);
            extract_masks(c1, op1, ws1, q1, bs1, ct1);
            extract_masks(c2, op2, ws2, q2, bs2, ct2);
            extract_masks(c3, op3, ws3, q3, bs3, ct3);
#else
            auto classify_std = [&](__m512i v, uint64_t& op, uint64_t& ws, uint64_t& q, uint64_t& bs, uint64_t& ct) {
                __m512i v_lo = _mm512_and_si512(v, mask_0f);
                __m512i v_hi = _mm512_and_si512(_mm512_srli_epi16(v, 4), mask_0f);
                __m512i cls  = _mm512_and_si512(_mm512_shuffle_epi8(lo_lut, v_lo),
                                                _mm512_shuffle_epi8(hi_lut, v_hi));
                op = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, op_bits));
                ws = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, ws_bits));
                q  = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_quote));
                bs = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_bs));
                ct = static_cast<uint64_t>(_mm512_cmplt_epu8_mask(v, v_ctrl));
            };
            classify_std(v0, op0, ws0, q0, bs0, ct0);
            classify_std(v1, op1, ws1, q1, bs1, ct1);
            classify_std(v2, op2, ws2, q2, bs2, ct2);
            classify_std(v3, op3, ws3, q3, bs3, ct3);
#endif

            if (HYPERJSON_UNLIKELY((bs0 | bs1 | bs2 | bs3 | prev_escaped) != 0)) {
                q0 &= ~detail::compute_escaped_mask_branchless(bs0, prev_escaped);
                q1 &= ~detail::compute_escaped_mask_branchless(bs1, prev_escaped);
                q2 &= ~detail::compute_escaped_mask_branchless(bs2, prev_escaped);
                q3 &= ~detail::compute_escaped_mask_branchless(bs3, prev_escaped);
            }

            __m512i qvec = _mm512_set_epi64(0, static_cast<int64_t>(q3),
                                            0, static_cast<int64_t>(q2),
                                            0, static_cast<int64_t>(q1),
                                            0, static_cast<int64_t>(q0));
            __m512i svec = _mm512_clmulepi64_epi128(qvec, all_ones, 0x00);

            alignas(64) uint64_t sm[8];
            _mm512_store_si512(sm, svec);

            uint64_t s0 = sm[0] ^ prev_in_string;
            uint64_t s1 = sm[2] ^ static_cast<uint64_t>(static_cast<int64_t>(s0) >> 63);
            uint64_t s2 = sm[4] ^ static_cast<uint64_t>(static_cast<int64_t>(s1) >> 63);
            uint64_t s3 = sm[6] ^ static_cast<uint64_t>(static_cast<int64_t>(s2) >> 63);
            prev_in_string = static_cast<uint64_t>(static_cast<int64_t>(s3) >> 63);

            ctrl_err |= (ct0 & s0) | (ct1 & s1) | (ct2 & s2) | (ct3 & s3);

            auto finalize_word = [&](uint64_t op_m, uint64_t ws_m, uint64_t q, uint64_t s) -> uint64_t {
                uint64_t str_all = s | q;
                uint64_t non_scalar = ws_m | op_m | str_all;
                uint64_t scalar = ~non_scalar;
                uint64_t follows_non_scalar = (non_scalar << 1) | prev_non_scalar;
                prev_non_scalar = non_scalar >> 63;
                return (op_m & ~str_all) | (q & s) | (scalar & follows_non_scalar);
            };

            out[w]     = finalize_word(op0, ws0, q0, s0);
            out[w + 1] = finalize_word(op1, ws1, q1, s1);
            out[w + 2] = finalize_word(op2, ws2, q2, s2);
            out[w + 3] = finalize_word(op3, ws3, q3, s3);
        }

        // Tail 64-byte blocks
        for (; idx < len; idx += 64, ++w) {
            size_t rem = len - idx;
            __m512i v;
            uint64_t valid_mask = ~0ULL;
            if (rem >= 64) {
                v = _mm512_loadu_si512(data + idx);
            } else {
                valid_mask = (1ULL << rem) - 1ULL;
                v = _mm512_mask_loadu_epi8(_mm512_set1_epi8(' '), static_cast<__mmask64>(valid_mask), data + idx);
            }

            __mmask64 non_ascii = _mm512_movepi8_mask(v);
            if constexpr (ValidateUtf8) {
                if (HYPERJSON_LIKELY(non_ascii == 0)) utf8.check_ascii_fast(v);
                else utf8.check_utf8_bytes(v);
            }

            uint64_t op_m, ws_m, q, bs, ct;
#if HYPERJSON_HAS_VBMI
            __m512i cls = _mm512_maskz_permutex2var_epi8(~non_ascii, lut_lo, v, lut_hi);
            op_m = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_op));
            ws_m = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_ws));
            q    = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_quote));
            bs   = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_bs));
            ct   = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_ctrl));
#else
            __m512i v_lo = _mm512_and_si512(v, mask_0f);
            __m512i v_hi = _mm512_and_si512(_mm512_srli_epi16(v, 4), mask_0f);
            __m512i cls  = _mm512_and_si512(_mm512_shuffle_epi8(lo_lut, v_lo),
                                            _mm512_shuffle_epi8(hi_lut, v_hi));
            op_m = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, op_bits));
            ws_m = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, ws_bits));
            q    = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_quote));
            bs   = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_bs));
            ct   = static_cast<uint64_t>(_mm512_cmplt_epu8_mask(v, v_ctrl));
#endif
            q &= ~detail::compute_escaped_mask(bs, prev_escaped);
            uint64_t s = static_cast<uint64_t>(_mm_cvtsi128_si64(
                _mm_clmulepi64_si128(_mm_cvtsi64_si128(static_cast<int64_t>(q)), _mm_set1_epi8(-1), 0x00)));
            s ^= prev_in_string;
            prev_in_string = static_cast<uint64_t>(static_cast<int64_t>(s) >> 63);

            ctrl_err |= (ct & s & valid_mask);

            uint64_t str_all = s | q;
            uint64_t non_scalar = ws_m | op_m | str_all;
            uint64_t scalar = ~non_scalar;
            uint64_t follows_non_scalar = (non_scalar << 1) | prev_non_scalar;
            prev_non_scalar = non_scalar >> 63;

            out[w] = ((op_m & ~str_all) | (q & s) | (scalar & follows_non_scalar)) & valid_mask;
        }

        out[w] = 0;
        out[w + 1] = 0;

        if (HYPERJSON_UNLIKELY(prev_in_string != 0)) return Error::UnclosedString;
        if (HYPERJSON_UNLIKELY(ctrl_err != 0)) return Error::UnescapedControlChar;
        if constexpr (ValidateUtf8) {
            if (HYPERJSON_UNLIKELY(!utf8.is_ok())) return Error::InvalidUtf8;
        }
        return Error::Ok;
    }

#endif

#if HYPERJSON_ISA_AVX512 && HYPERJSON_VPCLMUL && HYPERJSON_HAS_VBMI2
    Error minify_avx512_vbmi2(const uint8_t* src, size_t len, uint8_t* dst, size_t& out_len) noexcept {
        const __m512i all_ones = _mm512_set1_epi64(-1LL);
#if HYPERJSON_HAS_VBMI
        const __m512i lut_lo  = _mm512_load_si512(ASCII_LUT_LO);
        const __m512i lut_hi  = _mm512_load_si512(ASCII_LUT_HI);
        const __m512i b_ws    = _mm512_set1_epi8(0x02);
        const __m512i b_quote = _mm512_set1_epi8(0x04);
        const __m512i b_bs    = _mm512_set1_epi8(0x08);
#else
        const __m512i lo_lut  = _mm512_load_si512(LO_LUT_BYTES);
        const __m512i hi_lut  = _mm512_load_si512(HI_LUT_BYTES);
        const __m512i mask_0f = _mm512_set1_epi8(0x0F);
        const __m512i ws_bits = _mm512_set1_epi8(0x18);
        const __m512i v_quote = _mm512_set1_epi8('"');
        const __m512i v_bs    = _mm512_set1_epi8('\\');
#endif

        uint64_t prev_escaped = 0;
        uint64_t prev_in_string = 0;
        uint8_t* out = dst;
        size_t idx = 0;

        for (; idx + 256 <= len; idx += 256) {
            __m512i v0 = _mm512_loadu_si512(src + idx);
            __m512i v1 = _mm512_loadu_si512(src + idx + 64);
            __m512i v2 = _mm512_loadu_si512(src + idx + 128);
            __m512i v3 = _mm512_loadu_si512(src + idx + 192);

            uint64_t ws0, q0, bs0, ws1, q1, bs1, ws2, q2, bs2, ws3, q3, bs3;
#if HYPERJSON_HAS_VBMI
            __m512i or_all = _mm512_or_si512(_mm512_or_si512(v0, v1), _mm512_or_si512(v2, v3));
            __mmask64 any_non_ascii = _mm512_movepi8_mask(or_all);
            auto cls_min = [&](__m512i v, uint64_t& ws, uint64_t& q, uint64_t& bs) {
                __m512i cls = HYPERJSON_LIKELY(any_non_ascii == 0)
                    ? _mm512_permutex2var_epi8(lut_lo, v, lut_hi)
                    : _mm512_maskz_permutex2var_epi8(~_mm512_movepi8_mask(v), lut_lo, v, lut_hi);
                ws = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_ws));
                q  = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_quote));
                bs = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, b_bs));
            };
            cls_min(v0, ws0, q0, bs0);
            cls_min(v1, ws1, q1, bs1);
            cls_min(v2, ws2, q2, bs2);
            cls_min(v3, ws3, q3, bs3);
#else
            auto cls_min = [&](__m512i v, uint64_t& ws, uint64_t& q, uint64_t& bs) {
                __m512i v_lo = _mm512_and_si512(v, mask_0f);
                __m512i v_hi = _mm512_and_si512(_mm512_srli_epi16(v, 4), mask_0f);
                __m512i cls  = _mm512_and_si512(_mm512_shuffle_epi8(lo_lut, v_lo),
                                                _mm512_shuffle_epi8(hi_lut, v_hi));
                ws = static_cast<uint64_t>(_mm512_test_epi8_mask(cls, ws_bits));
                q  = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_quote));
                bs = static_cast<uint64_t>(_mm512_cmpeq_epi8_mask(v, v_bs));
            };
            cls_min(v0, ws0, q0, bs0);
            cls_min(v1, ws1, q1, bs1);
            cls_min(v2, ws2, q2, bs2);
            cls_min(v3, ws3, q3, bs3);
#endif

            if (HYPERJSON_UNLIKELY((bs0 | bs1 | bs2 | bs3 | prev_escaped) != 0)) {
                q0 &= ~detail::compute_escaped_mask_branchless(bs0, prev_escaped);
                q1 &= ~detail::compute_escaped_mask_branchless(bs1, prev_escaped);
                q2 &= ~detail::compute_escaped_mask_branchless(bs2, prev_escaped);
                q3 &= ~detail::compute_escaped_mask_branchless(bs3, prev_escaped);
            }

            __m512i qvec = _mm512_set_epi64(0, static_cast<int64_t>(q3),
                                            0, static_cast<int64_t>(q2),
                                            0, static_cast<int64_t>(q1),
                                            0, static_cast<int64_t>(q0));
            __m512i svec = _mm512_clmulepi64_epi128(qvec, all_ones, 0x00);

            alignas(64) uint64_t sm[8];
            _mm512_store_si512(sm, svec);

            uint64_t s0 = sm[0] ^ prev_in_string;
            uint64_t s1 = sm[2] ^ static_cast<uint64_t>(static_cast<int64_t>(s0) >> 63);
            uint64_t s2 = sm[4] ^ static_cast<uint64_t>(static_cast<int64_t>(s1) >> 63);
            uint64_t s3 = sm[6] ^ static_cast<uint64_t>(static_cast<int64_t>(s2) >> 63);
            prev_in_string = static_cast<uint64_t>(static_cast<int64_t>(s3) >> 63);

            auto compress_chunk = [&](__m512i v, uint64_t ws, uint64_t s, uint64_t q) {
                uint64_t keep = ~(ws & ~(s | q));
                __m512i packed = _mm512_maskz_compress_epi8(static_cast<__mmask64>(keep), v);
                _mm512_storeu_si512(out, packed);
                out += detail::popcnt64(keep);
            };

            compress_chunk(v0, ws0, s0, q0);
            compress_chunk(v1, ws1, s1, q1);
            compress_chunk(v2, ws2, s2, q2);
            compress_chunk(v3, ws3, s3, q3);
        }

        bool in_str = (prev_in_string != 0);
        bool esc = (prev_escaped != 0);
        for (; idx < len; ++idx) {
            uint8_t c = src[idx];
            if (in_str) {
                *out++ = c;
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') in_str = false;
            } else {
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
                *out++ = c;
                if (c == '"') in_str = true;
            }
        }
        out_len = static_cast<size_t>(out - dst);
        return in_str ? Error::UnclosedString : Error::Ok;
    }
#endif

    Error minify_scalar(const uint8_t* src, size_t len, uint8_t* dst, size_t& out_len) noexcept {
        uint8_t* out = dst;
        bool in_str = false, esc = false;
        for (size_t i = 0; i < len; ++i) {
            uint8_t c = src[i];
            if (in_str) {
                *out++ = c;
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') in_str = false;
            } else {
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
                *out++ = c;
                if (c == '"') in_str = true;
            }
        }
        out_len = static_cast<size_t>(out - dst);
        return in_str ? Error::UnclosedString : Error::Ok;
    }
};

/**
 * Register-Cached Zero-Copy Bitmask Cursor (On-Demand Stage 2)
 */
class Cursor {
public:
    const char* data = nullptr;
    const uint64_t* masks = nullptr;
    size_t num_words = 0;
    size_t len = 0;
    size_t word_idx = 0;
    uint64_t cur_mask = 0;
    size_t cur_pos = 0;
    bool eof = true;

    Cursor() = default;
    explicit Cursor(const BitmaskIndex& idx) noexcept
        : data(idx.data), masks(idx.struct_masks.data()), num_words(idx.num_words), len(idx.len) {
        if (num_words > 0) {
            cur_mask = masks[0];
            eof = false;
            advance();
        }
    }

    HYPERJSON_INLINE bool at_end() const noexcept { return eof; }
    HYPERJSON_INLINE size_t pos() const noexcept { return cur_pos; }
    HYPERJSON_INLINE char peek() const noexcept { return eof ? '\0' : data[cur_pos]; }
    HYPERJSON_INLINE const char* ptr() const noexcept { return data + cur_pos; }

    HYPERJSON_INLINE bool advance() noexcept {
        uint64_t m = cur_mask;
        size_t w = word_idx;
        while (m == 0) {
            ++w;
            if (HYPERJSON_UNLIKELY(w >= num_words)) {
                word_idx = w; cur_mask = 0; eof = true;
                return false;
            }
            m = masks[w];
        }
        uint32_t bit = detail::ctz64(m);
        cur_mask = m & (m - 1);
        word_idx = w;
        cur_pos = (w << 6) + bit;
        return true;
    }

    // Zero-copy raw string (escapes left as-is). The closing quote is found from the index:
    // only whitespace can sit between it and the next structural token, so the cost does
    // not depend on the string's length.
    HYPERJSON_INLINE Error read_raw_string(std::string_view& out) noexcept {
        if (HYPERJSON_UNLIKELY(eof || data[cur_pos] != '"')) return Error::TypeMismatch;
        const char* const start = data + cur_pos + 1;
        // Move to the next token (what advance() does) and use its position as the bound.
        const bool more = advance();
        const char* e = data + (more ? cur_pos : len) - 1;
        while (*e == ' ' || *e == '\n' || *e == '\r' || *e == '\t') --e;
        out = std::string_view(start, static_cast<size_t>(e - start));
        return Error::Ok;
    }

    HYPERJSON_INLINE Error read_u64(uint64_t& out) noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        Error err = detail::parse_u64_fast(data + cur_pos, out);
        if (HYPERJSON_LIKELY(err == Error::Ok)) advance();
        return err;
    }

    HYPERJSON_INLINE Error read_i64(int64_t& out) noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        Error err = detail::parse_i64_fast(data + cur_pos, out);
        if (HYPERJSON_LIKELY(err == Error::Ok)) advance();
        return err;
    }

    HYPERJSON_INLINE Error read_double(double& out) noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        Error err = detail::parse_double_fast(data + cur_pos, out);
        if (HYPERJSON_LIKELY(err == Error::Ok)) advance();
        return err;
    }

    // A literal must be followed by a delimiter: "truex" is not true.
    static HYPERJSON_INLINE bool ends_value(char c) noexcept {
        return c == ',' || c == '}' || c == ']' || c == ' ' || c == '\n' || c == '\r' || c == '\t';
    }

    HYPERJSON_INLINE Error read_bool(bool& out) noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        const char* p = data + cur_pos;
        if (std::memcmp(p, "true", 4) == 0 && ends_value(p[4])) { out = true; advance(); return Error::Ok; }
        if (std::memcmp(p, "false", 5) == 0 && ends_value(p[5])) { out = false; advance(); return Error::Ok; }
        return (*p == 't' || *p == 'f') ? Error::InvalidSyntax : Error::TypeMismatch;
    }

    HYPERJSON_INLINE bool is_null() const noexcept {
        return !eof && std::memcmp(data + cur_pos, "null", 4) == 0 && ends_value(data[cur_pos + 4]);
    }

    HYPERJSON_INLINE Error read_null() noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        if (!is_null()) return data[cur_pos] == 'n' ? Error::InvalidSyntax : Error::TypeMismatch;
        advance();
        return Error::Ok;
    }

    // Finds the bracket that closes `depth` pending levels. m holds the unvisited token bits
    // of word w; on success m/w are left just past the closing bracket. A word with fewer
    // closing brackets than `depth` cannot end the skip, so it is passed over with two
    // popcounts without visiting its tokens (keys, strings, numbers, commas).
    HYPERJSON_INLINE bool skip_nested(uint64_t& m, size_t& w, int depth) const noexcept {
        while (true) {
            while (m == 0) {
                if (HYPERJSON_UNLIKELY(++w >= num_words)) return false;
                m = masks[w];
            }
            uint64_t open, close;
            detail::bracket_bits(data + (w << 6), ((w + 1) << 6) <= len, m, open, close);
            const int nc = static_cast<int>(detail::popcnt64(close));
            if (nc < depth) {
                depth += static_cast<int>(detail::popcnt64(open)) - nc;
                m = 0;
                continue;
            }
            for (uint64_t b = open | close; b; b &= b - 1) {
                const uint64_t bit = b & (0 - b);
                if (open & bit) ++depth;
                else if (--depth == 0) { m &= ~((bit << 1) - 1); return true; }
            }
            m = 0;
        }
    }

    // Skips `depth` pending levels, then moves to the next token.
    HYPERJSON_INLINE Error finish_skip(int depth) noexcept {
        uint64_t m = cur_mask;
        size_t w = word_idx;
        if (HYPERJSON_UNLIKELY(!skip_nested(m, w, depth))) {
            word_idx = w; cur_mask = 0; eof = true;
            return Error::UnexpectedEnd;
        }
        word_idx = w; cur_mask = m;
        advance();
        return Error::Ok;
    }

    HYPERJSON_INLINE Error skip_value() noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        if ((data[cur_pos] | 0x20) != '{') { advance(); return Error::Ok; }  // scalar or string
        return finish_skip(1);
    }

    // Skip to the end of the current object or array (consumes its closing bracket).
    HYPERJSON_INLINE Error skip_rest_of_object() noexcept {
        if (HYPERJSON_UNLIKELY(eof)) return Error::UnexpectedEnd;
        const int c = data[cur_pos] | 0x20;
        if (c == '}') { advance(); return Error::Ok; }  // '}' or ']'
        return finish_skip(c == '{' ? 2 : 1);           // on a nested '{'/'[': close it too
    }

    // Register-cached skip to the end of the current array (consumes closing ']')
    HYPERJSON_INLINE Error skip_rest_of_array() noexcept {
        return skip_rest_of_object();
    }

    // Register-cached find_field: scans object at depth 0, skipping nested objects/arrays at full speed!
    // Ok: cursor is on the value. KeyNotFound: cursor is on the object's closing '}', so
    // skip_rest_of_object() works after either result.
    HYPERJSON_INLINE Error find_field(std::string_view target_key) noexcept {
        if (HYPERJSON_UNLIKELY(eof || data[cur_pos] != '{')) return Error::TypeMismatch;
        const size_t klen = target_key.size();
        const char* const kdata = target_key.data();
        const uint64_t* const mp = masks;
        const size_t nw = num_words;
        const char* const d = data;

        uint64_t m = cur_mask;
        size_t w = word_idx;
        auto next_tok = [&]() -> size_t {
            while (m == 0) {
                if (HYPERJSON_UNLIKELY(++w >= nw)) { eof = true; return SIZE_MAX; }
                m = mp[w];
            }
            size_t p = (w << 6) + detail::ctz64(m);
            m &= m - 1;
            return p;
        };

        size_t pos = next_tok();
        if (HYPERJSON_UNLIKELY(pos == SIZE_MAX)) return Error::UnexpectedEnd;
        if (d[pos] == '}') {
            word_idx = w; cur_mask = m; cur_pos = pos;
            return Error::KeyNotFound;
        }

        while (true) {
            if (HYPERJSON_UNLIKELY(d[pos] != '"')) return Error::InvalidSyntax;
            const char* ks = d + pos + 1;
            bool match = (ks[klen] == '"') && (std::memcmp(ks, kdata, klen) == 0);

            size_t colon = next_tok();
            if (HYPERJSON_UNLIKELY(colon == SIZE_MAX || d[colon] != ':')) return Error::InvalidSyntax;
            size_t val_pos = next_tok();
            if (HYPERJSON_UNLIKELY(val_pos == SIZE_MAX)) return Error::UnexpectedEnd;

            if (match) {
                word_idx = w; cur_mask = m; cur_pos = val_pos;
                return Error::Ok;
            }

            // Skip value in registers!
            char vc = d[val_pos];
            if ((vc | 0x20) == '{' && HYPERJSON_UNLIKELY(!skip_nested(m, w, 1))) {
                eof = true;
                return Error::UnexpectedEnd;
            }

            size_t sep = next_tok();
            if (HYPERJSON_UNLIKELY(sep == SIZE_MAX)) return Error::UnexpectedEnd;
            if (d[sep] == ',') {
                pos = next_tok();
                if (HYPERJSON_UNLIKELY(pos == SIZE_MAX)) return Error::UnexpectedEnd;
            } else if (d[sep] == '}') {
                word_idx = w; cur_mask = m; cur_pos = sep;
                return Error::KeyNotFound;
            } else {
                return Error::InvalidSyntax;
            }
        }
    }

    // Direct-stream SWAR u64 array parser: skips per-token bitmask pops!
    template <typename Fn>
    HYPERJSON_INLINE Error for_each_u64_array(Fn&& fn) noexcept {
        if (HYPERJSON_UNLIKELY(eof || data[cur_pos] != '[')) return Error::TypeMismatch;
        const char* p = data + cur_pos + 1;
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
        if (*p != ']') {
            while (true) {
                uint64_t val = 0;
                Error err = detail::parse_u64_advance(p, val);
                if (HYPERJSON_UNLIKELY(err != Error::Ok)) return err;
                fn(val);
                p = detail::skip_ws(p);
                if (HYPERJSON_LIKELY(*p == ',')) p = detail::skip_ws(p + 1);
                else if (*p == ']') break;
                else return Error::InvalidSyntax;
            }
        }
        // Resync bitmask cursor right after ']'
        size_t end_pos = static_cast<size_t>(p - data) + 1;
        word_idx = end_pos >> 6;
        if (word_idx < num_words) {
            cur_mask = masks[word_idx] & (~0ULL << (end_pos & 63));
            advance();
        } else {
            cur_mask = 0; eof = true;
        }
        return Error::Ok;
    }

    template <typename Fn>
    HYPERJSON_INLINE Error for_each_array(Fn&& fn) noexcept {
        if (HYPERJSON_UNLIKELY(eof || data[cur_pos] != '[')) return Error::TypeMismatch;
        advance();
        if (!eof && data[cur_pos] == ']') { advance(); return Error::Ok; }
        while (!eof) {
            if (HYPERJSON_UNLIKELY(data[cur_pos] == ',' || data[cur_pos] == ']')) return Error::InvalidSyntax;  // "[,", "[1,]"
            Error err = fn(*this);
            if (HYPERJSON_UNLIKELY(err != Error::Ok)) return err;
            if (eof) return Error::UnexpectedEnd;
            if (data[cur_pos] == ',') advance();
            else if (data[cur_pos] == ']') { advance(); return Error::Ok; }
            else return Error::InvalidSyntax;
        }
        return Error::UnexpectedEnd;
    }

    template <typename Fn>
    HYPERJSON_INLINE Error for_each_object(Fn&& fn) noexcept {
        if (HYPERJSON_UNLIKELY(eof || data[cur_pos] != '{')) return Error::TypeMismatch;
        advance();
        if (!eof && data[cur_pos] == '}') { advance(); return Error::Ok; }
        while (!eof) {
            if (HYPERJSON_UNLIKELY(data[cur_pos] != '"')) return Error::InvalidSyntax;  // "{,", "{"a":1,}"
            std::string_view key;
            Error err = read_raw_string(key);
            if (HYPERJSON_UNLIKELY(err != Error::Ok)) return err;
            if (HYPERJSON_UNLIKELY(eof || data[cur_pos] != ':')) return Error::InvalidSyntax;
            if (HYPERJSON_UNLIKELY(!advance() || data[cur_pos] == ',' || data[cur_pos] == ':' ||
                                   (data[cur_pos] | 0x20) == '}')) {
                return Error::InvalidSyntax;  // missing value: "{"a":}", "{"a"::1}"
            }
            err = fn(key, *this);
            if (HYPERJSON_UNLIKELY(err != Error::Ok)) return err;
            if (eof) return Error::UnexpectedEnd;
            if (data[cur_pos] == ',') advance();
            else if (data[cur_pos] == '}') { advance(); return Error::Ok; }
            else return Error::InvalidSyntax;
        }
        return Error::UnexpectedEnd;
    }
};

namespace detail {
// RFC 8259 string body check: escapes must be \" \\ \/ \b \f \n \r \t or \uXXXX, and
// \u surrogates must come in high+low pairs (a lone surrogate has no UTF-8 encoding).
// (Control characters and UTF-8 are already checked by scan().)
inline int hex4(std::string_view s, size_t i) noexcept {  // value of s[i..i+3], or -1
    if (i + 4 > s.size()) return -1;
    int v = 0;
    for (size_t k = i; k < i + 4; ++k) {
        const char c = s[k];
        const int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                    : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (d < 0) return -1;
        v = v * 16 + d;
    }
    return v;
}

// Hex digit values by byte, -1 for anything else.
struct HexTable {
    int8_t v[256];
    constexpr HexTable() : v{} {
        for (int i = 0; i < 256; ++i) v[i] = -1;
        for (int i = 0; i < 10; ++i) v[static_cast<size_t>('0' + i)] = static_cast<int8_t>(i);
        for (int i = 0; i < 6; ++i) { v[static_cast<size_t>('a' + i)] = static_cast<int8_t>(10 + i); v[static_cast<size_t>('A' + i)] = static_cast<int8_t>(10 + i); }
    }
};
inline constexpr HexTable HEX{};

// Value of the four hex digits at p, or -1.
HYPERJSON_INLINE int hex4_at(const char* p) noexcept {
    const int a = HEX.v[static_cast<uint8_t>(p[0])], b = HEX.v[static_cast<uint8_t>(p[1])];
    const int c = HEX.v[static_cast<uint8_t>(p[2])], d = HEX.v[static_cast<uint8_t>(p[3])];
    if (HYPERJSON_UNLIKELY((a | b | c | d) < 0)) return -1;
    return (a << 12) | (b << 8) | (c << 4) | d;
}

// Checks the escape whose escaped character (the byte after its backslash) is at p.
// begin bounds the look-behind for a low surrogate's partner.
HYPERJSON_INLINE bool valid_escape_at(const char* p, const char* begin) noexcept {
    const char c = *p;
    if (HYPERJSON_LIKELY(c == 'u')) {
        const int u = hex4_at(p + 1);
        if (HYPERJSON_UNLIKELY(u < 0)) return false;
        if (HYPERJSON_LIKELY(static_cast<unsigned>(u - 0xD800) >= 0x800u)) return true;  // not a surrogate
        if (u <= 0xDBFF) {  // high surrogate: a low one must follow
            if (p[5] != '\\' || p[6] != 'u') return false;
            const int lo = hex4_at(p + 7);
            return lo >= 0xDC00 && lo <= 0xDFFF;
        }
        // low surrogate: must close a high one
        if (p - begin < 7 || p[-7] != '\\' || p[-6] != 'u') return false;
        // p[-7] starts an escape only if the backslash run ending at it is odd.
        size_t run = 0;
        while (p - 7 - static_cast<ptrdiff_t>(run) >= begin && p[-7 - static_cast<ptrdiff_t>(run)] == '\\') ++run;
        if ((run & 1) == 0) return false;
        const int hi = hex4_at(p - 5);
        return hi >= 0xD800 && hi <= 0xDBFF;
    }
    switch (c) {
        case '"': case '\\': case '/': case 'b': case 'f': case 'n': case 'r': case 't': return true;
        default: return false;
    }
}

inline bool valid_escapes(std::string_view s) noexcept {
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\') continue;
        if (++i >= s.size()) return false;
        switch (s[i]) {
            case '"': case '\\': case '/': case 'b': case 'f': case 'n': case 'r': case 't': break;
            case 'u': {
                const int u = hex4(s, i + 1);
                if (u < 0 || (u >= 0xDC00 && u <= 0xDFFF)) return false;  // bad hex, lone low surrogate
                i += 4;
                if (u >= 0xD800 && u <= 0xDBFF) {                        // high: needs \uDC00-\uDFFF next
                    if (i + 2 >= s.size() || s[i + 1] != '\\' || s[i + 2] != 'u') return false;
                    const int lo = hex4(s, i + 3);
                    if (lo < 0xDC00 || lo > 0xDFFF) return false;
                    i += 6;
                }
                break;
            }
            default: return false;
        }
    }
    return true;
}

// Encodes a Unicode scalar value (or a lone surrogate, as 3 bytes) as UTF-8; returns the length.
HYPERJSON_INLINE size_t encode_utf8(uint32_t cp, char* out) noexcept {
    if (cp < 0x80) { out[0] = static_cast<char>(cp); return 1; }
    if (cp < 0x800) {
        out[0] = static_cast<char>(0xC0 | (cp >> 6));
        out[1] = static_cast<char>(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = static_cast<char>(0xE0 | (cp >> 12));
        out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out[2] = static_cast<char>(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = static_cast<char>(0xF0 | (cp >> 18));
    out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[3] = static_cast<char>(0x80 | (cp & 0x3F));
    return 4;
}

// Replacement byte for a simple escape letter (after the backslash), 0 if it is not one.
struct SimpleEscapes {
    char v[256];
    constexpr SimpleEscapes() : v{} {
        v[static_cast<size_t>('"')] = '"'; v[static_cast<size_t>('\\')] = '\\'; v[static_cast<size_t>('/')] = '/';
        v[static_cast<size_t>('b')] = '\b'; v[static_cast<size_t>('f')] = '\f'; v[static_cast<size_t>('n')] = '\n';
        v[static_cast<size_t>('r')] = '\r'; v[static_cast<size_t>('t')] = '\t';
    }
};
inline constexpr SimpleEscapes SIMPLE_ESC{};

}  // namespace detail

// Decodes the escapes of a string body (the raw text between the quotes, as the parsers pass
// it) into UTF-8 at dst, and returns the length written. The result is never longer than
// the input, so dst needs raw.size() bytes. The input must be valid, i.e. accepted by a
// parser: a malformed escape would be copied through, not diagnosed. \u0000 decodes to a NUL
// byte. A lone surrogate (only possible when validation was skipped) becomes its 3-byte form.
inline size_t unescape(std::string_view raw, char* dst) noexcept {
    const char* src = raw.data();
    const char* const end = src + raw.size();
    char* out = dst;
    while (src < end) {
        const void* bs = std::memchr(src, '\\', static_cast<size_t>(end - src));
        const char* stop = bs ? static_cast<const char*>(bs) : end;
        const size_t run = static_cast<size_t>(stop - src);
        std::memcpy(out, src, run);
        out += run;
        src = stop;
        if (src == end) break;
        if (HYPERJSON_UNLIKELY(src + 1 >= end)) { *out++ = *src++; break; }  // a trailing backslash (invalid input)
        const char c = src[1];
        if (c != 'u') {
            const char r = detail::SIMPLE_ESC.v[static_cast<uint8_t>(c)];
            if (HYPERJSON_UNLIKELY(r == 0)) { *out++ = *src++; continue; }  // not an escape: keep the backslash
            *out++ = r;
            src += 2;
            continue;
        }
        if (HYPERJSON_UNLIKELY(src + 6 > end)) { *out++ = *src++; continue; }
        const int u = detail::hex4_at(src + 2);
        if (HYPERJSON_UNLIKELY(u < 0)) { *out++ = *src++; continue; }
        uint32_t cp = static_cast<uint32_t>(u);
        src += 6;
        if (cp - 0xD800u < 0x400u && src + 6 <= end && src[0] == '\\' && src[1] == 'u') {  // high surrogate + low
            const int lo = detail::hex4_at(src + 2);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000u + ((cp - 0xD800u) << 10) + static_cast<uint32_t>(lo - 0xDC00);
                src += 6;
            }
        }
        out += detail::encode_utf8(cp, out);
    }
    return static_cast<size_t>(out - dst);
}

// The decoded text of a string body: raw itself when it has no escapes (no copy), otherwise
// the decoded text, written into scratch. The view is valid until scratch changes.
inline std::string_view unescape(std::string_view raw, std::string& scratch) {
    if (!std::memchr(raw.data(), '\\', raw.size())) return raw;
    scratch.resize(raw.size());
    scratch.resize(unescape(raw, scratch.data()));
    return std::string_view(scratch);
}

namespace detail {

} // namespace detail

/**
 * Single-pass path query, no index. path is a sequence of object keys and "*" (every array
 * element), e.g. {"statuses", "*", "retweet_count"}; fn(const char* value) is called for each
 * match in document order. Keys compare as raw bytes (escapes are not decoded).
 *
 * Invariants used (see README): in-string = prefix XOR of unescaped quotes; depth at any
 * position = depth at block start + popcount(open before) - popcount(close before); nothing
 * inside an unmatched container can match, so such subtrees are skipped a 64-byte word at a
 * time whenever the word holds fewer closing brackets than the depth left to unwind.
 */
namespace detail {
template <typename Fn>
Error query_path_run(const char* d, size_t len, std::initializer_list<std::string_view> path, Fn&& fn,
                     bool validate_utf8) noexcept {
    constexpr size_t kMaxSegs = 15;
    const size_t nseg = path.size();
    if (nseg == 0 || nseg > kMaxSegs) return Error::InvalidSyntax;
    std::string_view seg[kMaxSegs];
    { size_t i = 0; for (std::string_view x : path) seg[i++] = x; }
    if (seg[nseg - 1] == "*") return Error::InvalidSyntax;  // a path must end at a key
    for (size_t i = 0; i < nseg; ++i) if (seg[i].empty()) return Error::InvalidSyntax;

    if (len == 0) return Error::UnexpectedEnd;
    const uint8_t* const data = reinterpret_cast<const uint8_t*>(d);

    // depth: current nesting; m: containers at depths 1..m are matched (container at depth t
    // has consumed t-1 segments). SCAN when depth == m, SKIP (bulk) when depth > m.
    int64_t depth = 0;
    size_t m = 0;
    char kind[kMaxSegs + 2] = {};  // '{' or '[' of the matched container at each depth
    size_t pending = SIZE_MAX;     // offset of a value container that becomes matched when opened
    uint64_t prev_escaped = 0, prev_s = 0;
    detail::Isa::Utf8 utf8;
    alignas(64) uint8_t tail[64];

    for (size_t idx = 0; idx < len; idx += 64) {
        const uint8_t* p = data + idx;
        if (len - idx < 64) {
            std::memset(tail, ' ', 64);
            std::memcpy(tail, p, len - idx);
            p = tail;
        }
        const auto blk = detail::Isa::load(p);
        if (validate_utf8) utf8.block(p, detail::Isa::is_ascii(blk));
        uint64_t q = detail::Isa::eq(blk, '"');
        const uint64_t bs = detail::Isa::eq(blk, '\\');
        uint64_t op = detail::Isa::eq_or20(blk, '{'), cl = detail::Isa::eq_or20(blk, '}');  // '[' ']' too
        if (HYPERJSON_UNLIKELY((bs | prev_escaped) != 0)) q &= ~detail::compute_escaped_mask_branchless(bs, prev_escaped);
        const uint64_t s = detail::prefix_xor(q) ^ prev_s;
        prev_s = static_cast<uint64_t>(static_cast<int64_t>(s) >> 63);
        op &= ~s;  // brackets inside strings do not count
        cl &= ~s;
        const uint64_t open_q = q & s;

        uint64_t rest = ~0ULL;  // events at or after the current position
        while (rest) {
            if (static_cast<size_t>(depth) > m) {  // SKIP: wait until depth returns to m
                const uint64_t o = op & rest, c = cl & rest;
                const int64_t need = depth - static_cast<int64_t>(m);
                if (static_cast<int64_t>(detail::popcnt64(c)) < need) {  // cannot get back here
                    depth += static_cast<int64_t>(detail::popcnt64(o)) - static_cast<int64_t>(detail::popcnt64(c));
                    break;
                }
                uint64_t ev = o | c;
                for (; ev; ev &= ev - 1) {
                    const uint64_t bit = ev & (0 - ev);
                    depth += (o & bit) ? 1 : -1;
                    if (static_cast<size_t>(depth) == m) { rest &= ~((bit << 1) - 1); break; }
                }
                if (!ev) break;  // whole remaining word consumed without returning
                continue;
            }
            // SCAN: directly inside the innermost matched container (or before the root).
            const bool key_mode = m > 0 && kind[m] == '{' && seg[m - 1] != "*";
            uint64_t ev = (op | cl | (key_mode ? open_q : 0)) & rest;
            if (!ev) break;
            const uint64_t bit = ev & (0 - ev);
            rest &= ~((bit << 1) - 1);
            const size_t pos = idx + detail::ctz64(bit);
            if (op & bit) {
                ++depth;
                bool matched = false;
                if (m == 0) matched = true;                                    // the root
                else if (key_mode) matched = (pos == pending);                 // value of a matched key
                else if (kind[m] == '[' && seg[m - 1] == "*") matched = true;  // array element
                if (matched) { m = static_cast<size_t>(depth); kind[m] = d[pos]; }
            } else if (cl & bit) {
                if (HYPERJSON_UNLIKELY(depth == 0)) return Error::InvalidSyntax;
                --depth;
                m = static_cast<size_t>(depth);  // the matched container at depth m just closed
            } else {  // opening quote of a key candidate at this level
                const std::string_view k = seg[m - 1];
                if (d[pos + 1] != k[0] || pos + k.size() + 2 >= len || d[pos + 1 + k.size()] != '"' ||
                    std::memcmp(d + pos + 1, k.data(), k.size()) != 0) {
                    continue;
                }
                const char* after = detail::skip_ws(d + pos + k.size() + 2);
                if (*after != ':') continue;
                const char* v = detail::skip_ws(after + 1);
                if (m == nseg) fn(v);                                  // last segment: a result
                else if (*v == '{' || *v == '[') pending = static_cast<size_t>(v - d);
            }
        }
    }
    if (HYPERJSON_UNLIKELY(prev_s != 0)) return Error::UnclosedString;
    if (HYPERJSON_UNLIKELY(depth != 0)) return Error::InvalidSyntax;
    if (validate_utf8 && !detail::utf8_final_ok<detail::Isa>(utf8, data, len)) return Error::InvalidUtf8;
    return Error::Ok;
}
}  // namespace detail

template <typename Fn>
Error query_path(const PaddedBuffer& buf, std::initializer_list<std::string_view> path, Fn&& fn,
                 bool validate_utf8 = true) noexcept {
    return detail::query_path_run(buf.data(), buf.size(), path, std::forward<Fn>(fn), validate_utf8);
}

// Same, on any memory: in place when the bytes after the document are readable, else on a copy.
template <typename Fn>
Error query_path(std::string_view json, std::initializer_list<std::string_view> path, Fn&& fn,
                 bool validate_utf8 = true) noexcept {
    detail::InputGuard in(json.data(), json.size());
    return detail::query_path_run(in.data(), json.size(), path, std::forward<Fn>(fn), validate_utf8);
}

namespace detail {

// A visitor opts in to exact numbers by defining all three typed callbacks, and to
// escape information by taking a second `bool escaped` argument on on_string/on_key.
template <class V>
concept TypedNumbers = requires(V& v, int64_t i, uint64_t u, double d, const char* p) {
    v.on_int64(i, p);
    v.on_uint64(u, p);
    v.on_double(d, p);
};
template <class V>
concept StringFlags = requires(V& v, std::string_view sv) {
    v.on_string(sv, true);
    v.on_key(sv, true);
};

// Kinds (object or array) of the open containers: one bit per level, so nesting depth
// costs one bit per level. The innermost 64 levels live in a register; a push and a pop
// each cost one compare against a limit that only changes at group boundaries.
class KindStack {
public:
    explicit KindStack(size_t max_depth) noexcept : max_(max_depth) { limit_ = max_ < 64 ? max_ : 64; }
    KindStack(const KindStack&) = delete;
    KindStack& operator=(const KindStack&) = delete;
    ~KindStack() { std::free(spill_); }

    HYPERJSON_INLINE bool empty() const noexcept { return sp_ == 0; }
    HYPERJSON_INLINE bool top_is_object() const noexcept { return (cur_ & 1) != 0; }
    HYPERJSON_INLINE size_t depth() const noexcept { return sp_; }

    // false if the depth limit is reached (or memory ran out)
    HYPERJSON_INLINE bool push(bool object) noexcept {
        if (HYPERJSON_UNLIKELY(sp_ >= limit_) && !next_group()) return false;
        cur_ = (cur_ << 1) | static_cast<uint64_t>(object);
        ++sp_;
        return true;
    }
    HYPERJSON_INLINE void pop() noexcept {
        --sp_;
        cur_ >>= 1;
        if (HYPERJSON_UNLIKELY(sp_ == floor_)) prev_group();
    }

private:
    // The current group of 64 levels is full: park it and start a new one.
    HYPERJSON_NOINLINE bool next_group() noexcept {
        if (sp_ >= max_) return false;
        if (nspill_ == cap_) {
            const size_t ncap = cap_ ? cap_ * 2 : 16;
            auto* p = static_cast<uint64_t*>(std::realloc(spill_, ncap * sizeof(uint64_t)));
            if (!p) return false;
            spill_ = p;
            cap_ = ncap;
        }
        spill_[nspill_++] = cur_;
        cur_ = 0;
        floor_ = sp_;
        limit_ = max_ - sp_ < 64 ? max_ : sp_ + 64;
        return true;
    }
    // The current group is empty: bring the previous (full) one back.
    HYPERJSON_NOINLINE void prev_group() noexcept {
        cur_ = spill_[--nspill_];
        floor_ = nspill_ ? sp_ - 64 : SIZE_MAX;
        limit_ = sp_;  // the restored group is full
    }

    uint64_t cur_ = 0;  // kinds of the levels in the current group, bit 0 = innermost
    uint64_t* spill_ = nullptr;
    size_t nspill_ = 0, cap_ = 0, sp_ = 0, floor_ = SIZE_MAX, limit_ = 0, max_;
};

// Copies s with every comment replaced by spaces (newlines kept), so offsets, lines and columns
// are unchanged. Strings are left alone. A block comment that never ends is UnexpectedEnd.
inline Error strip_comments(const char* s, size_t n, std::string& out) {
    out.assign(s, n);
    char* o = out.data();
    size_t i = 0;
    while (i < n) {
        const char c = s[i];
        if (c == '"') {  // skip the string
            ++i;
            while (i < n && s[i] != '"') i += (s[i] == '\\' && i + 1 < n) ? 2 : 1;
            ++i;
            continue;
        }
        if (c != '/' || i + 1 >= n) { ++i; continue; }
        if (s[i + 1] == '/') {
            while (i < n && s[i] != '\n' && s[i] != '\r') o[i++] = ' ';  // a line comment ends at LF or CR, as in yyjson
        } else if (s[i + 1] == '*') {
            size_t e = i + 2;
            while (e + 1 < n && !(s[e] == '*' && s[e + 1] == '/')) ++e;
            if (e + 1 >= n) return Error::UnexpectedEnd;
            for (size_t k = i; k < e + 2; ++k) if (o[k] != '\n') o[k] = ' ';
            i = e + 2;
        } else {
            ++i;  // a lone '/': the parser reports it
        }
    }
    return Error::Ok;
}

// "nan", "inf" or "infinity" in any letter case, with an optional leading '-' (not '+'),
// followed by a number delimiter: the lenient spellings of NaN and the infinities. Returns the
// token's length, or 0 if p does not start with one.
inline size_t special_length(const char* p, double& out) noexcept {
    const char* const start = p;
    const bool neg = (*p == '-');
    if (neg) ++p;
    auto word = [&](const char* w, size_t n) {
        for (size_t i = 0; i < n; ++i) if ((static_cast<unsigned char>(p[i]) | 0x20) != static_cast<unsigned char>(w[i])) return false;
        return true;
    };
    size_t len;
    if (word("infinity", 8)) len = 8;
    else if (word("inf", 3)) len = 3;
    else if (word("nan", 3)) len = 3;
    else return 0;
    if (!ends_number(p[len])) return 0;
    out = (p[0] | 0x20) == 'n' ? std::numeric_limits<double>::quiet_NaN()
                                : (neg ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity());
    return static_cast<size_t>(p - start) + len;
}
inline bool parse_special(const char* p, double& out) noexcept { return special_length(p, out) != 0; }

// The lenient readings of a token the strict number grammar rejected (out of line: it only runs
// on input that is not plain JSON). 2: a ']' that closes an array after a trailing comma;
// 1: a value (NaN, an infinity, or a number beyond the double range; x holds it); 0: an error.
HYPERJSON_NOINLINE inline int lenient_value(const Options& opt, const char* p, Error e, double& x, bool in_array) noexcept {
    if (opt.allow_trailing_commas && *p == ']' && in_array) return 2;
    if (!opt.allow_nan_inf) return 0;
    if (e == Error::NumberOverflow) return 1;  // x already holds +-infinity
    return parse_special(p, x) ? 1 : 0;
}

// A visitor may also ask to be told where documents start and end (parse_sax_many).
template <class V> concept DocumentHooks = requires(V& v) { v.on_document_begin(); v.on_document_end(); };

struct NullVisitor {
    void on_object_begin() noexcept {}
    void on_object_end() noexcept {}
    void on_array_begin() noexcept {}
    void on_array_end() noexcept {}
    void on_key(std::string_view) noexcept {}
    void on_string(std::string_view) noexcept {}
    void on_number(double, const char*) noexcept {}
    void on_bool(bool) noexcept {}
    void on_null() noexcept {}
};

// The grammar automaton fused with Stage 1. d[0..len) is the document and the 64 bytes
// after it must be readable. See Parser::parse_sax for the visitor interface. With Many,
// the input is any number of documents one after another (separated by whitespace or not).
// With WriteIndex, each block's structural bitmask is also written to struct_out (same
// layout as Parser::scan), letting Editor validate and index in a single pass.
template <typename V, bool Many = false, bool WriteIndex = false>
Error sax_run(const char* d, size_t len, V& vis, const Options& opt, uint64_t* struct_out = nullptr) noexcept {
    (void)struct_out;
    if (HYPERJSON_UNLIKELY(len == 0)) return Many ? Error::Ok : Error::UnexpectedEnd;
    const uint8_t* const data = reinterpret_cast<const uint8_t*>(d);
    const bool validate_utf8 = opt.validate_utf8 && !opt.allow_invalid_unicode;
    constexpr bool kFlags = StringFlags<V>;
    constexpr bool kTyped = TypedNumbers<V>;
    constexpr bool kValidateOnly = std::is_same_v<V, NullVisitor>;

    KindStack stack(opt.max_depth);
    bool esc_err = false;
    auto ends_value = [](char c) {
        return c == ',' || c == '}' || c == ']' || c == ' ' || c == '\n' || c == '\r' || c == '\t';
    };
#if !HYPERJSON_ISA_SCALAR
    Stage1<Isa> st;
    alignas(64) uint8_t tail[64];

    // Where the last backslash seen so far sits, and each block's own backslash mask, so a
    // string can be told to have escapes (only tracked for visitors that ask).
    uint64_t next_bs = 0, cur_bs = 0;
    int64_t run_last = -1, next_last = -1, cur_last = -1;

    // Stage 1 of the block at idx: its events (structural characters, scalar starts and
    // closing quotes). Escapes are checked here, once per escape, not per string byte.
    auto stage1 = [&](size_t idx) HYPERJSON_LAMBDA_INLINE -> uint64_t {
        const uint8_t* p = data + idx;
        if (len - idx < 64) {
            std::memset(tail, ' ', 64);
            std::memcpy(tail, p, len - idx);
            p = tail;
        }
        uint64_t structural, closeq, escaped, bs;
        st.block(p, validate_utf8, structural, closeq, escaped, bs);
        if constexpr (WriteIndex) struct_out[idx >> 6] = structural;
        for (; escaped; escaped &= escaped - 1) esc_err |= !valid_escape_at(d + idx + ctz64(escaped), d);
        if constexpr (kFlags) {
            next_bs = bs;
            next_last = run_last;
            if (bs) run_last = static_cast<int64_t>(idx) + 63 - static_cast<int64_t>(clz64(bs));
        }
        return structural | closeq;
    };

    // Event cursor, software-pipelined one block ahead: the next block's stage 1 is issued
    // when the current block is entered, so it runs alongside the current block's events
    // instead of after the (data-dependent, often mispredicted) end-of-block branch.
    size_t base = 0, next_idx = 0;
    uint64_t ev = 0, next_ev = stage1(0);
    auto refill = [&]() HYPERJSON_LAMBDA_INLINE -> bool {
        do {
            if (next_idx >= len) return false;
            base = next_idx;
            ev = next_ev;
            if constexpr (kFlags) { cur_bs = next_bs; cur_last = next_last; }
            next_idx += 64;
            if (next_idx < len) next_ev = stage1(next_idx);
        } while (ev == 0);
        return true;
    };
    // Does the string between the quotes at open and close contain a backslash?
    auto has_escape = [&](size_t open, size_t close) HYPERJSON_LAMBDA_INLINE -> bool {
        // Branch-free (strings cross a 64-byte block one time in several, backslashes come in clumps: both mispredict).
        // cur_last is a backslash before this block, so cur_last > open also implies open < base.
        const uint64_t before_close = (1ULL << (close - base)) - 1;
        const uint64_t after_open = open >= base ? ~((2ULL << (open - base)) - 1) : ~0ULL;
        return ((cur_bs & before_close & after_open) != 0) | (cur_last > static_cast<int64_t>(open));
    };
#define HYPERJSON_NEXT_EVENT(out)                                               \
    do {                                                                       \
        if (HYPERJSON_UNLIKELY(ev == 0) && !refill()) goto at_end;             \
        (out) = base + ctz64(ev);                                              \
        ev &= ev - 1;                                                          \
    } while (0)
#define HYPERJSON_STRING_END(out) HYPERJSON_NEXT_EVENT(out)
#define HYPERJSON_SCALAR_END(at)
#define HYPERJSON_SKIP_SCALAR(at)
#define HYPERJSON_NUMBER_END(at)
#else
    // No SIMD: building 64-bit class masks costs several word operations per input byte, string
    // bytes included. Here the automaton reads the input directly: the next event is the next
    // byte that is not whitespace (the automaton checks it, so nothing is classified twice), a
    // string's end is found by scanning its bytes eight at a time for a quote, a backslash or a
    // control byte, and a number or literal is stepped over once it is parsed. Each byte the
    // automaton is given is one Stage1 would report, so the results and errors are the same.
    size_t cur = 0;            // the next byte to look at
    bool str_esc = false;      // the string closed last had a backslash
    bool unclosed = false;     // the input ended inside a string
    bool ctrl_err = false;     // a control byte inside a string
    bool utf8_err = false;     // invalid UTF-8 inside a string (outside strings any byte >= 0x80 is a syntax error)
    constexpr uint8_t kWs = CLS_SPACE | CLS_WS, kOp = CLS_SEP | CLS_BRACKET;
    auto skip_ws = [&]() HYPERJSON_LAMBDA_INLINE {
        if (cur < len && (CLS_256.v[data[cur]] & kWs)) {  // indentation: eight spaces per step
            do {
                ++cur;
                while (load_le64(data + cur) == bytes_of(' ')) cur += 8;  // may pass len only over spaces
            } while (cur < len && (CLS_256.v[data[cur]] & kWs));
        }
    };
    // The closing quote of the string whose bytes start at cur.
    auto string_end = [&](size_t& out) HYPERJSON_LAMBDA_INLINE -> bool {
        bool esc = false;
        uint64_t high = 0;  // the high bits of the words scanned: any non-ASCII byte
        size_t i = cur;
        for (;;) {
            const uint64_t x = load_le64(data + i);  // may read into the padding past len
            high |= x;
            const uint64_t y = x ^ bytes_of('"'), z = x ^ bytes_of('\\');
            const uint64_t lt20 = ~(((x & bytes_of(0x7F)) + bytes_of(0x60)) | x);
            const uint64_t zq = ~(((y & bytes_of(0x7F)) + bytes_of(0x7F)) | y);
            const uint64_t zb = ~(((z & bytes_of(0x7F)) + bytes_of(0x7F)) | z);
            uint64_t m = (lt20 | zq | zb) & bytes_of(0x80);
            size_t next = i + 8;
            // Every quote, backslash and control byte of these eight, in order, from one load.
            for (; m; m &= m - 1) {
                const unsigned k = ctz64(m) >> 3;
                const size_t at = i + k;
                if (HYPERJSON_UNLIKELY(at >= len)) break;
                const uint8_t c = data[at];
                if (HYPERJSON_LIKELY(c == '"')) {
                    // The last word may hold bytes past the quote; then the range check decides.
                    if (HYPERJSON_UNLIKELY(high & bytes_of(0x80)) && validate_utf8)
                        utf8_err |= !validate_utf8_string(data + cur, at - cur);
                    str_esc = esc;
                    out = at;
                    cur = at + 1;
                    return true;
                }
                if (c == '\\') {
                    esc = true;
                    esc_err |= !valid_escape_at(d + at + 1, d);
                    ctrl_err |= at + 1 < len && data[at + 1] < 0x20;  // an escaped control byte is still one (as in Stage1)
                    if (k == 7) { next = at + 2; break; }      // the escaped byte opens the next word: skip it
                    m &= ~(0x80ULL << (8 * (k + 1)));           // the escaped byte is not special
                } else {
                    ctrl_err = true;
                }
            }
            i = next;
            if (HYPERJSON_UNLIKELY(i >= len)) break;
        }
        unclosed = true;
        return false;
    };
    // After the byte at `at`: the rest of a number or literal, when that byte starts one.
    auto skip_scalar = [&](size_t at) HYPERJSON_LAMBDA_INLINE {
        if (CLS_256.v[data[at]] & kOp) return;
        while (cur < len && !(CLS_256.v[data[cur]] & (kWs | kOp | CLS_QUOTE))) ++cur;
    };
    // After a number the parser accepted: it ends at the first of , } ] space \n \r \t (what
    // ends_number allows; no number character is one of them), found eight bytes at a time.
    auto number_end = [&](size_t at) HYPERJSON_LAMBDA_INLINE {
        size_t i = at;
        for (;;) {
            const uint64_t x = load_le64(data + i);
            const uint64_t y = x ^ bytes_of(','), z = (x | bytes_of(0x20)) ^ bytes_of('}');  // ']' | 0x20 == '}'
            const uint64_t lt21 = ~(((x & bytes_of(0x7F)) + bytes_of(0x5F)) | x);
            const uint64_t zc = ~(((y & bytes_of(0x7F)) + bytes_of(0x7F)) | y);
            const uint64_t zz = ~(((z & bytes_of(0x7F)) + bytes_of(0x7F)) | z);
            const uint64_t m = (lt21 | zc | zz) & bytes_of(0x80);
            if (m) { cur = i + (ctz64(m) >> 3); return; }
            i += 8;
        }
    };
    auto has_escape = [&](size_t, size_t) HYPERJSON_LAMBDA_INLINE -> bool { return str_esc; };
#define HYPERJSON_NEXT_EVENT(out)                                               \
    do {                                                                       \
        skip_ws();                                                             \
        if (HYPERJSON_UNLIKELY(cur >= len)) goto at_end;                       \
        (out) = cur++;                                                         \
    } while (0)
#define HYPERJSON_STRING_END(out)                                               \
    do {                                                                       \
        if (HYPERJSON_UNLIKELY(!string_end(out))) goto at_end;                 \
    } while (0)
#define HYPERJSON_SCALAR_END(at) (cur = (at))   // a literal followed by a delimiter
#define HYPERJSON_SKIP_SCALAR(at) skip_scalar(at)
#define HYPERJSON_NUMBER_END(at) number_end(at)
#endif

    // Direct-threaded RFC 8259 automaton: every grammar state is a code location, so a
    // separator costs a two-way compare instead of an indirect jump, and a string's
    // closing quote (always the next event after its opening quote) is popped directly.
    size_t pos = 0, end = 0;
    bool complete = Many;  // no document at all is fine for a stream; a single document is required
    HYPERJSON_NEXT_EVENT(pos);
    if constexpr (Many) {
        complete = false;
        if constexpr (DocumentHooks<V>) vis.on_document_begin();
    }
value:
    switch (d[pos]) {
        case '{':
            if (HYPERJSON_UNLIKELY(!stack.push(true))) return Error::NestingTooDeep;
            vis.on_object_begin();
            HYPERJSON_NEXT_EVENT(pos);
            if (HYPERJSON_LIKELY(d[pos] == '"')) goto key;
            if (HYPERJSON_UNLIKELY(d[pos] != '}')) return Error::InvalidSyntax;
            stack.pop();
            vis.on_object_end();
            goto after_value;
        case '[':
            if (HYPERJSON_UNLIKELY(!stack.push(false))) return Error::NestingTooDeep;
            vis.on_array_begin();
            HYPERJSON_NEXT_EVENT(pos);
            if (HYPERJSON_LIKELY(d[pos] != ']')) goto value;
            stack.pop();
            vis.on_array_end();
            goto after_value;
        case '"':
            HYPERJSON_STRING_END(end);
            if constexpr (kFlags) vis.on_string(std::string_view(d + pos + 1, end - pos - 1), has_escape(pos, end));
            else vis.on_string(std::string_view(d + pos + 1, end - pos - 1));
            goto after_value;
        case 't':
            if (HYPERJSON_UNLIKELY(std::memcmp(d + pos, "true", 4) != 0 || !ends_value(d[pos + 4]))) return Error::InvalidSyntax;
            HYPERJSON_SCALAR_END(pos + 4);
            vis.on_bool(true);
            goto after_value;
        case 'f':
            if (HYPERJSON_UNLIKELY(std::memcmp(d + pos, "false", 5) != 0 || !ends_value(d[pos + 5]))) return Error::InvalidSyntax;
            HYPERJSON_SCALAR_END(pos + 5);
            vis.on_bool(false);
            goto after_value;
        case 'n':
            if (HYPERJSON_UNLIKELY(std::memcmp(d + pos, "null", 4) != 0 || !ends_value(d[pos + 4]))) {
                HYPERJSON_SKIP_SCALAR(pos);
                double x;
                if (!(opt.allow_nan_inf && parse_special(d + pos, x))) return Error::InvalidSyntax;
                if constexpr (kTyped) vis.on_double(x, d + pos); else vis.on_number(x, d + pos);
                goto after_value;
            }
            HYPERJSON_SCALAR_END(pos + 4);
            vis.on_null();
            goto after_value;
        default: {  // a number, or a token that is not a value (rejected by the number grammar)
            // Lenient spellings (cold): ']' after a comma, NaN / Infinity, a number beyond the double range.
            auto lenient = [&](Error e, double& x) -> int {
                return lenient_value(opt, d + pos, e, x, !stack.empty() && !stack.top_is_object());
            };
            if constexpr (kTyped) {
                Number n;
                const Error e = parse_number(d + pos, n);
                if (HYPERJSON_UNLIKELY(e != Error::Ok)) {
                    const int r = lenient(e, n.d);
                    if (r == 2) { stack.pop(); vis.on_array_end(); goto after_value; }
                    if (r == 0) return e == Error::TypeMismatch ? Error::InvalidSyntax : e;
                    HYPERJSON_SKIP_SCALAR(pos);
                    vis.on_double(n.d, d + pos);
                    goto after_value;
                }
                HYPERJSON_NUMBER_END(pos);
                if (n.kind == NumKind::Int64) vis.on_int64(n.i, d + pos);
                else if (n.kind == NumKind::UInt64) vis.on_uint64(n.u, d + pos);
                else vis.on_double(n.d, d + pos);
            } else if constexpr (kValidateOnly) {
                // Validation only: numbers without an exponent and <= 300 chars cannot overflow double,
                // so a direct RFC 8259 grammar check avoids full Eisel-Lemire conversion.
                const char* q = d + pos;
                if (*q == '-') ++q;
                if (static_cast<uint8_t>(*q - '1') <= 8) {
                    do ++q; while (static_cast<uint8_t>(*q - '0') <= 9);
                } else if (*q == '0') {
                    ++q;
                } else {
                    goto validate_num_slow;
                }
                if (*q == '.') {
                    ++q;
                    if (HYPERJSON_UNLIKELY(static_cast<uint8_t>(*q - '0') > 9)) goto validate_num_slow;
                    do ++q; while (static_cast<uint8_t>(*q - '0') <= 9);
                }
                if (HYPERJSON_LIKELY(ends_value(*q) && static_cast<size_t>(q - (d + pos)) <= 300)) {
                    HYPERJSON_SCALAR_END(static_cast<size_t>(q - d));
                    goto after_value;
                }
            validate_num_slow:
                double x = 0;
                const Error e = parse_double_fast(d + pos, x);
                if (HYPERJSON_UNLIKELY(e != Error::Ok)) {
                    const int r = lenient(e, x);
                    if (r == 2) { stack.pop(); vis.on_array_end(); goto after_value; }
                    if (r == 0) return e == Error::TypeMismatch ? Error::InvalidSyntax : e;
                    HYPERJSON_SKIP_SCALAR(pos);
                    goto after_value;
                }
                HYPERJSON_NUMBER_END(pos);
            } else {
                double x = 0;
                const Error e = parse_double_fast(d + pos, x);
                if (HYPERJSON_UNLIKELY(e != Error::Ok)) {
                    const int r = lenient(e, x);
                    if (r == 2) { stack.pop(); vis.on_array_end(); goto after_value; }
                    if (r == 0) return e == Error::TypeMismatch ? Error::InvalidSyntax : e;
                    HYPERJSON_SKIP_SCALAR(pos);
                    vis.on_number(x, d + pos);
                    goto after_value;
                }
                HYPERJSON_NUMBER_END(pos);
                vis.on_number(x, d + pos);
            }
            goto after_value;
        }
    }
key:  // pos is an opening quote in key position
    HYPERJSON_STRING_END(end);
    if constexpr (kFlags) vis.on_key(std::string_view(d + pos + 1, end - pos - 1), has_escape(pos, end));
    else vis.on_key(std::string_view(d + pos + 1, end - pos - 1));
    HYPERJSON_NEXT_EVENT(pos);
    if (HYPERJSON_UNLIKELY(d[pos] != ':')) return Error::InvalidSyntax;
    HYPERJSON_NEXT_EVENT(pos);
    goto value;
after_value:
    if (HYPERJSON_UNLIKELY(stack.empty())) goto done;
    HYPERJSON_NEXT_EVENT(pos);
    if (stack.top_is_object()) {
        if (HYPERJSON_LIKELY(d[pos] == ',')) {
            HYPERJSON_NEXT_EVENT(pos);
            if (HYPERJSON_LIKELY(d[pos] == '"')) goto key;
            if (opt.allow_trailing_commas && d[pos] == '}') { stack.pop(); vis.on_object_end(); goto after_value; }  // {"a":1,}
            return Error::InvalidSyntax;
        }
        if (HYPERJSON_UNLIKELY(d[pos] != '}')) return Error::InvalidSyntax;
        stack.pop();
        vis.on_object_end();
        goto after_value;
    }
    if (HYPERJSON_LIKELY(d[pos] == ',')) {
        HYPERJSON_NEXT_EVENT(pos);
        goto value;
    }
    if (HYPERJSON_UNLIKELY(d[pos] != ']')) return Error::InvalidSyntax;
    stack.pop();
    vis.on_array_end();
    goto after_value;

done:  // the root value is complete
    if constexpr (Many) {
        complete = true;
        if constexpr (DocumentHooks<V>) vis.on_document_end();
#if !HYPERJSON_ISA_SCALAR
        if (ev == 0 && !refill()) goto at_end;  // the stream is over
#endif
        HYPERJSON_NEXT_EVENT(pos);              // the next document starts here
        complete = false;
        if constexpr (DocumentHooks<V>) vis.on_document_begin();
        goto value;
    } else {  // only whitespace may follow
#if !HYPERJSON_ISA_SCALAR
        if (HYPERJSON_UNLIKELY(ev != 0 || refill())) return Error::InvalidSyntax;
#else
        skip_ws();
        if (HYPERJSON_UNLIKELY(cur < len)) return Error::InvalidSyntax;
#endif
        complete = true;
    }
#undef HYPERJSON_NEXT_EVENT
#undef HYPERJSON_STRING_END
#undef HYPERJSON_SCALAR_END
#undef HYPERJSON_SKIP_SCALAR
#undef HYPERJSON_NUMBER_END
at_end:
#if !HYPERJSON_ISA_SCALAR
    if (HYPERJSON_UNLIKELY(st.prev_in_string != 0)) return Error::UnclosedString;
    if (HYPERJSON_UNLIKELY(st.ctrl_err != 0) && !opt.allow_invalid_unicode) return Error::UnescapedControlChar;
    if (HYPERJSON_UNLIKELY(esc_err)) return Error::InvalidSyntax;
    if (HYPERJSON_UNLIKELY(validate_utf8 && !utf8_final_ok<Isa>(st.utf8, data, len))) return Error::InvalidUtf8;
#else
    if (HYPERJSON_UNLIKELY(unclosed)) return Error::UnclosedString;
    if (HYPERJSON_UNLIKELY(ctrl_err) && !opt.allow_invalid_unicode) return Error::UnescapedControlChar;
    if (HYPERJSON_UNLIKELY(esc_err)) return Error::InvalidSyntax;
    if (HYPERJSON_UNLIKELY(utf8_err)) return Error::InvalidUtf8;
#endif
    if (HYPERJSON_UNLIKELY(!complete)) return stack.empty() ? Error::InvalidSyntax : Error::UnexpectedEnd;
#if !HYPERJSON_ISA_SCALAR
    if constexpr (WriteIndex) {
        const size_t w = (len + 63) / 64;
        struct_out[w] = 0;
        struct_out[w + 1] = 0;
    }
#endif
    return Error::Ok;
}

// The common entry: strips comments first when they are allowed (into a padded copy, with the
// same offsets), then runs the parser.
template <bool Many, typename V>
inline Error sax_dispatch(const char* d, size_t len, V& vis, const Options& opt) noexcept {
    if (HYPERJSON_UNLIKELY(opt.allow_comments)) {
        std::string stripped;
        if (const Error e = strip_comments(d, len, stripped); e != Error::Ok) return e;
        PaddedBuffer pb;
        pb.assign(stripped.data(), stripped.size());
        return sax_run<V, Many>(pb.data(), pb.size(), vis, opt);
    }
    return sax_run<V, Many>(d, len, vis, opt);
}

}  // namespace detail

template <typename V>
Error Parser::parse_sax(const PaddedBuffer& buf, V& vis, bool validate_utf8) noexcept {
    Options o;
    o.validate_utf8 = validate_utf8;
    return detail::sax_dispatch<false>(buf.data(), buf.size(), vis, o);
}

template <typename V>
Error Parser::parse_sax(const PaddedBuffer& buf, V& vis, const Options& opt) noexcept {
    return detail::sax_dispatch<false>(buf.data(), buf.size(), vis, opt);
}

// Parses any number of JSON documents one after another (NDJSON, concatenated JSON). The
// visitor's on_document_begin() / on_document_end(), if it has them, mark each one; the
// first malformed document ends the run with its error. Empty input has zero documents.
// Numbers and literals must be followed by whitespace or a closing bracket, as everywhere.
template <typename V>
Error parse_sax_many(std::string_view json, V& vis, const Options& opt = {}) noexcept {
    detail::InputGuard in(json.data(), json.size());
    return detail::sax_dispatch<true>(in.data(), json.size(), vis, opt);
}

// Parses a document held in any memory: runs in place when the bytes after it are readable
// (see detail::can_overread), otherwise on a padded copy. Visitor string views point into
// whichever buffer was parsed, so they are only valid during the callbacks.
template <typename V>
Error parse_sax(std::string_view json, V& vis, const Options& opt = {}) noexcept {
    detail::InputGuard in(json.data(), json.size());
    return detail::sax_dispatch<false>(in.data(), json.size(), vis, opt);
}

// Where and why a document is invalid. offset is a byte offset; line and column are
// 1-based (column counts bytes). code is the category of the first error in document order.
struct ErrorInfo {
    Error code = Error::Ok;
    size_t offset = 0;
    size_t line = 1;
    size_t column = 1;
    const char* message = "ok";
    explicit operator bool() const noexcept { return code != Error::Ok; }
};

namespace detail {

// Scalar reference parser for the failure path: reports the first error in document order
// with a message. It accepts exactly the documents the fast parsers accept (checked by
// differential fuzzing), but it is only run after one of them has rejected the input.
class Locator {
public:
    Locator(const char* d, size_t n, const Options& o) : d_(d), n_(n), opt_(o) {}

    ErrorInfo run() {
        std::vector<uint8_t> stack;  // 1 = object, 0 = array
        skip_ws();
        if (pos_ >= n_) return fail(Error::UnexpectedEnd, n_, "unexpected end of input, expected a value");
        enum { VALUE, OBJ_KEY_OR_CLOSE, OBJ_KEY, COLON, ARR_VALUE_OR_CLOSE, AFTER } st = VALUE;
        while (true) {
            switch (st) {
                case VALUE:
                case ARR_VALUE_OR_CLOSE: {
                    skip_ws();
                    if (pos_ >= n_) return fail(Error::UnexpectedEnd, n_, "unexpected end of input, expected a value");
                    const char c = d_[pos_];
                    if (st == ARR_VALUE_OR_CLOSE && c == ']') { stack.pop_back(); ++pos_; st = AFTER; break; }
                    if (opt_.allow_trailing_commas && c == ']' && !stack.empty() && !stack.back()) { stack.pop_back(); ++pos_; st = AFTER; break; }
                    if (c == '{' || c == '[') {
                        if (stack.size() >= opt_.max_depth) return fail(Error::NestingTooDeep, pos_, "nesting too deep");
                        stack.push_back(c == '{');
                        ++pos_;
                        st = c == '{' ? OBJ_KEY_OR_CLOSE : ARR_VALUE_OR_CLOSE;
                        break;
                    }
                    if (const ErrorInfo e = scalar(); e) return e;
                    st = AFTER;
                    break;
                }
                case OBJ_KEY_OR_CLOSE:
                case OBJ_KEY: {
                    skip_ws();
                    if (pos_ >= n_) return fail(Error::UnexpectedEnd, n_, "unexpected end of input, expected a string key");
                    if (st == OBJ_KEY_OR_CLOSE && d_[pos_] == '}') { stack.pop_back(); ++pos_; st = AFTER; break; }
                    if (opt_.allow_trailing_commas && st == OBJ_KEY && d_[pos_] == '}') { stack.pop_back(); ++pos_; st = AFTER; break; }
                    if (d_[pos_] != '"') {
                        return fail(Error::InvalidSyntax, pos_, st == OBJ_KEY && d_[pos_] == '}' ? "trailing comma before '}'"
                                                                                                  : "expected a string key");
                    }
                    if (const ErrorInfo e = string(); e) return e;
                    st = COLON;
                    break;
                }
                case COLON:
                    skip_ws();
                    if (pos_ >= n_) return fail(Error::UnexpectedEnd, n_, "unexpected end of input, expected ':'");
                    if (d_[pos_] != ':') return fail(Error::InvalidSyntax, pos_, "expected ':' after the key");
                    ++pos_;
                    st = VALUE;
                    break;
                case AFTER:
                    if (stack.empty()) {
                        skip_ws();
                        if (pos_ < n_) return fail(Error::InvalidSyntax, pos_, "unexpected content after the document");
                        return {};
                    }
                    skip_ws();
                    if (pos_ >= n_) {
                        return fail(Error::UnexpectedEnd, n_, stack.back() ? "unexpected end of input, expected ',' or '}'"
                                                                           : "unexpected end of input, expected ',' or ']'");
                    }
                    if (d_[pos_] == ',') {
                        ++pos_;
                        st = stack.back() ? OBJ_KEY : VALUE;
                        if (!stack.back() && !opt_.allow_trailing_commas) {  // a ']' right after the comma is a trailing comma
                            skip_ws();
                            if (pos_ < n_ && d_[pos_] == ']') return fail(Error::InvalidSyntax, pos_, "trailing comma before ']'");
                        }
                        break;
                    }
                    if (d_[pos_] == (stack.back() ? '}' : ']')) { stack.pop_back(); ++pos_; break; }
                    return fail(Error::InvalidSyntax, pos_, stack.back() ? "expected ',' or '}'" : "expected ',' or ']'");
            }
        }
    }

private:
    ErrorInfo fail(Error code, size_t off, const char* msg) const {
        ErrorInfo e;
        e.code = code;
        e.offset = off > n_ ? n_ : off;
        e.message = msg;
        size_t line_start = 0;
        for (size_t i = 0; i < e.offset; ++i) {
            if (d_[i] == '\n') { ++e.line; line_start = i + 1; }
        }
        e.column = e.offset - line_start + 1;
        return e;
    }
    void skip_ws() noexcept { while (pos_ < n_ && (d_[pos_] == ' ' || d_[pos_] == '\n' || d_[pos_] == '\r' || d_[pos_] == '\t')) ++pos_; }
    bool digit(size_t i) const noexcept { return i < n_ && d_[i] >= '0' && d_[i] <= '9'; }
    static int hexv(char c) noexcept {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    }
    int hex4(size_t i) const noexcept {  // value of d_[i..i+3] or -1
        if (i + 4 > n_) return -1;
        int v = 0;
        for (size_t k = i; k < i + 4; ++k) {
            const int h = hexv(d_[k]);
            if (h < 0) return -1;
            v = v * 16 + h;
        }
        return v;
    }

    // A string token starting at the opening quote; pos_ ends after the closing quote.
    ErrorInfo string() {
        const size_t open = pos_++;
        while (true) {
            if (pos_ >= n_) return fail(Error::UnclosedString, open, "unterminated string");
            const uint8_t c = static_cast<uint8_t>(d_[pos_]);
            if (c == '"') { ++pos_; return {}; }
            if (c < 0x20 && !opt_.allow_invalid_unicode) return fail(Error::UnescapedControlChar, pos_, "unescaped control character in string");
            if (c == '\\') {
                if (pos_ + 1 >= n_) return fail(Error::UnclosedString, open, "unterminated string");
                switch (d_[pos_ + 1]) {
                    case '"': case '\\': case '/': case 'b': case 'f': case 'n': case 'r': case 't': pos_ += 2; continue;
                    case 'u': {
                        const int u = hex4(pos_ + 2);
                        if (u < 0) return fail(Error::InvalidSyntax, pos_, "invalid \\u escape (four hex digits expected)");
                        if (u >= 0xDC00 && u <= 0xDFFF) return fail(Error::InvalidSyntax, pos_, "unpaired low surrogate in \\u escape");
                        pos_ += 6;
                        if (u >= 0xD800 && u <= 0xDBFF) {
                            if (pos_ + 1 >= n_ || d_[pos_] != '\\' || d_[pos_ + 1] != 'u') {
                                return fail(Error::InvalidSyntax, pos_ - 6, "unpaired high surrogate in \\u escape");
                            }
                            const int lo = hex4(pos_ + 2);
                            if (lo < 0xDC00 || lo > 0xDFFF) return fail(Error::InvalidSyntax, pos_ - 6, "unpaired high surrogate in \\u escape");
                            pos_ += 6;
                        }
                        continue;
                    }
                    default: return fail(Error::InvalidSyntax, pos_, "invalid escape sequence");
                }
            }
            if (c < 0x80) { ++pos_; continue; }
            if (opt_.validate_utf8 && !opt_.allow_invalid_unicode) {
                const size_t len = utf8_len(pos_);
                if (len == 0) return fail(Error::InvalidUtf8, pos_, "invalid UTF-8");
                pos_ += len;
            } else {
                ++pos_;
            }
        }
    }

    // Length of the well-formed UTF-8 sequence at i, or 0 (RFC 3629: no overlongs, no
    // surrogates, nothing above U+10FFFF).
    size_t utf8_len(size_t i) const noexcept {
        const uint8_t c = static_cast<uint8_t>(d_[i]);
        auto cont = [&](size_t k) { return k < n_ && (static_cast<uint8_t>(d_[k]) & 0xC0) == 0x80; };
        if (c >= 0xC2 && c <= 0xDF) return cont(i + 1) ? 2 : 0;
        if (c >= 0xE0 && c <= 0xEF) {
            if (!cont(i + 1) || !cont(i + 2)) return 0;
            const uint8_t c1 = static_cast<uint8_t>(d_[i + 1]);
            if (c == 0xE0 && c1 < 0xA0) return 0;
            if (c == 0xED && c1 > 0x9F) return 0;
            return 3;
        }
        if (c >= 0xF0 && c <= 0xF4) {
            if (!cont(i + 1) || !cont(i + 2) || !cont(i + 3)) return 0;
            const uint8_t c1 = static_cast<uint8_t>(d_[i + 1]);
            if (c == 0xF0 && c1 < 0x90) return 0;
            if (c == 0xF4 && c1 > 0x8F) return 0;
            return 4;
        }
        return 0;
    }

    // true, false, null, a number or a string at pos_; pos_ ends after it.
    ErrorInfo scalar() {
        const char c = d_[pos_];
        if (c == '"') return string();
        auto literal = [&](const char* word) -> ErrorInfo {
            const size_t wl = std::strlen(word);
            if (pos_ + wl > n_ || std::memcmp(d_ + pos_, word, wl) != 0) return fail(Error::InvalidSyntax, pos_, "invalid literal");
            if (pos_ + wl < n_ && !delimiter(d_[pos_ + wl])) return fail(Error::InvalidSyntax, pos_ + wl, "unexpected character after the literal");
            pos_ += wl;
            return {};
        };
        if (c == 't') return literal("true");
        if (c == 'f') return literal("false");
        if (opt_.allow_nan_inf) {  // NaN / Infinity spellings (checked before the plain literals: "nan" starts like "null")
            double x;
            if (const size_t k = special_bounded(d_ + pos_, d_ + n_, x)) { pos_ += k; return {}; }
        }
        if (c == 'n') return literal("null");
        if (c != '-' && !(c >= '0' && c <= '9')) {
            if (c == ']' || c == '}' || c == ',' || c == ':') return fail(Error::InvalidSyntax, pos_, "expected a value");
            return fail(Error::InvalidSyntax, pos_, "unexpected character");
        }
        const size_t start = pos_;
        size_t i = pos_;
        if (d_[i] == '-') ++i;
        if (!digit(i)) return fail(Error::InvalidSyntax, i, "invalid number: a digit is required");
        if (d_[i] == '0') {
            ++i;
            if (digit(i)) return fail(Error::InvalidSyntax, i, "invalid number: leading zeros are not allowed");
        } else {
            while (digit(i)) ++i;
        }
        if (i < n_ && d_[i] == '.') {
            ++i;
            if (!digit(i)) return fail(Error::InvalidSyntax, i, "invalid number: digits are required after the decimal point");
            while (digit(i)) ++i;
        }
        if (i < n_ && (d_[i] == 'e' || d_[i] == 'E')) {
            ++i;
            if (i < n_ && (d_[i] == '+' || d_[i] == '-')) ++i;
            if (!digit(i)) return fail(Error::InvalidSyntax, i, "invalid number: digits are required in the exponent");
            while (digit(i)) ++i;
        }
        if (i < n_ && !delimiter(d_[i])) return fail(Error::InvalidSyntax, i, "unexpected character after the number");
        const std::string tok(d_ + start, i - start);
        if (std::isinf(std::strtod(tok.c_str(), nullptr)) && !opt_.allow_nan_inf) return fail(Error::NumberOverflow, start, "number out of range");
        pos_ = i;
        return {};
    }
    static bool delimiter(char c) noexcept { return c == ',' || c == '}' || c == ']' || c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
    // special_length without relying on bytes past the end: works on a short copy plus a delimiter.
    static size_t special_bounded(const char* p, const char* end, double& out) noexcept {
        char buf[16];
        size_t k = 0;
        while (p + k < end && k < 12 && !delimiter(p[k])) { buf[k] = p[k]; ++k; }
        if (k >= 12) return 0;
        buf[k] = ' ';
        return special_length(buf, out);
    }

    const char* d_;
    size_t n_;
    Options opt_;
    size_t pos_ = 0;
};

}  // namespace detail

// Finds the first error of a document, with its position and a message; code == Ok if the
// document is valid. Slower than the parsers (it is a scalar scan): call it after one of
// them has failed.
inline ErrorInfo explain(std::string_view json, const Options& opt = {}) noexcept {
    try {
        if (opt.allow_comments) {
            std::string stripped;
            if (detail::strip_comments(json.data(), json.size(), stripped) != Error::Ok) {
                ErrorInfo e;
                e.code = Error::UnexpectedEnd;
                e.offset = json.size();
                e.message = "unterminated comment";
                return e;
            }
            return detail::Locator(stripped.data(), stripped.size(), opt).run();
        }
        return detail::Locator(json.data(), json.size(), opt).run();
    } catch (...) {
        ErrorInfo e;
        e.code = Error::NestingTooDeep;
        e.message = "out of memory";
        return e;
    }
}

// parse_sax that, on failure, also says where and why.
template <typename V>
ErrorInfo parse_sax_ex(std::string_view json, V& vis, const Options& opt = {}) noexcept {
    const Error err = parse_sax(json, vis, opt);
    if (err == Error::Ok) return {};
    ErrorInfo info = explain(json, opt);
    if (info.code == Error::Ok) { info.code = err; info.message = "invalid document"; }  // never expected
    return info;
}


// Full RFC 8259 validation of the whole document (grammar, numbers, literals, escapes,
// control characters, UTF-8, nesting up to 1024): the SAX parser with a no-op visitor.
inline Error validate(Parser& parser, const PaddedBuffer& buf) noexcept {
    detail::NullVisitor v;
    return parser.parse_sax(buf, v, true);
}

inline Error validate(std::string_view json, const Options& opt = {}) noexcept {
    detail::NullVisitor v;
    return parse_sax(json, v, opt);
}

namespace detail {
// Validates buf against RFC 8259 and fills parser.index in a single Stage 1 pass (SIMD).
inline Error validate_and_scan(Parser& parser, const PaddedBuffer& buf) noexcept {
#if !HYPERJSON_ISA_SCALAR
    const char* data = buf.data();
    const size_t len = buf.size();
    parser.index.data = data;
    parser.index.len = len;
    const size_t words = (len + 63) / 64;
    parser.index.num_words = words;
    if (HYPERJSON_UNLIKELY(parser.index.struct_masks.size() < words + 4)) {
        parser.index.struct_masks.resize(words + 4);
    }
    if (HYPERJSON_UNLIKELY(len == 0)) return Error::UnexpectedEnd;
    NullVisitor v;
    Options opt;
    opt.validate_utf8 = true;
    return sax_run<NullVisitor, false, true>(data, len, v, opt, parser.index.struct_masks.data());
#else
    const Error v = validate(parser, buf);
    if (v != Error::Ok) return v;
    return parser.scan(buf);
#endif
}
}  // namespace detail

} // namespace hyperjson
