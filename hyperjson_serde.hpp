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
    inline auto hyperjson_fields(const T*) { return std::make_tuple(HJ_MAP(HJ_FIELD, T, __VA_ARGS__)); }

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
        static const auto fields = hyperjson_fields(static_cast<const T*>(nullptr));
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

}  // namespace detail

// From a tree already parsed.
template <class T>
Error from_value(const Value& v, T& out, const SerdeOptions& so = {}) {
    return detail::read_value(v, out, so);
}

// From JSON text. T is a registered struct, or any supported container / scalar type.
template <class T>
Error from_json(std::string_view json, T& out, const Options& opt = {}, const SerdeOptions& so = {}) {
    Document d;
    if (Error e = d.parse(json, opt); e != Error::Ok) return e;
    return detail::read_value(d.root(), out, so);
}

template <class T>
Error to_json(const T& v, std::string& out, const WriteOptions& opt = {}) {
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
