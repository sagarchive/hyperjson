#pragma once
/**
 * hyperjson_serde.hpp — read JSON straight into C++ structs and write structs back.
 *
 *   struct User  { int64_t id; std::string name; std::optional<std::string> email; };
 *   struct Tweet { uint64_t id; std::string text; double score; std::vector<std::string> tags; User user; };
 *   HYPERJSON_FIELDS(User, id, name, email)           // once, in the struct's namespace
 *   HYPERJSON_FIELDS(Tweet, id, text, score, tags, user)
 *
 *   Tweet t;
 *   hyperjson::Error e = hyperjson::from_json(text, t);   // unknown members are skipped in O(1) each
 *   std::string out = hyperjson::to_json(t);
 *
 * Supported members: bool, integers (range checked), float / double, std::string, std::optional<T>,
 * std::vector<T>, std::array<T, N>, std::map / std::unordered_map with string keys, std::unique_ptr<T>,
 * registered structs. JSON null gives an empty optional / null pointer. A member missing from the JSON keeps
 * its value (set SerdeOptions::require_all_fields to make that an error).
 */
#include "hyperjson_dom.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <tuple>
#include <unordered_map>

namespace hyperjson {

struct SerdeOptions {
    bool require_all_fields = false;   // a registered member that is not std::optional must appear
    bool deny_unknown_fields = false;  // a member of the JSON that is not registered is an error
};

namespace detail {
template <class C, class M>
struct Field {
    const char* name;
    M C::*ptr;
};
template <class C, class M>
constexpr Field<C, M> make_field(const char* name, M C::*ptr) { return {name, ptr}; }
}  // namespace detail

// Argument counting and mapping for HYPERJSON_FIELDS (up to 32 members).
#define HJ_EXPAND(x) x
#define HJ_GET_MACRO(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, _14, _15, _16, _17, _18, _19, _20, _21, _22, _23, _24, _25, _26, _27, _28, _29, _30, _31, _32, NAME, ...) NAME
#define HJ_FE_1(F, T, x) F(T, x)
#define HJ_FE_2(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_1(F, T, __VA_ARGS__))
#define HJ_FE_3(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_2(F, T, __VA_ARGS__))
#define HJ_FE_4(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_3(F, T, __VA_ARGS__))
#define HJ_FE_5(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_4(F, T, __VA_ARGS__))
#define HJ_FE_6(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_5(F, T, __VA_ARGS__))
#define HJ_FE_7(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_6(F, T, __VA_ARGS__))
#define HJ_FE_8(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_7(F, T, __VA_ARGS__))
#define HJ_FE_9(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_8(F, T, __VA_ARGS__))
#define HJ_FE_10(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_9(F, T, __VA_ARGS__))
#define HJ_FE_11(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_10(F, T, __VA_ARGS__))
#define HJ_FE_12(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_11(F, T, __VA_ARGS__))
#define HJ_FE_13(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_12(F, T, __VA_ARGS__))
#define HJ_FE_14(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_13(F, T, __VA_ARGS__))
#define HJ_FE_15(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_14(F, T, __VA_ARGS__))
#define HJ_FE_16(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_15(F, T, __VA_ARGS__))
#define HJ_FE_17(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_16(F, T, __VA_ARGS__))
#define HJ_FE_18(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_17(F, T, __VA_ARGS__))
#define HJ_FE_19(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_18(F, T, __VA_ARGS__))
#define HJ_FE_20(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_19(F, T, __VA_ARGS__))
#define HJ_FE_21(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_20(F, T, __VA_ARGS__))
#define HJ_FE_22(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_21(F, T, __VA_ARGS__))
#define HJ_FE_23(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_22(F, T, __VA_ARGS__))
#define HJ_FE_24(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_23(F, T, __VA_ARGS__))
#define HJ_FE_25(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_24(F, T, __VA_ARGS__))
#define HJ_FE_26(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_25(F, T, __VA_ARGS__))
#define HJ_FE_27(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_26(F, T, __VA_ARGS__))
#define HJ_FE_28(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_27(F, T, __VA_ARGS__))
#define HJ_FE_29(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_28(F, T, __VA_ARGS__))
#define HJ_FE_30(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_29(F, T, __VA_ARGS__))
#define HJ_FE_31(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_30(F, T, __VA_ARGS__))
#define HJ_FE_32(F, T, x, ...) F(T, x), HJ_EXPAND(HJ_FE_31(F, T, __VA_ARGS__))
#define HJ_FIELD(T, x) ::hyperjson::detail::make_field(#x, &T::x)
#define HJ_MAP(F, T, ...) HJ_EXPAND(HJ_GET_MACRO(__VA_ARGS__, HJ_FE_32, HJ_FE_31, HJ_FE_30, HJ_FE_29, HJ_FE_28, HJ_FE_27, HJ_FE_26, HJ_FE_25, HJ_FE_24, HJ_FE_23, HJ_FE_22, HJ_FE_21, HJ_FE_20, HJ_FE_19, HJ_FE_18, HJ_FE_17, HJ_FE_16, HJ_FE_15, HJ_FE_14, HJ_FE_13, HJ_FE_12, HJ_FE_11, HJ_FE_10, HJ_FE_9, HJ_FE_8, HJ_FE_7, HJ_FE_6, HJ_FE_5, HJ_FE_4, HJ_FE_3, HJ_FE_2, HJ_FE_1)(F, T, __VA_ARGS__))

// Registers the members of T (a struct or class with accessible data members). Put it in T's namespace.
#define HYPERJSON_FIELDS(T, ...) \
    constexpr auto hyperjson_fields(const T*) { return std::make_tuple(HJ_MAP(HJ_FIELD, T, __VA_ARGS__)); }

namespace detail {

template <class T> concept Registered = requires { hyperjson_fields(static_cast<const T*>(nullptr)); };
template <class T> struct IsOptional : std::false_type {};
template <class T> struct IsOptional<std::optional<T>> : std::true_type {};
template <class T> struct IsVector : std::false_type {};
template <class T, class A> struct IsVector<std::vector<T, A>> : std::true_type {};
template <class T> struct IsArray : std::false_type {};
template <class T, size_t N> struct IsArray<std::array<T, N>> : std::true_type {};
template <class T> struct IsMap : std::false_type {};
template <class V, class C, class A> struct IsMap<std::map<std::string, V, C, A>> : std::true_type {};
template <class V, class H, class E, class A> struct IsMap<std::unordered_map<std::string, V, H, E, A>> : std::true_type {};
template <class T> struct IsUnique : std::false_type {};
template <class T, class D> struct IsUnique<std::unique_ptr<T, D>> : std::true_type {};

template <class T>
Error read_value(const Value& v, T& out, const SerdeOptions& so);

template <class T>
Error read_integer(const Value& v, T& out) {
    if constexpr (std::is_signed_v<T>) {
        int64_t x;
        Error e = v.get_int64(x);
        if (e != Error::Ok) return e == Error::NumberOverflow ? Error::NumberOverflow : Error::TypeMismatch;
        if (x < static_cast<int64_t>(std::numeric_limits<T>::min()) || x > static_cast<int64_t>(std::numeric_limits<T>::max())) return Error::NumberOverflow;
        out = static_cast<T>(x);
    } else {
        uint64_t x;
        Error e = v.get_uint64(x);
        if (e != Error::Ok) return e == Error::NumberOverflow ? Error::NumberOverflow : Error::TypeMismatch;
        if (x > static_cast<uint64_t>(std::numeric_limits<T>::max())) return Error::NumberOverflow;
        out = static_cast<T>(x);
    }
    return Error::Ok;
}

template <class T>
Error read_value(const Value& v, T& out, const SerdeOptions& so) {
    if constexpr (std::is_same_v<T, bool>) {
        return v.get_bool(out);
    } else if constexpr (std::is_integral_v<T>) {
        return read_integer<T>(v, out);
    } else if constexpr (std::is_floating_point_v<T>) {
        double d;
        const Error e = v.get_double(d);
        if (e == Error::Ok) out = static_cast<T>(d);
        return e;
    } else if constexpr (std::is_same_v<T, std::string>) {
        std::string_view s;
        const Error e = v.get_string(s);
        if (e == Error::Ok) out.assign(s.data(), s.size());
        return e;
    } else if constexpr (IsOptional<T>::value) {
        if (v.is_null()) { out.reset(); return Error::Ok; }
        out.emplace();
        return read_value(v, *out, so);
    } else if constexpr (IsUnique<T>::value) {
        if (v.is_null()) { out.reset(); return Error::Ok; }
        out = std::make_unique<typename T::element_type>();
        return read_value(v, *out, so);
    } else if constexpr (IsVector<T>::value) {
        if (!v.is_array()) return Error::TypeMismatch;
        out.clear();
        out.reserve(v.size());
        for (Value e : v.array()) {
            out.emplace_back();
            if (Error r = read_value(e, out.back(), so); r != Error::Ok) return r;
        }
        return Error::Ok;
    } else if constexpr (IsArray<T>::value) {
        if (!v.is_array() || v.size() != out.size()) return Error::TypeMismatch;
        size_t i = 0;
        for (Value e : v.array()) if (Error r = read_value(e, out[i++], so); r != Error::Ok) return r;
        return Error::Ok;
    } else if constexpr (IsMap<T>::value) {
        if (!v.is_object()) return Error::TypeMismatch;
        out.clear();
        for (Member m : v.object()) {
            typename T::mapped_type item{};
            if (Error r = read_value(m.value, item, so); r != Error::Ok) return r;
            out.insert_or_assign(std::string(m.key), std::move(item));
        }
        return Error::Ok;
    } else if constexpr (Registered<T>) {
        if (!v.is_object()) return Error::TypeMismatch;
        constexpr auto fields = hyperjson_fields(static_cast<const T*>(nullptr));
        constexpr size_t N = std::tuple_size_v<std::remove_const_t<decltype(fields)>>;
        uint64_t seen = 0;
        for (Member m : v.object()) {
            bool matched = false;
            size_t idx = 0;
            Error err = Error::Ok;
            [&]<size_t... I>(std::index_sequence<I...>) {
                (([&](const auto& fld) {
                    if (!matched && m.key.size() == std::strlen(fld.name) && std::memcmp(m.key.data(), fld.name, m.key.size()) == 0) {
                        matched = true;
                        idx = I;
                        err = read_value(m.value, out.*(fld.ptr), so);
                    }
                }(std::get<I>(fields))), ...);
            }(std::make_index_sequence<N>{});
            if (matched) {
                if (err != Error::Ok) return err;
                if (idx < 64) seen |= 1ULL << idx;
            } else if (so.deny_unknown_fields) {
                return Error::KeyNotFound;
            }
        }
        if (so.require_all_fields) {
            Error err = Error::Ok;
            size_t i = 0;
            std::apply([&](const auto&... f) {
                (([&](const auto& fld) {
                    using M = std::remove_reference_t<decltype(out.*(fld.ptr))>;
                    if (i < 64 && !(seen & (1ULL << i)) && !IsOptional<M>::value && !IsUnique<M>::value) err = Error::KeyNotFound;
                    ++i;
                }(f)), ...);
            }, fields);
            return err;
        }
        return Error::Ok;
    } else {
        static_assert(sizeof(T) == 0, "hyperjson serde: unsupported member type (register structs with HYPERJSON_FIELDS)");
    }
}

template <class T>
void write_value(Writer& w, const T& v);

template <class T>
void write_value(Writer& w, const T& v) {
    if constexpr (std::is_same_v<T, bool>) {
        w.boolean(v);
    } else if constexpr (std::is_integral_v<T>) {
        if constexpr (std::is_signed_v<T>) w.int64(static_cast<int64_t>(v)); else w.uint64(static_cast<uint64_t>(v));
    } else if constexpr (std::is_floating_point_v<T>) {
        w.real(static_cast<double>(v));
    } else if constexpr (std::is_same_v<T, std::string>) {
        w.string(v);
    } else if constexpr (IsOptional<T>::value) {
        if (v) write_value(w, *v); else w.null();
    } else if constexpr (IsUnique<T>::value) {
        if (v) write_value(w, *v); else w.null();
    } else if constexpr (IsVector<T>::value || IsArray<T>::value) {
        w.begin_array();
        for (const auto& e : v) write_value(w, e);
        w.end_array();
    } else if constexpr (IsMap<T>::value) {
        w.begin_object();
        for (const auto& [k, e] : v) { w.key(k); write_value(w, e); }
        w.end_object();
    } else if constexpr (Registered<T>) {
        w.begin_object();
        std::apply([&](const auto&... f) { ((w.key(f.name), write_value(w, v.*(f.ptr))), ...); }, hyperjson_fields(static_cast<const T*>(nullptr)));
        w.end_object();
    } else {
        static_assert(sizeof(T) == 0, "hyperjson serde: unsupported member type (register structs with HYPERJSON_FIELDS)");
    }
}

// ---------------------------------------------------------------------------------------
// Direct compact serializer for to_json (default WriteOptions): writes straight into a
// growable buffer with compile-time pre-escaped field prefixes (`{"k":` / `,"k":`),
// shared adaptive Dragonbox state, and register-held write cursor. Output is byte-for-byte
// identical to Writer(opt); non-default options fall back to Writer.
// ---------------------------------------------------------------------------------------
struct SerdeOut {
    char* base = nullptr;
    char* p = nullptr;
    char* cap_end = nullptr;   // base + cap - 64: always >= 64 bytes of slack past cap_end
    size_t cap = 0;
    uint32_t fp_miss = 0;
    Error err = Error::Ok;

    SerdeOut() = default;
    ~SerdeOut() { std::free(base); }
    SerdeOut(const SerdeOut&) = delete;
    SerdeOut& operator=(const SerdeOut&) = delete;

    HYPERJSON_NOINLINE bool grow(size_t need) noexcept {
        const size_t used = static_cast<size_t>(p - base);
        size_t ncap = cap ? cap * 2 : 512;
        const size_t min_cap = used + need + 128;
        if (ncap < min_cap) {
            ncap = min_cap + (min_cap >> 2);
            if (ncap < min_cap) ncap = min_cap;
        }
        char* nb = static_cast<char*>(std::realloc(base, ncap));
        if (HYPERJSON_UNLIKELY(!nb)) { err = Error::OutOfMemory; return false; }
        base = nb;
        p = nb + used;
        cap = ncap;
        cap_end = nb + ncap - 64;
        return true;
    }

    HYPERJSON_INLINE bool init(size_t est) noexcept {
        const size_t ncap = est < 512 ? 512 : est;
        char* nb = static_cast<char*>(std::malloc(ncap));
        if (HYPERJSON_UNLIKELY(!nb)) { err = Error::OutOfMemory; return false; }
        base = nb;
        p = nb;
        cap = ncap;
        cap_end = nb + ncap - 64;
        return true;
    }

    HYPERJSON_INLINE bool ensure(size_t need) noexcept {
        if (HYPERJSON_LIKELY(static_cast<size_t>(cap_end - p) >= need)) return true;
        return grow(need);
    }
};

struct SerdeKeyPat {
    char b[64] = {};
    uint8_t n = 0;   // 0 means name needs runtime escaping or > 56 bytes
};

template <class M>
constexpr size_t serde_member_static_max() noexcept {
    if constexpr (std::is_same_v<M, bool>) return 8;
    else if constexpr (std::is_integral_v<M>) return 28;
    else if constexpr (std::is_floating_point_v<M>) return 64;
    else if constexpr (IsOptional<M>::value) {
        using V = typename M::value_type;
        if constexpr (std::is_arithmetic_v<V>) return serde_member_static_max<V>();
        else return 8;
    } else return 8;
}

template <class M>
constexpr size_t serde_est_bytes() noexcept {
    if constexpr (std::is_same_v<M, bool>) return 6;
    else if constexpr (std::is_integral_v<M>) return 12;
    else if constexpr (std::is_floating_point_v<M>) return 20;
    else if constexpr (std::is_same_v<M, std::string>) return 24;
    else if constexpr (IsOptional<M>::value || IsUnique<M>::value) return 24;
    else if constexpr (IsArray<M>::value) return std::tuple_size_v<M> * 16 + 4;
    else if constexpr (IsVector<M>::value || IsMap<M>::value) return 64;
    else if constexpr (Registered<M>) {
        constexpr auto f = hyperjson_fields(static_cast<const M*>(nullptr));
        constexpr size_t N = std::tuple_size_v<std::remove_cvref_t<decltype(f)>>;
        return N * 26 + 4;
    } else return 16;
}

template <class T>
size_t estimate_json_size(const T& v) noexcept {
    if constexpr (IsVector<T>::value) {
        using E = typename T::value_type;
        const size_t n = v.size();
        const size_t per = serde_est_bytes<E>() + 2;
        if (n > (size_t{1} << 29) / per) return size_t{1} << 29;
        return n * per + 128;
    } else if constexpr (std::is_same_v<T, std::string>) {
        return v.size() + 128;
    } else {
        return serde_est_bytes<T>() + 128;
    }
}

template <class S>
struct SerdeWriteMeta {
    static constexpr auto kFields = hyperjson_fields(static_cast<const S*>(nullptr));
    static constexpr size_t N = std::tuple_size_v<std::remove_cvref_t<decltype(kFields)>>;

    static constexpr std::array<SerdeKeyPat, N> kKeyPat = []<size_t... I>(std::index_sequence<I...>) {
        std::array<SerdeKeyPat, N> r{};
        auto one = [](SerdeKeyPat& kp, const char* name, bool first) {
            size_t len = 0;
            while (name[len]) {
                const uint8_t c = static_cast<uint8_t>(name[len]);
                if (c < 0x20 || c == '"' || c == '\\') return;
                ++len;
            }
            if (len > 56) return;
            kp.b[0] = first ? '{' : ',';
            kp.b[1] = '"';
            for (size_t k = 0; k < len; ++k) kp.b[2 + k] = name[k];
            kp.b[2 + len] = '"';
            kp.b[3 + len] = ':';
            kp.n = static_cast<uint8_t>(len + 4);
        };
        (one(r[I], std::get<I>(kFields).name, I == 0), ...);
        return r;
    }(std::make_index_sequence<N>{});

    static constexpr bool kAllCleanKeys = []<size_t... I>(std::index_sequence<I...>) {
        return ((kKeyPat[I].n != 0) && ...);
    }(std::make_index_sequence<N>{});

    static constexpr bool kAllFixed = kAllCleanKeys && []<size_t... I>(std::index_sequence<I...>) {
        return (std::is_arithmetic_v<std::remove_cvref_t<decltype(std::declval<const S&>().*(std::get<I>(kFields).ptr))>> && ...);
    }(std::make_index_sequence<N>{});

    static constexpr size_t kStaticBytes = 8 + []<size_t... I>(std::index_sequence<I...>) {
        return ((static_cast<size_t>(kKeyPat[I].n ? kKeyPat[I].n : 8) +
                 serde_member_static_max<std::remove_cvref_t<decltype(std::declval<const S&>().*(std::get<I>(kFields).ptr))>>()) + ... + 0);
    }(std::make_index_sequence<N>{});
};

template <SerdeKeyPat KP>
HYPERJSON_INLINE char* put_serde_key(char* p) noexcept {
    if constexpr (KP.n <= 8) std::memcpy(p, KP.b, 8);
    else if constexpr (KP.n <= 16) std::memcpy(p, KP.b, 16);
    else if constexpr (KP.n <= 32) std::memcpy(p, KP.b, 32);
    else std::memcpy(p, KP.b, KP.n);
    return p + KP.n;
}

HYPERJSON_INLINE char* put_serde_bool(char* p, bool b) noexcept {
    static constexpr char kLit[2][8] = {{'f', 'a', 'l', 's', 'e'}, {'t', 'r', 'u', 'e'}};
    static constexpr uint8_t kLen[2] = {5, 4};
    std::memcpy(p, kLit[b], 8);
    return p + kLen[b];
}

template <class M>
HYPERJSON_INLINE char* put_serde_arith(char* p, uint32_t& fp_miss, Error& err, M v) noexcept {
    if constexpr (std::is_same_v<M, bool>) {
        return put_serde_bool(p, v);
    } else if constexpr (std::is_integral_v<M>) {
        if constexpr (std::is_signed_v<M>) return write_i64(static_cast<int64_t>(v), p);
        else return write_u64(static_cast<uint64_t>(v), p);
    } else {
        const double d = static_cast<double>(v);
        if (HYPERJSON_UNLIKELY(!std::isfinite(d))) { err = Error::NumberOverflow; return p; }
        const DoubleRes dr = write_double_adaptive(d, p, fp_miss);
        fp_miss = dr.fp_miss;
        return dr.end;
    }
}

template <class S>
HYPERJSON_INLINE char* write_fixed_struct_unchecked(char* p, uint32_t& fp_miss, Error& err, const S& v) noexcept {
    using Meta = SerdeWriteMeta<S>;
    if constexpr (Meta::N == 0) {
        p[0] = '{'; p[1] = '}';
        return p + 2;
    } else {
        [&]<size_t... I>(std::index_sequence<I...>) {
            (([&] {
                if (HYPERJSON_UNLIKELY(err != Error::Ok)) return;
                p = put_serde_key<Meta::kKeyPat[I]>(p);
                p = put_serde_arith(p, fp_miss, err, v.*(std::get<I>(Meta::kFields).ptr));
            }()), ...);
        }(std::make_index_sequence<Meta::N>{});
        *p++ = '}';
        return p;
    }
}

template <class T> struct IsOptArith : std::false_type {};
template <class T> struct IsOptArith<std::optional<T>> : std::bool_constant<std::is_arithmetic_v<T>> {};
template <class T> struct IsOptString : std::false_type {};
template <> struct IsOptString<std::optional<std::string>> : std::true_type {};
template <class T> struct IsIntVector : std::false_type {};
template <class T, class A> struct IsIntVector<std::vector<T, A>> : std::bool_constant<std::is_integral_v<T> && !std::is_same_v<T, bool>> {};
template <class T> struct IsFixedRegStruct : std::false_type {};
template <Registered T> struct IsFixedRegStruct<T> : std::bool_constant<SerdeWriteMeta<T>::kAllFixed> {};

template <class T>
void write_direct(SerdeOut& o, const T& v);

template <class S>
HYPERJSON_INLINE void write_direct_struct(SerdeOut& o, const S& v) {
    using Meta = SerdeWriteMeta<S>;
    if constexpr (Meta::N == 0) {
        if (!o.ensure(2)) return;
        o.p[0] = '{'; o.p[1] = '}'; o.p += 2;
        return;
    } else if constexpr (Meta::kAllFixed) {
        if (!o.ensure(Meta::kStaticBytes)) return;
        o.p = write_fixed_struct_unchecked(o.p, o.fp_miss, o.err, v);
        return;
    } else {
        if (!o.ensure(Meta::kStaticBytes)) return;
        char* p = o.p;
        uint32_t fp_miss = o.fp_miss;
        auto emit_str = [&](const std::string& s) HYPERJSON_LAMBDA_INLINE -> bool {
            const size_t sn = s.size();
            const size_t need = sn * 6 + Meta::kStaticBytes + 8;
            if (HYPERJSON_UNLIKELY(static_cast<size_t>(o.cap_end - p) < need)) {
                o.p = p;
                if (!o.grow(need)) return false;
                p = o.p;
            }
            *p++ = '"';
            p = escape_body<false, false>(s.data(), sn, p);
            *p++ = '"';
            return true;
        };
        [&]<size_t... I>(std::index_sequence<I...>) {
            (([&] {
                if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
                constexpr SerdeKeyPat kp = Meta::kKeyPat[I];
                if constexpr (kp.n != 0) {
                    p = put_serde_key<kp>(p);
                } else {
                    const char* nm = std::get<I>(Meta::kFields).name;
                    const size_t kn = std::strlen(nm);
                    const size_t need = kn * 6 + Meta::kStaticBytes + 8;
                    if (HYPERJSON_UNLIKELY(static_cast<size_t>(o.cap_end - p) < need)) {
                        o.p = p;
                        if (!o.grow(need)) return;
                        p = o.p;
                    }
                    *p++ = I == 0 ? '{' : ',';
                    *p++ = '"';
                    p = escape_body<false, false>(nm, kn, p);
                    *p++ = '"';
                    *p++ = ':';
                }
                const auto& m = v.*(std::get<I>(Meta::kFields).ptr);
                using M = std::remove_cvref_t<decltype(m)>;
                if constexpr (std::is_arithmetic_v<M>) {
                    p = put_serde_arith(p, fp_miss, o.err, m);
                } else if constexpr (std::is_same_v<M, std::string>) {
                    (void)emit_str(m);
                } else if constexpr (IsOptArith<M>::value) {
                    if (!m) { std::memcpy(p, "null", 4); p += 4; }
                    else p = put_serde_arith(p, fp_miss, o.err, *m);
                } else if constexpr (IsOptString<M>::value) {
                    if (!m) { std::memcpy(p, "null", 4); p += 4; }
                    else (void)emit_str(*m);
                } else if constexpr (IsFixedRegStruct<M>::value) {
                    constexpr size_t need = SerdeWriteMeta<M>::kStaticBytes + Meta::kStaticBytes;
                    if (HYPERJSON_UNLIKELY(static_cast<size_t>(o.cap_end - p) < need)) {
                        o.p = p;
                        if (!o.grow(need)) return;
                        p = o.p;
                    }
                    p = write_fixed_struct_unchecked(p, fp_miss, o.err, m);
                } else if constexpr (IsIntVector<M>::value) {
                    const size_t vn = m.size();
                    *p++ = '[';
                    if (vn > 0) {
                        size_t k = 0;
                        while (k < vn) {
                            const size_t chunk = (vn - k) < 64 ? (vn - k) : 64;
                            const size_t need = chunk * 24 + Meta::kStaticBytes + 8;
                            if (HYPERJSON_UNLIKELY(static_cast<size_t>(o.cap_end - p) < need)) {
                                o.p = p;
                                if (!o.grow(need)) return;
                                p = o.p;
                            }
                            const size_t end_k = k + chunk;
                            if (k == 0) {
                                p = put_serde_arith(p, fp_miss, o.err, m[0]);
                                k = 1;
                            }
                            for (; k < end_k; ++k) {
                                *p++ = ',';
                                p = put_serde_arith(p, fp_miss, o.err, m[k]);
                            }
                        }
                    }
                    *p++ = ']';
                } else {
                    o.p = p;
                    o.fp_miss = fp_miss;
                    write_direct(o, m);
                    if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
                    if (!o.ensure(Meta::kStaticBytes)) return;
                    p = o.p;
                    fp_miss = o.fp_miss;
                }
            }()), ...);
        }(std::make_index_sequence<Meta::N>{});
        if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
        *p++ = '}';
        o.p = p;
        o.fp_miss = fp_miss;
    }
}

template <class T>
void write_direct(SerdeOut& o, const T& v) {
    if constexpr (std::is_arithmetic_v<T>) {
        if (!o.ensure(64)) return;
        o.p = put_serde_arith(o.p, o.fp_miss, o.err, v);
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (!o.ensure(v.size() * 6 + 4)) return;
        char* p = o.p;
        *p++ = '"';
        p = escape_body<false, false>(v.data(), v.size(), p);
        *p++ = '"';
        o.p = p;
    } else if constexpr (IsOptional<T>::value || IsUnique<T>::value) {
        if (v) { write_direct(o, *v); }
        else { if (!o.ensure(4)) return; std::memcpy(o.p, "null", 4); o.p += 4; }
    } else if constexpr (IsVector<T>::value || IsArray<T>::value) {
        using E = typename T::value_type;
        const size_t n = v.size();
        if (n == 0) {
            if (!o.ensure(2)) return;
            o.p[0] = '['; o.p[1] = ']'; o.p += 2;
            return;
        }
        if constexpr (std::is_arithmetic_v<E>) {
            if (!o.ensure(2)) return;
            *o.p++ = '[';
            size_t i = 0;
            while (i < n) {
                const size_t chunk = (n - i) < 64 ? (n - i) : 64;
                if (!o.ensure(chunk * 64 + 4)) return;
                char* p = o.p;
                uint32_t fp_miss = o.fp_miss;
                const size_t end_i = i + chunk;
                if (i == 0) {
                    p = put_serde_arith(p, fp_miss, o.err, static_cast<E>(v[0]));
                    i = 1;
                }
                for (; i < end_i; ++i) {
                    if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
                    *p++ = ',';
                    p = put_serde_arith(p, fp_miss, o.err, static_cast<E>(v[i]));
                }
                o.p = p;
                o.fp_miss = fp_miss;
                if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
            }
            *o.p++ = ']';
        } else if constexpr (IsFixedRegStruct<E>::value) {
            using Meta = SerdeWriteMeta<E>;
            if (!o.ensure(2)) return;
            *o.p++ = '[';
            size_t i = 0;
            while (i < n) {
                const size_t chunk = (n - i) < 64 ? (n - i) : 64;
                if (!o.ensure(chunk * (Meta::kStaticBytes + 1) + 4)) return;
                char* p = o.p;
                uint32_t fp_miss = o.fp_miss;
                const size_t end_i = i + chunk;
                if (i == 0) {
                    p = write_fixed_struct_unchecked(p, fp_miss, o.err, v[0]);
                    i = 1;
                }
                for (; i < end_i; ++i) {
                    if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
                    *p++ = ',';
                    p = write_fixed_struct_unchecked(p, fp_miss, o.err, v[i]);
                }
                o.p = p;
                o.fp_miss = fp_miss;
                if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
            }
            *o.p++ = ']';
        } else {
            if (!o.ensure(2)) return;
            *o.p++ = '[';
            write_direct(o, v[0]);
            for (size_t i = 1; i < n; ++i) {
                if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
                if (!o.ensure(1)) return;
                *o.p++ = ',';
                write_direct(o, v[i]);
            }
            if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
            if (!o.ensure(1)) return;
            *o.p++ = ']';
        }
    } else if constexpr (IsMap<T>::value) {
        if (!o.ensure(2)) return;
        *o.p++ = '{';
        bool first = true;
        for (const auto& [k, e] : v) {
            if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
            if (!o.ensure(k.size() * 6 + 6)) return;
            char* p = o.p;
            if (!first) *p++ = ',';
            first = false;
            *p++ = '"';
            p = escape_body<false, false>(k.data(), k.size(), p);
            *p++ = '"';
            *p++ = ':';
            o.p = p;
            write_direct(o, e);
        }
        if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return;
        if (!o.ensure(1)) return;
        *o.p++ = '}';
    } else if constexpr (Registered<T>) {
        write_direct_struct(o, v);
    } else {
        static_assert(sizeof(T) == 0, "hyperjson serde: unsupported member type (register structs with HYPERJSON_FIELDS)");
    }
}


// ---------------------------------------------------------------------------------------
// Reading in one pass: the struct reader is a visitor of the validating parser, so the text is
// read once, with no tree and no second scan. Each C++ type gets a small table of handlers
// (TypeOps<T>); a container being filled is a Frame on a stack. Errors follow the tree path's
// order exactly: the parse error first, then the first error in document order, except that a
// std::array checks its length before its elements (element errors inside it are deferred).
// ---------------------------------------------------------------------------------------
// A field name in a padded slot, so up to 16 bytes compare with two loads and no call.
struct FieldName {
    char b[32] = {};
    size_t n = 0;
    const char* full = nullptr;  // for names of 32 bytes or more
};
// key must have 16 readable bytes (keys point into padded input, or into a scratch with room).
HYPERJSON_INLINE bool key_is(std::string_view key, const FieldName& f) noexcept {
    if (key.size() != f.n) return false;
    if (f.n >= sizeof f.b) return std::memcmp(key.data(), f.full, f.n) == 0;
    if (f.n <= 16) {
        const uint64_t lo = load_le64(key.data()) ^ load_le64(f.b);
        const uint64_t hi = load_le64(key.data() + 8) ^ load_le64(f.b + 8);
        const unsigned n = static_cast<unsigned>(f.n);
        const uint64_t mlo = n >= 8 ? ~0ULL : ((1ULL << (8 * n)) - 1);
        const uint64_t mhi = n <= 8 ? 0 : n >= 16 ? ~0ULL : ((1ULL << (8 * (n - 8))) - 1);
        return ((lo & mlo) | (hi & mhi)) == 0;
    }
    return std::memcmp(key.data(), f.b, f.n) == 0;
}

struct Fused;
struct Ev {
    enum Kind : uint8_t { Str, Int, UInt, Dbl, Bool, Null } k = Null;
    bool esc = false;
    bool b = false;
    std::string_view s{};
    int64_t i = 0;
    uint64_t u = 0;
    double d = 0;
};
struct Frame;
struct Target {
    void* obj = nullptr;
    Error (*scalar)(void*, const Ev&) = nullptr;            // a scalar arrives for obj
    Error (*begin)(void*, bool object, Fused&) = nullptr;   // a container opens for obj
};
struct FrameOps {
    Error (*key)(Frame&, std::string_view key, Fused&);     // objects: choose the next value's target
    Target (*child)(Frame&, Fused&);                          // the target of the next value
    Error (*end)(Frame&);                                     // the container closes
};
struct Frame {
    void* obj = nullptr;
    const FrameOps* ops = nullptr;
    uint64_t seen = 0;   // structs: fields seen
    size_t next = 0;     // structs: field expected next; arrays: elements seen
    Target pending{};    // objects: the target chosen by the last key (obj == nullptr: skip it)
    Error deferred = Error::Ok;  // std::array: the first element error, reported if the length is right
    bool is_array_n = false;
    bool is_struct = false;   // the next value's target is `pending` (no call needed)
};

template <class T> struct TypeOps;
template <class T> HYPERJSON_INLINE Target target_of(T& obj) { return {&obj, &TypeOps<T>::scalar, &TypeOps<T>::begin}; }

struct Fused {
    Fused(const SerdeOptions& o, Target r) : so(o), root(r) { st.reserve(16); }
    const SerdeOptions& so;
    Target root;
    bool root_used = false;
    Error err = Error::Ok;
    size_t skip = 0;          // > 0: inside a value being skipped (container depth)
    bool skip_next = false;   // the next value is skipped (an unknown member)
    std::vector<Frame> st;   // trivially copyable frames: a push is a few stores
    std::string scratch;
    std::string map_key;

    // The target of the value that is starting, or nullptr target for "skip it".
    HYPERJSON_INLINE Target value_target() {
        if (st.empty()) { if (root_used) return {}; root_used = true; return root; }
        Frame& f = st.back();
        if (f.is_struct) return f.pending;
        return f.ops->child(f, *this);
    }
    // An error at the current depth: inside a std::array it is deferred and the rest of that
    // element is skipped; otherwise reading stops (the parser still validates the rest).
    void fail(Error e, size_t entered) {
        for (size_t k = st.size(); k-- > 0;) {
            if (st[k].is_array_n) {
                if (st[k].deferred == Error::Ok) st[k].deferred = e;
                // drop the frames above the array; skip what is left of the element
                skip = entered + (st.size() - k - 1);
                st.resize(k + 1);
                return;
            }
        }
        err = e;
    }
    HYPERJSON_INLINE bool idle() const { return err != Error::Ok; }
    HYPERJSON_INLINE void scalar(const Ev& e) {
        if (idle()) return;
        if (skip) return;
        if (skip_next) { skip_next = false; return; }
        const Target t = value_target();
        if (!t.obj) return;
        if (Error r = t.scalar(t.obj, e); r != Error::Ok) fail(r, 0);
    }
    HYPERJSON_INLINE void begin(bool object) {
        if (idle()) return;
        if (skip) { ++skip; return; }
        if (skip_next) { skip_next = false; skip = 1; return; }
        const Target t = value_target();
        if (!t.obj) { skip = 1; return; }
        if (Error r = t.begin(t.obj, object, *this); r != Error::Ok) fail(r, 1);
    }
    HYPERJSON_INLINE void end() {
        if (idle()) return;
        if (skip) { --skip; return; }
        Frame& f = st.back();
        const Error r = f.ops->end(f);
        st.pop_back();
        if (r != Error::Ok) fail(r, 0);
    }

    // the SAX interface (typed numbers, string escape flags)
    HYPERJSON_INLINE void on_object_begin() { begin(true); }
    HYPERJSON_INLINE void on_array_begin() { begin(false); }
    HYPERJSON_INLINE void on_object_end() { end(); }
    HYPERJSON_INLINE void on_array_end() { end(); }
    HYPERJSON_INLINE void on_key(std::string_view k, bool esc) {
        if (idle() || skip) return;
        if (esc) {
            scratch.resize(k.size() + 16);   // room for the 16-byte compares in key_is
            scratch.resize(unescape(k, scratch.data()));
            scratch.reserve(scratch.size() + 16);
            k = scratch;
        }
        Frame& f = st.back();
        if (Error r = f.ops->key(f, k, *this); r != Error::Ok) fail(r, 0);
    }
    HYPERJSON_INLINE void on_string(std::string_view v, bool esc) { Ev e; e.k = Ev::Str; e.s = v; e.esc = esc; scalar(e); }
    HYPERJSON_INLINE void on_int64(int64_t v, const char*) { Ev e; e.k = Ev::Int; e.i = v; scalar(e); }
    HYPERJSON_INLINE void on_uint64(uint64_t v, const char*) { Ev e; e.k = Ev::UInt; e.u = v; scalar(e); }
    HYPERJSON_INLINE void on_double(double v, const char*) { Ev e; e.k = Ev::Dbl; e.d = v; scalar(e); }
    HYPERJSON_INLINE void on_bool(bool v) { Ev e; e.k = Ev::Bool; e.b = v; scalar(e); }
    HYPERJSON_INLINE void on_null() { Ev e; scalar(e); }
};

// Containers --------------------------------------------------------------------------
template <class V>
struct VecFrame {
    static Error key(Frame&, std::string_view, Fused&) { return Error::Ok; }
    static Target child(Frame& f, Fused&) { auto& v = *static_cast<V*>(f.obj); v.emplace_back(); return target_of(v.back()); }
    static Error end(Frame&) { return Error::Ok; }
    static constexpr FrameOps ops{&key, &child, &end};
};
template <class A>
struct ArrFrame {
    static Error key(Frame&, std::string_view, Fused&) { return Error::Ok; }
    static Target child(Frame& f, Fused&) {
        auto& a = *static_cast<A*>(f.obj);
        const size_t i = f.next++;
        if (i >= a.size() || f.deferred != Error::Ok) return {};   // counted only
        return target_of(a[i]);
    }
    static Error end(Frame& f) {
        if (f.next != std::tuple_size_v<A>) return Error::TypeMismatch;
        return f.deferred;
    }
    static constexpr FrameOps ops{&key, &child, &end};
};
template <class M>
struct MapFrame {
    // The key waits in fu.map_key: the value it names starts with the very next event, before
    // any nested container could set another one.
    static Error key(Frame&, std::string_view k, Fused& fu) { fu.map_key.assign(k.data(), k.size()); return Error::Ok; }
    static Target child(Frame& f, Fused& fu) {
        auto& m = *static_cast<M*>(f.obj);
        auto& slot = m[fu.map_key];
        slot = typename M::mapped_type{};   // a repeated key starts from a fresh value, as insert_or_assign does
        return target_of(slot);
    }
    static Error end(Frame&) { return Error::Ok; }
    static constexpr FrameOps ops{&key, &child, &end};
};
template <class T>
struct StructFrame {
    // Compile-time tables: no function-local statics, so no thread-safe init guard per access.
    static constexpr auto kFields = hyperjson_fields(static_cast<const T*>(nullptr));
    static constexpr const auto& fields() { return kFields; }
    static constexpr size_t N = std::tuple_size_v<std::remove_cvref_t<decltype(kFields)>>;
    static constexpr std::array<FieldName, N> kNames = []<size_t... I>(std::index_sequence<I...>) {
        std::array<FieldName, N> r{};
        auto one = [](FieldName& f, const char* name) {
            f.full = name;
            while (name[f.n]) ++f.n;
            if (f.n < sizeof f.b) for (size_t i = 0; i < f.n; ++i) f.b[i] = name[i];
        };
        (one(r[I], std::get<I>(kFields).name), ...);
        return r;
    }(std::make_index_sequence<N>{});
    static constexpr const std::array<FieldName, N>& names() { return kNames; }
    static Error key(Frame& f, std::string_view k, Fused& fu) {
        const auto& nm = names();
        size_t idx = N;
        if (f.next < N && key_is(k, nm[f.next])) idx = f.next;
        else for (size_t i = 0; i < N; ++i) if (key_is(k, nm[i])) { idx = i; break; }
        if (idx == N) {
            if (fu.so.deny_unknown_fields) return Error::KeyNotFound;
            f.pending = {};
            fu.skip_next = true;
            return Error::Ok;
        }
        T& out = *static_cast<T*>(f.obj);
        [&]<size_t... I>(std::index_sequence<I...>) {
            ((I == idx ? (f.pending = target_of(out.*(std::get<I>(fields()).ptr)), 0) : 0), ...);
        }(std::make_index_sequence<N>{});
        if (idx < 64) f.seen |= 1ULL << idx;
        f.next = idx + 1;
        return Error::Ok;
    }
    static Target child(Frame& f, Fused&) { return f.pending; }
    static Error end(Frame&) { return Error::Ok; }
    static Error end_strict(Frame& f) {
        Error err = Error::Ok;
        T& out = *static_cast<T*>(f.obj);
        [&]<size_t... I>(std::index_sequence<I...>) {
            ((err = (err == Error::Ok && I < 64 && !(f.seen & (1ULL << I)) &&
                     !IsOptional<std::remove_reference_t<decltype(out.*(std::get<I>(fields()).ptr))>>::value &&
                     !IsUnique<std::remove_reference_t<decltype(out.*(std::get<I>(fields()).ptr))>>::value) ? Error::KeyNotFound : err), ...);
        }(std::make_index_sequence<N>{});
        return err;
    }
    static constexpr FrameOps ops{&key, &child, &end};
    static constexpr FrameOps ops_strict{&key, &child, &end_strict};
};

// Types ----------------------------------------------------------------------------------
template <class T>
struct TypeOps {
    HYPERJSON_INLINE static Error scalar(void* o, const Ev& e) {
        T& out = *static_cast<T*>(o);
        if constexpr (std::is_same_v<T, bool>) {
            if (e.k != Ev::Bool) return Error::TypeMismatch;
            out = e.b;
            return Error::Ok;
        } else if constexpr (std::is_integral_v<T>) {
            if constexpr (std::is_signed_v<T>) {
                if (e.k == Ev::UInt) return Error::NumberOverflow;
                if (e.k != Ev::Int) return Error::TypeMismatch;
                if (e.i < static_cast<int64_t>(std::numeric_limits<T>::min()) || e.i > static_cast<int64_t>(std::numeric_limits<T>::max())) return Error::NumberOverflow;
                out = static_cast<T>(e.i);
            } else {
                uint64_t u;
                if (e.k == Ev::UInt) u = e.u;
                else if (e.k == Ev::Int) { if (e.i < 0) return Error::NumberOverflow; u = static_cast<uint64_t>(e.i); }
                else return Error::TypeMismatch;
                if (u > static_cast<uint64_t>(std::numeric_limits<T>::max())) return Error::NumberOverflow;
                out = static_cast<T>(u);
            }
            return Error::Ok;
        } else if constexpr (std::is_floating_point_v<T>) {
            if (e.k == Ev::Int) out = static_cast<T>(static_cast<double>(e.i));
            else if (e.k == Ev::UInt) out = static_cast<T>(static_cast<double>(e.u));
            else if (e.k == Ev::Dbl) out = static_cast<T>(e.d);
            else return Error::TypeMismatch;
            return Error::Ok;
        } else if constexpr (std::is_same_v<T, std::string>) {
            if (e.k != Ev::Str) return Error::TypeMismatch;
            if (!e.esc) { out.assign(e.s.data(), e.s.size()); return Error::Ok; }
            out.resize(e.s.size());
            out.resize(unescape(e.s, out.data()));
            return Error::Ok;
        } else if constexpr (IsOptional<T>::value) {
            if (e.k == Ev::Null) { out.reset(); return Error::Ok; }
            out.emplace();
            return TypeOps<typename T::value_type>::scalar(&*out, e);
        } else if constexpr (IsUnique<T>::value) {
            if (e.k == Ev::Null) { out.reset(); return Error::Ok; }
            out = std::make_unique<typename T::element_type>();
            return TypeOps<typename T::element_type>::scalar(out.get(), e);
        } else {
            (void)out;
            return Error::TypeMismatch;   // a scalar where a container or struct is expected
        }
    }
    static Error begin(void* o, bool object, Fused& fu) {
        T& out = *static_cast<T*>(o);
        if constexpr (IsOptional<T>::value) {
            out.emplace();
            return TypeOps<typename T::value_type>::begin(&*out, object, fu);
        } else if constexpr (IsUnique<T>::value) {
            out = std::make_unique<typename T::element_type>();
            return TypeOps<typename T::element_type>::begin(out.get(), object, fu);
        } else if constexpr (IsVector<T>::value) {
            if (object) return Error::TypeMismatch;
            out.clear();
            Frame f;
            f.obj = &out;
            f.ops = &VecFrame<T>::ops;
            fu.st.push_back(f);
            return Error::Ok;
        } else if constexpr (IsArray<T>::value) {
            if (object) return Error::TypeMismatch;
            Frame f;
            f.obj = &out;
            f.ops = &ArrFrame<T>::ops;
            f.is_array_n = true;
            fu.st.push_back(f);
            return Error::Ok;
        } else if constexpr (IsMap<T>::value) {
            if (!object) return Error::TypeMismatch;
            out.clear();
            Frame f;
            f.obj = &out;
            f.ops = &MapFrame<T>::ops;
            fu.st.push_back(f);
            return Error::Ok;
        } else if constexpr (Registered<T>) {
            if (!object) return Error::TypeMismatch;
            Frame f;
            f.obj = &out;
            f.ops = fu.so.require_all_fields ? &StructFrame<T>::ops_strict : &StructFrame<T>::ops;
            f.is_struct = true;
            fu.st.push_back(f);
            return Error::Ok;
        } else if constexpr (std::is_arithmetic_v<T> || std::is_same_v<T, std::string>) {
            (void)out; (void)object; (void)fu;
            return Error::TypeMismatch;   // a container where a scalar is expected
        } else {
            static_assert(sizeof(T) == 0, "hyperjson serde: unsupported member type (register structs with HYPERJSON_FIELDS)");
        }
    }
};

// ---------------------------------------------------------------------------------------
// The common shape, specialized: a flat struct (every member a bool, number, string, or an
// optional of one), or a vector of them. The state is a few integers instead of a frame stack,
// and each value goes straight to its member's converter instead of through function
// pointers. Same events, same converters and the same first-error rule as Fused, so the result
// and the error are the same; every other shape uses Fused.
// ---------------------------------------------------------------------------------------
template <class M> struct FlatMember : std::bool_constant<std::is_arithmetic_v<M> || std::is_same_v<M, std::string>> {};
template <class M> struct FlatMember<std::optional<M>> : std::bool_constant<std::is_arithmetic_v<M> || std::is_same_v<M, std::string>> {};
template <class S> constexpr bool flat_struct() {
    if constexpr (Registered<S>) {
        using F = std::remove_cvref_t<decltype(hyperjson_fields(static_cast<const S*>(nullptr)))>;
        return []<size_t... I>(std::index_sequence<I...>) {
            return sizeof...(I) <= 64 &&
                   (FlatMember<std::remove_cvref_t<decltype(std::declval<S&>().*(std::get<I>(std::declval<F&>()).ptr))>>::value && ...);
        }(std::make_index_sequence<std::tuple_size_v<F>>{});
    } else {
        return false;
    }
}
template <class T> struct FlatRoot : std::bool_constant<flat_struct<T>()> { using S = T; static constexpr bool vec = false; };
template <class E, class A> struct FlatRoot<std::vector<E, A>> : std::bool_constant<flat_struct<E>()> { using S = E; static constexpr bool vec = true; };

template <class Root>
struct FlatFused {
    static constexpr bool kVec = FlatRoot<Root>::vec;
    using S = typename FlatRoot<Root>::S;
    using SF = StructFrame<S>;
    static constexpr size_t N = SF::N;
    static constexpr int kStructDepth = kVec ? 2 : 1;

    FlatFused(Root& r, const SerdeOptions& o) : root(r), so(o) {}
    Root& root;
    const SerdeOptions& so;
    S* cur = nullptr;
    Error err = Error::Ok;
    int depth = 0;           // containers open in the document (skipped ones excluded)
    int skip = 0;            // > 0: inside a skipped value, this many containers deep
    int field = -1;          // inside a struct: the member the next value fills; -1 none; -2 skip it
    size_t next = 0;         // the member expected next (declaration order is the usual one)
    uint64_t seen = 0;
    std::string scratch;

    HYPERJSON_INLINE bool idle() const { return err != Error::Ok; }
    HYPERJSON_INLINE void fail(Error e) { err = e; }
    HYPERJSON_INLINE void start_struct(S& s) { cur = &s; field = -1; next = 0; seen = 0; }

    template <class E>
    HYPERJSON_INLINE void put(const E& e) {   // a scalar for member `field`
        [&]<size_t... I>(std::index_sequence<I...>) {
            (void)((static_cast<size_t>(field) == I &&
                    (err = TypeOps<std::remove_reference_t<decltype(cur->*(std::get<I>(SF::kFields).ptr))>>::scalar(&(cur->*(std::get<I>(SF::kFields).ptr)), e), true)) || ...);
        }(std::make_index_sequence<N>{});
    }
    HYPERJSON_INLINE void scalar(const Ev& e) {
        if (idle() || skip) return;
        if (depth == kStructDepth) {
            if (field >= 0) put(e);
            field = -1;                         // an unknown member's scalar is just dropped
            return;
        }
        fail(Error::TypeMismatch);              // a scalar where the struct (or the array) should be
    }
    HYPERJSON_INLINE void begin(bool object) {
        if (idle()) return;
        if (skip) { ++skip; return; }
        if (depth == kStructDepth) {
            if (field == -2) { field = -1; skip = 1; return; }
            fail(Error::TypeMismatch);          // a container where a member's scalar should be
            return;
        }
        if constexpr (kVec) {
            if (depth == 0) {
                if (object) { fail(Error::TypeMismatch); return; }
                root.clear();
                depth = 1;
                return;
            }
            if (!object) { fail(Error::TypeMismatch); return; }   // an element that is not an object
            start_struct(root.emplace_back());
        } else {
            if (!object) { fail(Error::TypeMismatch); return; }
            start_struct(root);
        }
        depth = kStructDepth;
    }
    HYPERJSON_INLINE void end() {
        if (idle()) return;
        if (skip) { --skip; return; }
        if (depth == kStructDepth && so.require_all_fields) {
            bool missing = false;
            [&]<size_t... I>(std::index_sequence<I...>) {
                ((missing = missing || (I < 64 && !(seen & (1ULL << I)) &&
                                        !IsOptional<std::remove_reference_t<decltype(cur->*(std::get<I>(SF::kFields).ptr))>>::value)), ...);
            }(std::make_index_sequence<N>{});
            if (missing) { fail(Error::KeyNotFound); return; }
        }
        --depth;
    }

    HYPERJSON_INLINE void on_object_begin() { begin(true); }
    HYPERJSON_INLINE void on_array_begin() { begin(false); }
    HYPERJSON_INLINE void on_object_end() { end(); }
    HYPERJSON_INLINE void on_array_end() { end(); }
    HYPERJSON_INLINE void on_key(std::string_view k, bool esc) {
        if (idle() || skip) return;
        if (esc) {
            scratch.resize(k.size() + 16);      // room for the 16-byte compares in key_is
            scratch.resize(unescape(k, scratch.data()));
            scratch.reserve(scratch.size() + 16);
            k = scratch;
        }
        size_t idx = N;
        if (next < N && key_is(k, SF::kNames[next])) idx = next;
        else for (size_t i = 0; i < N; ++i) if (key_is(k, SF::kNames[i])) { idx = i; break; }
        if (idx == N) {
            if (so.deny_unknown_fields) { fail(Error::KeyNotFound); return; }
            field = -2;
            return;
        }
        field = static_cast<int>(idx);
        seen |= 1ULL << idx;
        next = idx + 1;
    }
    HYPERJSON_INLINE void on_string(std::string_view v, bool esc) { Ev e; e.k = Ev::Str; e.s = v; e.esc = esc; scalar(e); }
    HYPERJSON_INLINE void on_int64(int64_t v, const char*) { Ev e; e.k = Ev::Int; e.i = v; scalar(e); }
    HYPERJSON_INLINE void on_uint64(uint64_t v, const char*) { Ev e; e.k = Ev::UInt; e.u = v; scalar(e); }
    HYPERJSON_INLINE void on_double(double v, const char*) { Ev e; e.k = Ev::Dbl; e.d = v; scalar(e); }
    HYPERJSON_INLINE void on_bool(bool v) { Ev e; e.k = Ev::Bool; e.b = v; scalar(e); }
    HYPERJSON_INLINE void on_null() { Ev e; scalar(e); }
};

// ---------------------------------------------------------------------------------------
// Flat structs read straight from the text, with no events: a member's `"name":` is one
// compile-time memcmp and its value goes to the member's own parser. Anything else (members
// out of order, missing, repeated, with escaped or unknown keys, space before the colon, ...)
// drops, at the exact byte, into a general loop of the same single pass.
// This path only accepts what the validating parser accepts and fills the members the way the
// event reader does; on any failure from_json reruns the event reader, which owns the error codes.
// Bytes at or past `end` may be read (the input is padded or overreadable) but never count:
// every structural byte is checked against `end`.
// ---------------------------------------------------------------------------------------
struct KeyPat {            // "\"name\":" as bytes; n == 0: the name is too long for the table
    char b[64] = {};
    uint8_t n = 0;
};

HYPERJSON_INLINE uint8_t peek(const uint8_t* p, const uint8_t* end) noexcept { return p < end ? *p : uint8_t{0}; }
HYPERJSON_INLINE const uint8_t* skipws(const uint8_t* p, const uint8_t* end) noexcept { return *p <= ' ' ? sp::skip_ws_slow(p, end) : p; }

// Skips one container (`*p` is '{' or '['), validating it as RFC 8259.
// Returns pointer past the closing bracket, or nullptr on error.
// level is the nesting level this container has; callers keep max_depth <= 1024.
HYPERJSON_NOINLINE
inline const uint8_t* skip_container(const uint8_t* p, const uint8_t* end, size_t level, size_t max_depth) noexcept {
    uint64_t kinds[16];
    size_t depth = 0;
    size_t room = max_depth >= level ? max_depth - level + 1 : 0;   // containers that may be open at once
    if (room > 1024) room = 1024;
    bool cur_obj = false;
    uint8_t c;
    bool esc;
    Error e = Error::Ok;
    const uint8_t* k;
    goto open_container;

value:
    c = peek(p, end);
    if (c == '"') {
        k = sp::scan_string_fast(p + 1, end, esc, e);
        if (HYPERJSON_UNLIKELY(!k)) return nullptr;
        p = k + 1;
    } else if (c == '-' || static_cast<uint8_t>(c - '0') <= 9) {   // the number grammar only: the value is not needed
        auto dig = [](uint8_t x) { return static_cast<uint8_t>(x - '0') <= 9; };
        const uint8_t* const start = p;
        bool check_range = false;   // a double overflow (1e400) is an error in the tree, so those tokens get the full parse
        p += c == '-';
        if (*p == '0') ++p;
        else if (static_cast<uint8_t>(*p - '1') <= 8) { do ++p; while (dig(*p)); }
        else return nullptr;
        if (*p == '.') { ++p; if (!dig(*p)) return nullptr; do ++p; while (dig(*p)); }
        if ((*p | 0x20) == 'e') { check_range = true; ++p; if (*p == '+' || *p == '-') ++p; if (!dig(*p)) return nullptr; do ++p; while (dig(*p)); }
        if (HYPERJSON_UNLIKELY(p > end)) return nullptr;
        if (HYPERJSON_UNLIKELY(check_range || p - start > 300)) {
            Number n;
            if (parse_number(reinterpret_cast<const char*>(start), n) != Error::Ok) return nullptr;
        }
    } else if (c == '{' || c == '[') {
    open_container:
        c = *p;
        if (HYPERJSON_UNLIKELY(depth >= room)) return nullptr;
        p = skipws(p + 1, end);
        const bool isobj = c == '{';
        if (peek(p, end) == (isobj ? '}' : ']')) {
            ++p;
        } else {
            const size_t w = depth >> 6, bit = depth & 63;
            const uint64_t bval = static_cast<uint64_t>(cur_obj);
            kinds[w] = bit == 0 ? bval : (kinds[w] & ~(uint64_t{1} << bit)) | (bval << bit);
            ++depth;
            cur_obj = isobj;
            if (isobj) goto key;
            goto value;
        }
    } else if (c == 't') {
        if (end - p < 4 || std::memcmp(p, "true", 4) != 0) return nullptr;
        p += 4;
    } else if (c == 'f') {
        if (end - p < 5 || std::memcmp(p, "false", 5) != 0) return nullptr;
        p += 5;
    } else if (c == 'n') {
        if (end - p < 4 || std::memcmp(p, "null", 4) != 0) return nullptr;
        p += 4;
    } else {
        return nullptr;
    }
after_value:
    if (depth == 0) return p;
    p = skipws(p, end);
    c = peek(p, end);
    if (c == ',') {
        p = skipws(p + 1, end);
        if (cur_obj) goto key;
        goto value;
    }
    if (c != (cur_obj ? '}' : ']')) return nullptr;
    ++p;
    --depth;
    if (depth == 0) return p;
    cur_obj = ((kinds[depth >> 6] >> (depth & 63)) & 1) != 0;
    goto after_value;
key:
    if (HYPERJSON_UNLIKELY(peek(p, end) != '"')) return nullptr;
    k = sp::scan_string_fast(p + 1, end, esc, e);
    if (HYPERJSON_UNLIKELY(!k)) return nullptr;
    p = skipws(k + 1, end);
    if (HYPERJSON_UNLIKELY(peek(p, end) != ':')) return nullptr;
    p = skipws(p + 1, end);
    goto value;
}

// Skips one value (p at its first byte, no whitespace before it), validating it as RFC 8259.
// Returns pointer past the value, or nullptr on error.
HYPERJSON_INLINE
const uint8_t* skip_value(const uint8_t* p, const uint8_t* end, size_t level, size_t max_depth) noexcept {
    const uint8_t c = peek(p, end);
    if (c == '"') {
        bool esc;
        Error e = Error::Ok;
        const uint8_t* k = sp::scan_string_fast(p + 1, end, esc, e);
        return k ? k + 1 : nullptr;
    }
    if (c == '{' || c == '[') return skip_container(p, end, level, max_depth);
    if (c == '-' || static_cast<uint8_t>(c - '0') <= 9) {
        auto dig = [](uint8_t x) { return static_cast<uint8_t>(x - '0') <= 9; };
        const uint8_t* const start = p;
        bool check_range = false;
        p += c == '-';
        if (*p == '0') ++p;
        else if (static_cast<uint8_t>(*p - '1') <= 8) { do ++p; while (dig(*p)); }
        else return nullptr;
        if (*p == '.') { ++p; if (!dig(*p)) return nullptr; do ++p; while (dig(*p)); }
        if ((*p | 0x20) == 'e') { check_range = true; ++p; if (*p == '+' || *p == '-') ++p; if (!dig(*p)) return nullptr; do ++p; while (dig(*p)); }
        if (HYPERJSON_UNLIKELY(p > end)) return nullptr;
        if (HYPERJSON_UNLIKELY(check_range || p - start > 300)) {
            Number n;
            if (parse_number(reinterpret_cast<const char*>(start), n) != Error::Ok) return nullptr;
        }
        return p;
    }
    if (c == 't') return (end - p >= 4 && std::memcmp(p, "true", 4) == 0) ? p + 4 : nullptr;
    if (c == 'f') return (end - p >= 5 && std::memcmp(p, "false", 5) == 0) ? p + 5 : nullptr;
    if (c == 'n') return (end - p >= 4 && std::memcmp(p, "null", 4) == 0) ? p + 4 : nullptr;
    return nullptr;
}

template <class S> struct FlatReader;

// One value at p (no whitespace before it). Advances p; false: not this type, too deep, or malformed.
// Handles every serde type (scalars, strings, optionals, unique_ptr, vectors, arrays, maps, nested structs).
template <class M>
HYPERJSON_INLINE bool read_member(M& m, const uint8_t*& p, const uint8_t* end,
                                  const SerdeOptions& so, size_t level, size_t max_depth) {
    if constexpr (std::is_same_v<M, bool>) {
        if (end - p >= 4 && std::memcmp(p, "true", 4) == 0) { m = true; p += 4; return true; }
        if (end - p >= 5 && std::memcmp(p, "false", 5) == 0) { m = false; p += 5; return true; }
        return false;
    } else if constexpr (std::is_integral_v<M>) {
        const uint8_t* q = p;
        bool neg = false;
        if constexpr (std::is_signed_v<M>) {
            neg = *q == '-';   // "-0" is a double in the tree, so it is not an integer here either
            q += neg;
        }
        const uint8_t d0 = static_cast<uint8_t>(*q - '0');
        if (HYPERJSON_LIKELY(static_cast<uint8_t>(d0 - 1) < 9)) {
            uint64_t val = d0;
            uint64_t d;
            if ((d = static_cast<uint8_t>(q[1] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(q[2] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(q[3] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(q[4] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(q[5] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(q[6] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(q[7] - '0')) <= 9) {
                goto slow_int;
            } else q += 7;
            } else q += 6;
            } else q += 5;
            } else q += 4;
            } else q += 3;
            } else q += 2;
            } else q += 1;
            const uint8_t sep = *q;
            if (HYPERJSON_LIKELY(q <= end && (sep == ',' || sep == '}' || sep == ']' || sep == ' ' || sep == '\n' || sep == '\r' || sep == '\t' || q == end))) {
                if constexpr (std::is_signed_v<M>) {
                    const int64_t v = neg ? -static_cast<int64_t>(val) : static_cast<int64_t>(val);
                    if constexpr (sizeof(M) < 8) if (v < static_cast<int64_t>(std::numeric_limits<M>::min()) || v > static_cast<int64_t>(std::numeric_limits<M>::max())) return false;
                    m = static_cast<M>(v);
                } else {
                    if constexpr (sizeof(M) < 8) if (val > static_cast<uint64_t>(std::numeric_limits<M>::max())) return false;
                    m = static_cast<M>(val);
                }
                p = q;
                return true;
            }
            return false;
        }
        if (d0 == 0 && !neg) {
            const uint8_t sep = q[1];
            if (HYPERJSON_LIKELY(q + 1 <= end && (sep == ',' || sep == '}' || sep == ']' || sep == ' ' || sep == '\n' || sep == '\r' || sep == '\t' || q + 1 == end))) {
                m = 0;
                p = q + 1;
                return true;
            }
            return false;
        }
    slow_int:
        if (HYPERJSON_UNLIKELY(p >= end)) return false;
        const char* qc = reinterpret_cast<const char*>(q);
        uint64_t u;
        if constexpr (std::is_signed_v<M>) {
            if (parse_u64_advance(qc, u) != Error::Ok) return false;
            int64_t v;
            if (neg) { if (u == 0 || u > (uint64_t{1} << 63)) return false; v = static_cast<int64_t>(0 - u); }
            else { if (u > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) return false; v = static_cast<int64_t>(u); }
            if constexpr (sizeof(M) < 8) if (v < static_cast<int64_t>(std::numeric_limits<M>::min()) || v > static_cast<int64_t>(std::numeric_limits<M>::max())) return false;
            m = static_cast<M>(v);
        } else {
            if (parse_u64_advance(qc, u) != Error::Ok) return false;
            if constexpr (sizeof(M) < 8) if (u > static_cast<uint64_t>(std::numeric_limits<M>::max())) return false;
            m = static_cast<M>(u);
        }
        p = reinterpret_cast<const uint8_t*>(qc);
        return p <= end;
    } else if constexpr (std::is_floating_point_v<M>) {
        if (HYPERJSON_UNLIKELY(p >= end)) return false;
        const uint8_t* q = p;
        const bool neg = (*q == '-');
        q += neg;
        const uint8_t d0 = static_cast<uint8_t>(*q - '0');
        if (HYPERJSON_LIKELY(d0 <= 9)) {
            uint64_t ival = d0;
            const uint8_t* fs = q + 1;
            if (d0 != 0) {
                uint64_t d;
                if ((d = static_cast<uint8_t>(*fs - '0')) <= 9) { ival = ival * 10 + d; ++fs;
                if ((d = static_cast<uint8_t>(*fs - '0')) <= 9) { ival = ival * 10 + d; ++fs;
                if ((d = static_cast<uint8_t>(*fs - '0')) <= 9) { ival = ival * 10 + d; ++fs;
                if ((d = static_cast<uint8_t>(*fs - '0')) <= 9) { ival = ival * 10 + d; ++fs;
                if ((d = static_cast<uint8_t>(*fs - '0')) <= 9) { ival = ival * 10 + d; ++fs;
                if ((d = static_cast<uint8_t>(*fs - '0')) <= 9) { ival = ival * 10 + d; ++fs; }}}}}}
            }
            if (*fs == '.') {
                ++fs;
                const uint64_t fw = load_le64(fs);
                if (ival < 1000 && is_8_digits(fw)) {
                    double dv;
                    if (const uint8_t* const e = sp::decimal_window(fs, fw, ival, neg, dv)) {
                        if (HYPERJSON_UNLIKELY(e > end)) return false;
                        p = e;
                        m = static_cast<M>(dv);
                        return true;
                    }
                }
#if FLT_EVAL_METHOD == 0
                const unsigned kf = leading_digits(fw);
                if (HYPERJSON_LIKELY(kf >= 1 && kf < 8)) {
                    const uint8_t* const e = fs + kf;
                    if (HYPERJSON_LIKELY(e <= end && (e == end || ends_number(static_cast<char>(*e))))) {
                        static constexpr uint64_t kP10U[8] = {1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL, 100000ULL, 1000000ULL, 10000000ULL};
                        static constexpr double   kP10D[8] = {1.0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7};
                        const uint64_t w = ival * kP10U[kf] + chunk_value(fw, kf);
                        double dv = static_cast<double>(w) / kP10D[kf];
                        if (neg) dv = -dv;
                        p = e;
                        m = static_cast<M>(dv);
                        return true;
                    }
                }
#endif
            } else if (fs <= end && (fs == end || ends_number(static_cast<char>(*fs)))) {
                double dv = static_cast<double>(ival);
                if (neg) dv = -dv;
                p = fs;
                m = static_cast<M>(dv);
                return true;
            }
        }
        double d;
        if (parse_double_fast(reinterpret_cast<const char*>(p), d) != Error::Ok) return false;
        p = sp::number_end(p);
        if (HYPERJSON_UNLIKELY(p > end)) return false;
        m = static_cast<M>(d);
        return true;
    } else if constexpr (std::is_same_v<M, std::string>) {
        if (HYPERJSON_UNLIKELY(peek(p, end) != '"')) return false;
        bool esc;
        Error e = Error::Ok;
        const uint8_t* k = sp::scan_string_fast(p + 1, end, esc, e);
        if (HYPERJSON_UNLIKELY(!k)) return false;
        const char* b = reinterpret_cast<const char*>(p + 1);
        const size_t n = static_cast<size_t>(k - (p + 1));
        if (HYPERJSON_LIKELY(!esc)) {
            m.assign(b, n);
        } else {
            m.resize(n);
            m.resize(unescape(std::string_view(b, n), m.data()));
        }
        p = k + 1;
        return true;
    } else if constexpr (IsOptional<M>::value) {
        if (peek(p, end) == 'n') {
            if (end - p < 4 || std::memcmp(p, "null", 4) != 0) return false;
            m.reset();
            p += 4;
            return true;
        }
        if constexpr (std::is_same_v<typename M::value_type, std::string>) {
            if (HYPERJSON_UNLIKELY(peek(p, end) != '"')) return false;
            bool esc;
            Error e = Error::Ok;
            const uint8_t* k = sp::scan_string_fast(p + 1, end, esc, e);
            if (HYPERJSON_UNLIKELY(!k)) return false;
            const char* b = reinterpret_cast<const char*>(p + 1);
            const size_t n = static_cast<size_t>(k - (p + 1));
            if (HYPERJSON_LIKELY(!esc)) {
                m.emplace(b, n);
            } else {
                auto& s = m.emplace();
                s.resize(n);
                s.resize(unescape(std::string_view(b, n), s.data()));
            }
            p = k + 1;
            return true;
        }
        return read_member(m.emplace(), p, end, so, level, max_depth);
    } else if constexpr (IsUnique<M>::value) {
        if (peek(p, end) == 'n') {
            if (end - p < 4 || std::memcmp(p, "null", 4) != 0) return false;
            m.reset();
            p += 4;
            return true;
        }
        m = std::make_unique<typename M::element_type>();
        return read_member(*m, p, end, so, level, max_depth);
    } else if constexpr (IsVector<M>::value) {
        using E = typename M::value_type;
        if (HYPERJSON_UNLIKELY(peek(p, end) != '[' || level > max_depth || level > 128)) return false;
        m.clear();
        const uint8_t* cur = skipws(p + 1, end);
        if (peek(cur, end) == ']') {
            p = cur + 1;
            return true;
        }
        if constexpr (Registered<E>) {
            const uint8_t* const first = cur;
            const size_t rem_bytes = static_cast<size_t>(end - cur);
            for (;;) {
                if (HYPERJSON_UNLIKELY(peek(cur, end) != '{')) return false;
                cur = skipws(cur + 1, end);
                if (HYPERJSON_UNLIKELY(!FlatReader<E>::object(m.emplace_back(), cur, end, so, level + 1, max_depth))) return false;
                if (m.size() == 32) {
                    const size_t avg = static_cast<size_t>(cur - first) / 32 + 1;
                    const size_t est = static_cast<size_t>(end - cur) / avg;
                    m.reserve(m.size() + std::min(est + est / 16 + 8, (2 * rem_bytes + 4096) / sizeof(E)));
                }
                cur = skipws(cur, end);
                const uint8_t c = peek(cur, end);
                if (c == ']') { p = cur + 1; return true; }
                if (HYPERJSON_UNLIKELY(c != ',')) return false;
                cur = skipws(cur + 1, end);
            }
        } else {
            for (;;) {
                if constexpr (std::is_same_v<E, bool>) {
                    bool b = false;
                    if (HYPERJSON_UNLIKELY(!read_member(b, cur, end, so, level + 1, max_depth))) return false;
                    m.push_back(b);
                } else {
                    if (HYPERJSON_UNLIKELY(!read_member(m.emplace_back(), cur, end, so, level + 1, max_depth))) return false;
                }
                cur = skipws(cur, end);
                const uint8_t c = peek(cur, end);
                if (c == ']') { p = cur + 1; return true; }
                if (HYPERJSON_UNLIKELY(c != ',')) return false;
                cur = skipws(cur + 1, end);
            }
        }
    } else if constexpr (IsArray<M>::value) {
        constexpr size_t K = std::tuple_size_v<M>;
        if (HYPERJSON_UNLIKELY(peek(p, end) != '[' || level > max_depth || level > 128)) return false;
        const uint8_t* cur = skipws(p + 1, end);
        if constexpr (K == 0) {
            if (peek(cur, end) != ']') return false;
            p = cur + 1;
            return true;
        } else {
            for (size_t i = 0; i < K; ++i) {
                if (HYPERJSON_UNLIKELY(!read_member(m[i], cur, end, so, level + 1, max_depth))) return false;
                cur = skipws(cur, end);
                if (i + 1 < K) {
                    if (HYPERJSON_UNLIKELY(peek(cur, end) != ',')) return false;
                    cur = skipws(cur + 1, end);
                } else {
                    if (HYPERJSON_UNLIKELY(peek(cur, end) != ']')) return false;
                    p = cur + 1;
                    return true;
                }
            }
            return false;
        }
    } else if constexpr (IsMap<M>::value) {
        if (HYPERJSON_UNLIKELY(peek(p, end) != '{' || level > max_depth || level > 128)) return false;
        m.clear();
        const uint8_t* cur = skipws(p + 1, end);
        if (peek(cur, end) == '}') {
            p = cur + 1;
            return true;
        }
        std::string key_buf;
        for (;;) {
            if (HYPERJSON_UNLIKELY(peek(cur, end) != '"')) return false;
            bool esc;
            Error e = Error::Ok;
            const uint8_t* k = sp::scan_string_fast(cur + 1, end, esc, e);
            if (HYPERJSON_UNLIKELY(!k)) return false;
            const char* kb = reinterpret_cast<const char*>(cur + 1);
            const size_t kn = static_cast<size_t>(k - (cur + 1));
            if (HYPERJSON_LIKELY(!esc)) {
                key_buf.assign(kb, kn);
            } else {
                key_buf.resize(kn);
                key_buf.resize(unescape(std::string_view(kb, kn), key_buf.data()));
            }
            cur = skipws(k + 1, end);
            if (HYPERJSON_UNLIKELY(peek(cur, end) != ':')) return false;
            cur = skipws(cur + 1, end);
            auto& slot = m[key_buf];
            slot = typename M::mapped_type{};
            if (HYPERJSON_UNLIKELY(!read_member(slot, cur, end, so, level + 1, max_depth))) return false;
            cur = skipws(cur, end);
            const uint8_t c = peek(cur, end);
            if (c == '}') { p = cur + 1; return true; }
            if (HYPERJSON_UNLIKELY(c != ',')) return false;
            cur = skipws(cur + 1, end);
        }
    } else if constexpr (Registered<M>) {
        if (HYPERJSON_UNLIKELY(peek(p, end) != '{' || level > max_depth || level > 128)) return false;
        const uint8_t* cur = skipws(p + 1, end);
        if (HYPERJSON_UNLIKELY(!FlatReader<M>::object(m, cur, end, so, level, max_depth))) return false;
        p = cur;
        return true;
    } else {
        static_assert(sizeof(M) == 0, "hyperjson serde: unsupported member type (register structs with HYPERJSON_FIELDS)");
    }
}

template <class S>
struct FlatReader {
    using SF = StructFrame<S>;
    static constexpr size_t N = SF::N;
    static constexpr size_t kChain = N < 16 ? N : 16;   // members tried in declaration order, straight-line
    enum class Res { Closed, Drop, Fail };
    struct RestRes { const uint8_t* cur; uint64_t seen; };

    static constexpr std::array<KeyPat, N> kPat = []<size_t... I>(std::index_sequence<I...>) {
        std::array<KeyPat, N> r{};
        auto one = [](KeyPat& k, const FieldName& f) {
            if (f.n + 3 > sizeof k.b) return;
            for (size_t i = 0; i < f.n; ++i) {
                const uint8_t c = static_cast<uint8_t>(f.full[i]);
                if (c < 0x20 || c == '"' || c == '\\') return;
            }
            k.b[0] = '"';
            for (size_t i = 0; i < f.n; ++i) k.b[1 + i] = f.full[i];
            k.b[1 + f.n] = '"';
            k.b[2 + f.n] = ':';
            k.n = static_cast<uint8_t>(f.n + 3);
        };
        (one(r[I], SF::kNames[I]), ...);
        return r;
    }(std::make_index_sequence<N>{});

    // 6-bit hash of the first two bytes after the opening quote (`p[1]`, `p[2]`) into a
    // single 64-byte cache line for O(1) direct `"name":` dispatch in rest() without scanning.
    static constexpr uint32_t key_hash2(uint8_t b1, uint8_t b2) noexcept {
        return (((static_cast<uint32_t>(b1) | (static_cast<uint32_t>(b2) << 8)) * 40503u) >> 10) & 63u;
    }
    static constexpr std::array<uint8_t, 64> kSlot = []<size_t... I>(std::index_sequence<I...>) {
        std::array<uint8_t, 64> t{};
        for (auto& x : t) x = 0xFF;
        auto add = [&](size_t idx) {
            if (idx >= 16 || kPat[idx].n == 0) return;
            const uint32_t h = key_hash2(static_cast<uint8_t>(kPat[idx].b[1]), static_cast<uint8_t>(kPat[idx].b[2]));
            if (t[h] == 0xFF) t[h] = static_cast<uint8_t>(idx);
        };
        (add(I), ...);
        return t;
    }(std::make_index_sequence<N>{});

    static constexpr uint64_t kLenMask = []<size_t... I>(std::index_sequence<I...>) {
        return ((SF::kNames[I].n < 64 ? (1ULL << SF::kNames[I].n) : 0ULL) | ... | 0ULL);
    }(std::make_index_sequence<N>{});
    static constexpr bool kHasLongName = []<size_t... I>(std::index_sequence<I...>) {
        return ((SF::kNames[I].n >= 64) || ... || false);
    }(std::make_index_sequence<N>{});

    static constexpr uint64_t kRequired = []<size_t... I>(std::index_sequence<I...>) {
        return (((IsOptional<std::remove_cvref_t<decltype(std::declval<S&>().*(std::get<I>(SF::kFields).ptr))>>::value ||
                  IsUnique<std::remove_cvref_t<decltype(std::declval<S&>().*(std::get<I>(SF::kFields).ptr))>>::value)
                 ? 0ULL : (1ULL << I)) | ... | 0ULL);
    }(std::make_index_sequence<N>{});

    template <size_t I>
    static HYPERJSON_INLINE auto& member(S& s) { return s.*(std::get<I>(SF::kFields).ptr); }

    // Member I, if the text at cur is exactly its `"name":`; then, after a comma, member I + 1, ...
    template <size_t I>
    static HYPERJSON_INLINE Res chain(S& s, const uint8_t*& cur, const uint8_t* end, uint64_t& seen,
                                      const SerdeOptions& so, size_t level, size_t max_depth) {
        if constexpr (I >= kChain || kPat[I].n == 0) {
            return Res::Drop;
        } else {
            constexpr KeyPat kp = kPat[I];
            if (static_cast<size_t>(end - cur) < kp.n || std::memcmp(cur, kp.b, kp.n) != 0) return Res::Drop;
            const uint8_t* p = skipws(cur + kp.n, end);
            if (!read_member(member<I>(s), p, end, so, level + 1, max_depth) || p > end) return Res::Fail;
            seen |= 1ULL << I;
            p = skipws(p, end);
            if (*p == ',') {
                if (++p > end) return Res::Fail;
                cur = skipws(p, end);
                return chain<I + 1>(s, cur, end, seen, so, level, max_depth);
            }
            if (*p == '}') {
                if (++p > end) return Res::Fail;
                cur = p;
                return Res::Closed;
            }
            return Res::Fail;
        }
    }

    HYPERJSON_NOINLINE static const uint8_t* dispatch(size_t idx, S& s, const uint8_t* p, const uint8_t* end,
                                                      const SerdeOptions& so, size_t level, size_t max_depth) {
        bool ok = false;
        [&]<size_t... I>(std::index_sequence<I...>) {
            (void)((idx == I && (ok = read_member(member<I>(s), p, end, so, level + 1, max_depth), true)) || ...);
        }(std::make_index_sequence<N>{});
        return (ok && p <= end) ? p : nullptr;
    }

    HYPERJSON_NOINLINE static size_t match_escaped_key(std::string_view key) {
        std::string scratch(key.size() + 16, '\0');
        const size_t ulen = unescape(key, scratch.data());
        const std::string_view ukey(scratch.data(), ulen);
        for (size_t i = 0; i < N; ++i) if (key_is(ukey, SF::kNames[i])) return i;
        return N;
    }

    // The rest of an object, any order: p at a key (after_comma) or at the first key or '}'.
    HYPERJSON_NOINLINE static RestRes rest(S& s, const uint8_t* p, const uint8_t* end, uint64_t seen, bool after_comma,
                                           const SerdeOptions& so, size_t level, size_t max_depth) {
        for (;;) {
            p = skipws(p, end);
            uint8_t c = peek(p, end);
            if (c == '}' && !after_comma) return {p + 1, seen};   // "{}" ok, "{...,}" is not
            if (HYPERJSON_UNLIKELY(c != '"')) return {nullptr, seen};
            if constexpr (N > 0 && N <= 16) {
                const uint8_t cand = kSlot[key_hash2(p[1], p[2])];
                switch (cand) {
#define HJ_REST_CASE(I) \
                    case (I): if constexpr ((I) < N) { \
                        constexpr KeyPat kp = kPat[(I)]; \
                        if constexpr (kp.n != 0) { \
                            if (HYPERJSON_LIKELY(static_cast<size_t>(end - p) >= kp.n && std::memcmp(p, kp.b, kp.n) == 0)) { \
                                p = skipws(p + kp.n, end); \
                                if (HYPERJSON_UNLIKELY(!read_member(member<(I)>(s), p, end, so, level + 1, max_depth) || p > end)) return {nullptr, seen}; \
                                seen |= uint64_t{1} << (I); \
                                goto after_val; \
                            } \
                        } \
                    } break
                    HJ_REST_CASE(0);  HJ_REST_CASE(1);  HJ_REST_CASE(2);  HJ_REST_CASE(3);
                    HJ_REST_CASE(4);  HJ_REST_CASE(5);  HJ_REST_CASE(6);  HJ_REST_CASE(7);
                    HJ_REST_CASE(8);  HJ_REST_CASE(9);  HJ_REST_CASE(10); HJ_REST_CASE(11);
                    HJ_REST_CASE(12); HJ_REST_CASE(13); HJ_REST_CASE(14); HJ_REST_CASE(15);
#undef HJ_REST_CASE
                    default: break;
                }
            }
            {
                bool esc;
                Error e = Error::Ok;
                const uint8_t* k = sp::scan_string_fast(p + 1, end, esc, e);
                if (HYPERJSON_UNLIKELY(!k)) return {nullptr, seen};
                std::string_view key(reinterpret_cast<const char*>(p + 1), static_cast<size_t>(k - (p + 1)));
                p = skipws(k + 1, end);
                if (HYPERJSON_UNLIKELY(peek(p, end) != ':')) return {nullptr, seen};
                p = skipws(p + 1, end);
                size_t idx = N;
                if (HYPERJSON_UNLIKELY(esc)) {
                    idx = match_escaped_key(key);
                } else if (kHasLongName || (key.size() < 64 && ((kLenMask >> key.size()) & 1ULL))) {
                    for (size_t i = 0; i < N; ++i) if (key_is(key, SF::kNames[i])) { idx = i; break; }
                }
                if (idx == N) {
                    if (HYPERJSON_UNLIKELY(so.deny_unknown_fields)) return {nullptr, seen};
                    p = skip_value(p, end, level + 1, max_depth);
                    if (HYPERJSON_UNLIKELY(!p)) return {nullptr, seen};
                } else {
                    p = dispatch(idx, s, p, end, so, level, max_depth);
                    if (HYPERJSON_UNLIKELY(!p)) return {nullptr, seen};
                    seen |= 1ULL << idx;
                }
            }
        after_val:
            p = skipws(p, end);
            c = peek(p, end);
            if (c == '}') return {p + 1, seen};
            if (HYPERJSON_UNLIKELY(c != ',')) return {nullptr, seen};
            ++p;
            after_comma = true;
        }
    }

    // One object; cur just past its '{' and whitespace.
    static HYPERJSON_INLINE bool object(S& s, const uint8_t*& cur, const uint8_t* end, const SerdeOptions& so, size_t level, size_t max_depth) {
        if constexpr (N > 64) {
            return false;
        } else {
            if (level > max_depth || level > 128) return false;
            uint64_t seen = 0;
            const Res r = chain<0>(s, cur, end, seen, so, level, max_depth);
            if (HYPERJSON_UNLIKELY(r == Res::Fail)) return false;
            if (r == Res::Drop) {
                const RestRes rr = rest(s, cur, end, seen, seen != 0, so, level, max_depth);
                if (HYPERJSON_UNLIKELY(!rr.cur)) return false;
                cur = rr.cur;
                seen = rr.seen;
            }
            return !so.require_all_fields || (seen & kRequired) == kRequired;
        }
    }
};

// Direct parser for any supported serde type. false: failed (the caller reruns the event reader for the error).
template <class T>
bool read_flat(T& out, const uint8_t* cur, size_t len, const SerdeOptions& so, size_t max_depth) {
    const uint8_t* const end = cur + len;
    cur = skipws(cur, end);
    if (!read_member(out, cur, end, so, 1, max_depth)) return false;
    return skipws(cur, end) == end;
}

// The event reader: the validating parser drives the visitor, and owns every error code.
template <class T>
Error from_json_events(std::string_view json, T& out, const Options& opt, const SerdeOptions& so) {
    if constexpr (FlatRoot<T>::value) {
        FlatFused<T> f(out, so);
        const Error e = parse_sax(json, f, opt);
        return e != Error::Ok ? e : f.err;
    } else {
        Fused f(so, target_of(out));
        const Error e = parse_sax(json, f, opt);
        if (e != Error::Ok) return e;
        return f.err;
    }
}

}  // namespace detail


// From a tree already parsed.
template <class T>
Error from_value(const Value& v, T& out, const SerdeOptions& so = {}) {
    return detail::read_value(v, out, so);
}

// From JSON text. T is a registered struct, or any supported container / scalar type. The
// document is validated in full as it is read, straight into out with no tree in between (lenient
// input goes through a Document instead).
template <class T>
Error from_json(std::string_view json, T& out, const Options& opt = {}, const SerdeOptions& so = {}) {
    if (opt.allow_comments || opt.allow_trailing_commas || opt.allow_nan_inf || opt.allow_invalid_unicode) {
        Document d;
        if (Error e = d.parse(json, opt); e != Error::Ok) return e;
        return detail::read_value(d.root(), out, so);
    }
    if (opt.max_depth <= 1024) {   // the direct reader bounds nesting to <= 128 and skipped values to <= 1024
        detail::InputGuard guard(json.data(), json.size());
        if (detail::read_flat(out, reinterpret_cast<const uint8_t*>(guard.data()), json.size(), so, opt.max_depth)) return Error::Ok;
    }   // any failure: the event reader below gives the exact error code
    return detail::from_json_events(json, out, opt, so);
}

template <class T>
Error to_json(const T& v, std::string& out, const WriteOptions& opt = {}) {
    if (!opt.indent && !opt.escape_slash && !opt.escape_unicode && !opt.allow_nan_inf && !opt.nan_inf_as_null) {
        detail::SerdeOut o;
        if (!o.init(detail::estimate_json_size(v))) return o.err;
        detail::write_direct(o, v);
        if (HYPERJSON_UNLIKELY(o.err != Error::Ok)) return o.err;
        if (opt.newline_at_end) {
            if (!o.ensure(1)) return o.err;
            *o.p++ = '\n';
        }
        out.assign(o.base, static_cast<size_t>(o.p - o.base));
        return Error::Ok;
    }
    Writer w(opt);
    detail::write_value(w, v);
    if (w.status() != Error::Ok) return w.status();
    w.finish();
    out = w.str();
    return Error::Ok;
}

template <class T>
std::string to_json(const T& v, const WriteOptions& opt = {}) {
    std::string s;
    if (to_json(v, s, opt) != Error::Ok) s.clear();
    return s;
}

}  // namespace hyperjson
