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

}  // namespace detail

// From a tree already parsed.
template <class T>
Error from_value(const Value& v, T& out, const SerdeOptions& so = {}) {
    return detail::read_value(v, out, so);
}

// From JSON text. T is a registered struct, or any supported container / scalar type. The
// document is validated in full, then read straight into out with no tree in between (lenient
// input goes through a Document instead).
template <class T>
Error from_json(std::string_view json, T& out, const Options& opt = {}, const SerdeOptions& so = {}) {
    if (opt.allow_comments || opt.allow_trailing_commas || opt.allow_nan_inf || opt.allow_invalid_unicode) {
        Document d;
        if (Error e = d.parse(json, opt); e != Error::Ok) return e;
        return detail::read_value(d.root(), out, so);
    }
    if constexpr (detail::FlatRoot<T>::value) {
        detail::FlatFused<T> f(out, so);
        const Error e = parse_sax(json, f, opt);
        return e != Error::Ok ? e : f.err;
    }
    detail::Fused f(so, detail::target_of(out));
    const Error e = parse_sax(json, f, opt);
    if (e != Error::Ok) return e;
    return f.err;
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
