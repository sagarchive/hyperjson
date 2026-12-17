#pragma once
/**
 * hyperjson_mut.hpp — a mutable tree (MutDoc / MutValue) for building and editing JSON, with
 * JSON Patch (RFC 6902) and JSON Merge Patch (RFC 7396).
 *
 * Nodes live in one vector and are linked by index; text is copied into an arena. Erasing
 * detaches a subtree but does not reclaim its space (call compact() to rebuild the tree).
 * A MutValue is a handle: it stays valid while its MutDoc lives, also across edits.
 */
#include "hyperjson_dom.hpp"

#include <unordered_map>

namespace hyperjson {

class MutDoc;

namespace detail {
enum : uint8_t { M_NULL = 0, M_FALSE, M_TRUE, M_INT, M_UINT, M_DOUBLE, M_STRING, M_ARRAY, M_OBJECT, M_MEMBER };
struct MNode {
    uint8_t type = M_NULL;
    uint8_t flags = 0;             // bit 0: text is known clean JSON (no quotes, backslashes, or < 0x20)
    uint32_t next = 0;             // next sibling (0 = last)
    union Payload {
        struct { uint32_t first, last, count; } c;              // M_ARRAY / M_OBJECT
        struct { uint64_t off; uint32_t len; uint32_t val; } m; // M_MEMBER: key (off, len), value node
        struct { uint64_t a, b; } s;                            // M_INT / M_UINT / M_DOUBLE / M_STRING
    } u{};
};
static_assert(sizeof(MNode) == 24, "compact mutable node");
static_assert(std::is_trivially_copyable_v<MNode>, "MNode must be trivially copyable");

// Lightweight growable buffer for trivially-copyable types: avoids zero-initialization on
// reserve/grow and avoids out-of-line libc++ dylib calls in hot append loops.
template <typename T>
struct PodBuf {
    T* ptr = nullptr;
    size_t sz = 0;
    size_t cap = 0;

    PodBuf() noexcept = default;
    ~PodBuf() { std::free(ptr); }
    PodBuf(const PodBuf& o) {
        if (o.sz) {
            ptr = static_cast<T*>(std::malloc(o.sz * sizeof(T)));
            if (!ptr) throw std::bad_alloc();
            std::memcpy(ptr, o.ptr, o.sz * sizeof(T));
            sz = cap = o.sz;
        }
    }
    PodBuf& operator=(const PodBuf& o) {
        if (this == &o) return *this;
        if (o.sz > cap) {
            T* np = static_cast<T*>(std::malloc(o.sz * sizeof(T)));
            if (!np) throw std::bad_alloc();
            std::free(ptr);
            ptr = np;
            cap = o.sz;
        }
        if (o.sz) std::memcpy(ptr, o.ptr, o.sz * sizeof(T));
        sz = o.sz;
        return *this;
    }
    PodBuf(PodBuf&& o) noexcept : ptr(o.ptr), sz(o.sz), cap(o.cap) { o.ptr = nullptr; o.sz = o.cap = 0; }
    PodBuf& operator=(PodBuf&& o) noexcept {
        if (this != &o) { std::free(ptr); ptr = o.ptr; sz = o.sz; cap = o.cap; o.ptr = nullptr; o.sz = o.cap = 0; }
        return *this;
    }

    HYPERJSON_NOINLINE void grow(size_t need) {
        size_t ncap = cap ? cap * 2 : 64;
        while (ncap < need) ncap *= 2;
        T* np = static_cast<T*>(std::realloc(ptr, ncap * sizeof(T)));
        if (!np) throw std::bad_alloc();
        ptr = np;
        cap = ncap;
    }
    HYPERJSON_INLINE void reserve(size_t n) { if (HYPERJSON_UNLIKELY(n > cap)) grow(n); }
    HYPERJSON_INLINE void ensure_extra(size_t n) { if (HYPERJSON_UNLIKELY(sz + n > cap)) grow(sz + n); }
    HYPERJSON_INLINE T* data() noexcept { return ptr; }
    HYPERJSON_INLINE const T* data() const noexcept { return ptr; }
    HYPERJSON_INLINE size_t size() const noexcept { return sz; }
    HYPERJSON_INLINE size_t capacity() const noexcept { return cap; }
    HYPERJSON_INLINE void resize_down(size_t n) noexcept { sz = n; }
    HYPERJSON_INLINE T& operator[](size_t i) noexcept { return ptr[i]; }
    HYPERJSON_INLINE const T& operator[](size_t i) const noexcept { return ptr[i]; }
    HYPERJSON_INLINE T& back() noexcept { return ptr[sz - 1]; }
    HYPERJSON_INLINE void push_back(const T& v) {
        if (HYPERJSON_UNLIKELY(sz == cap)) grow(sz + 1);
        ptr[sz++] = v;
    }
    HYPERJSON_INLINE void append(const T* src, size_t n) {
        if (HYPERJSON_UNLIKELY(sz + n > cap)) grow(sz + n);
        if (n) std::memcpy(ptr + sz, src, n * sizeof(T));
        sz += n;
    }
};
struct MutUndoLog {
    struct Entry { uint32_t idx; MNode node; };
    size_t orig_nodes = 0;
    size_t orig_arena = 0;
    uint32_t orig_root = 0;
    Entry inline_buf[32];
    size_t n_inline = 0;
    std::vector<Entry> overflow;
    HYPERJSON_INLINE void record(uint32_t idx, const MNode& old) {
        if (idx >= orig_nodes) return;
        if (HYPERJSON_LIKELY(n_inline < 32)) inline_buf[n_inline++] = {idx, old};
        else overflow.push_back({idx, old});
    }
};
struct MutBuilder;
}  // namespace detail

class MutValue {
public:
    MutValue() noexcept = default;
    bool valid() const noexcept { return d_ != nullptr && i_ != 0; }
    explicit operator bool() const noexcept { return valid(); }
    Type type() const noexcept;
    bool is_null() const noexcept { return valid() && type() == Type::Null; }
    bool is_bool() const noexcept { return valid() && type() == Type::Bool; }
    bool is_number() const noexcept { const Type t = type(); return valid() && (t == Type::Int64 || t == Type::UInt64 || t == Type::Double); }
    bool is_string() const noexcept { return valid() && type() == Type::String; }
    bool is_array() const noexcept { return valid() && type() == Type::Array; }
    bool is_object() const noexcept { return valid() && type() == Type::Object; }

    Error get_bool(bool& out) const noexcept;
    Error get_int64(int64_t& out) const noexcept;
    Error get_uint64(uint64_t& out) const noexcept;
    Error get_double(double& out) const noexcept;
    Error get_string(std::string_view& out) const noexcept;
    int64_t as_int64(int64_t dflt = 0) const noexcept { int64_t v; return get_int64(v) == Error::Ok ? v : dflt; }
    double as_double(double dflt = 0) const noexcept { double v; return get_double(v) == Error::Ok ? v : dflt; }
    bool as_bool(bool dflt = false) const noexcept { bool v; return get_bool(v) == Error::Ok ? v : dflt; }
    std::string_view as_string(std::string_view dflt = {}) const noexcept { std::string_view v; return get_string(v) == Error::Ok ? v : dflt; }

    // Scalars can be overwritten in place (keeping the handle valid).
    void set_null() noexcept;
    void set_bool(bool v) noexcept;
    void set_int64(int64_t v) noexcept;
    void set_uint64(uint64_t v) noexcept;
    void set_double(double v) noexcept;
    void set_string(std::string_view v);

    size_t size() const noexcept;
    MutValue operator[](size_t index) const noexcept;
    MutValue operator[](int index) const noexcept { return index < 0 ? MutValue() : (*this)[static_cast<size_t>(index)]; }
    MutValue operator[](std::string_view key) const noexcept;
    MutValue operator[](const char* key) const noexcept { return (*this)[std::string_view(key)]; }
    MutValue at_pointer(std::string_view pointer) const noexcept;

    // Arrays.
    Error push_back(MutValue v);
    Error insert(size_t index, MutValue v);   // index <= size
    Error erase(size_t index);
    Error replace(size_t index, MutValue v);
    // Objects. set replaces the first member with that key (or appends); add always appends.
    Error set(std::string_view key, MutValue v);
    Error add(std::string_view key, MutValue v);
    Error erase(std::string_view key);
    bool contains(std::string_view key) const noexcept { return (*this)[key].valid(); }

    template <typename Fn> void for_each_element(Fn&& fn) const;                       // fn(MutValue)
    template <typename Fn> void for_each_member(Fn&& fn) const;                        // fn(std::string_view key, MutValue)

    std::string to_string(const WriteOptions& opt = {}) const;
    Error write(Writer& w) const;
    bool operator==(const MutValue& o) const noexcept { return d_ == o.d_ && i_ == o.i_; }

private:
    friend class MutDoc;
    MutValue(MutDoc* d, uint32_t i) noexcept : d_(d), i_(i) {}
    MutDoc* d_ = nullptr;
    uint32_t i_ = 0;
};

class MutDoc {
public:
    MutDoc() { nodes_.push_back(detail::MNode{}); }  // index 0 is "no node"
    MutDoc(const MutDoc& o) : nodes_(o.nodes_), arena_(o.arena_), root_(o.root_), undo_(nullptr) {}
    MutDoc& operator=(const MutDoc& o) {
        if (this != &o) { nodes_ = o.nodes_; arena_ = o.arena_; root_ = o.root_; undo_ = nullptr; }
        return *this;
    }
    MutDoc(MutDoc&& o) noexcept : nodes_(std::move(o.nodes_)), arena_(std::move(o.arena_)), root_(o.root_), undo_(nullptr) { o.root_ = 0; }
    MutDoc& operator=(MutDoc&& o) noexcept {
        if (this != &o) { nodes_ = std::move(o.nodes_); arena_ = std::move(o.arena_); root_ = o.root_; undo_ = nullptr; o.root_ = 0; }
        return *this;
    }

    MutValue null() { return make(detail::M_NULL); }
    MutValue boolean(bool v) { return make(v ? detail::M_TRUE : detail::M_FALSE); }
    MutValue integer(int64_t v) { MutValue n = make(detail::M_INT); node(n).u.s.a = static_cast<uint64_t>(v); return n; }
    MutValue uinteger(uint64_t v) { MutValue n = make(detail::M_UINT); node(n).u.s.a = v; return n; }
    MutValue real(double v) { MutValue n = make(detail::M_DOUBLE); std::memcpy(&node(n).u.s.a, &v, 8); return n; }
    MutValue string(std::string_view s) { MutValue n = make(detail::M_STRING); store(node(n).u.s.a, node(n).u.s.b, s); return n; }
    MutValue array() { return make(detail::M_ARRAY); }
    MutValue object() { return make(detail::M_OBJECT); }

    MutValue root() const noexcept { return MutValue(const_cast<MutDoc*>(this), root_); }
    void set_root(MutValue v) noexcept { root_ = v.i_; }

    // Deep copies of a Document value (or of a value of another or this MutDoc) into this one.
    MutValue import(const Value& v);
    MutValue import(MutValue v);
    // Parses JSON text straight into this MutDoc.
    Error parse(std::string_view json, const Options& opt = {});
    // Rebuilds the tree without the detached nodes and unused text.
    void compact();
    size_t node_count() const noexcept { return nodes_.size() - 1; }

    std::string to_string(const WriteOptions& opt = {}) const { return root().to_string(opt); }

    // Snapshots, for all-or-nothing edits.
    struct Snapshot { std::vector<detail::MNode> nodes; size_t arena; uint32_t root; };
    Snapshot snapshot() const { return {std::vector<detail::MNode>(nodes_.data(), nodes_.data() + nodes_.size()), arena_.size(), root_}; }
    void restore(Snapshot&& s) {
        nodes_.resize_down(0);
        nodes_.append(s.nodes.data(), s.nodes.size());
        arena_.resize_down(s.arena);
        root_ = s.root;
    }

private:
    friend class MutValue;
    friend struct detail::MutBuilder;
    friend Error apply_patch(MutDoc&, const Value&);
    std::string serialize_compact(uint32_t root, bool newline_at_end) const;
    HYPERJSON_INLINE void log_node(uint32_t idx) {
        if (HYPERJSON_UNLIKELY(undo_ != nullptr)) undo_->record(idx, nodes_[idx]);
    }
    void restore_undo(const detail::MutUndoLog& u) {
        for (size_t k = u.overflow.size(); k-- > 0;) nodes_[u.overflow[k].idx] = u.overflow[k].node;
        for (size_t k = u.n_inline; k-- > 0;) nodes_[u.inline_buf[k].idx] = u.inline_buf[k].node;
        nodes_.resize_down(u.orig_nodes);
        arena_.resize_down(u.orig_arena);
        root_ = u.orig_root;
    }
    detail::MNode& node(MutValue v) noexcept { return nodes_[v.i_]; }
    const detail::MNode& node(MutValue v) const noexcept { return nodes_[v.i_]; }
    MutValue make(uint8_t type) {
        detail::MNode nd;
        nd.type = type;
        nodes_.push_back(nd);
        return MutValue(this, static_cast<uint32_t>(nodes_.size() - 1));
    }
    void store(uint64_t& off, uint64_t& len, std::string_view s) {
        off = arena_.size();
        len = s.size();
        arena_.append(s.data(), s.size());
    }
    std::string_view text(uint64_t off, uint64_t len) const noexcept { return std::string_view(arena_.data() + off, static_cast<size_t>(len)); }
    MutValue make_member(std::string_view key, MutValue v) {
        MutValue m = make(detail::M_MEMBER);
        uint64_t off, len;
        store(off, len, key);
        detail::MNode& nd = node(m);
        nd.u.m.off = off;
        nd.u.m.len = static_cast<uint32_t>(len);
        nd.u.m.val = v.i_;
        return m;
    }
    void link_last(MutValue parent, MutValue child) {
        log_node(parent.i_);
        detail::MNode& p = node(parent);
        if (p.u.c.last) { log_node(p.u.c.last); nodes_[p.u.c.last].next = child.i_; } else p.u.c.first = child.i_;
        p.u.c.last = child.i_;
        ++p.u.c.count;
    }

    detail::PodBuf<detail::MNode> nodes_;
    detail::PodBuf<char> arena_;
    uint32_t root_ = 0;
    detail::MutUndoLog* undo_ = nullptr;
};

// ---------------------------------------------------------------------------------------
inline Type MutValue::type() const noexcept {
    switch (d_->nodes_[i_].type) {
        case detail::M_NULL: return Type::Null;
        case detail::M_FALSE: case detail::M_TRUE: return Type::Bool;
        case detail::M_INT: return Type::Int64;
        case detail::M_UINT: return Type::UInt64;
        case detail::M_DOUBLE: return Type::Double;
        case detail::M_STRING: return Type::String;
        case detail::M_ARRAY: return Type::Array;
        default: return Type::Object;
    }
}

inline Error MutValue::get_bool(bool& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const uint8_t t = d_->nodes_[i_].type;
    if (t != detail::M_TRUE && t != detail::M_FALSE) return Error::TypeMismatch;
    out = t == detail::M_TRUE;
    return Error::Ok;
}
inline Error MutValue::get_int64(int64_t& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const detail::MNode& n = d_->nodes_[i_];
    if (n.type == detail::M_INT) { out = static_cast<int64_t>(n.u.s.a); return Error::Ok; }
    return n.type == detail::M_UINT ? Error::NumberOverflow : Error::TypeMismatch;
}
inline Error MutValue::get_uint64(uint64_t& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const detail::MNode& n = d_->nodes_[i_];
    if (n.type == detail::M_UINT) { out = n.u.s.a; return Error::Ok; }
    if (n.type == detail::M_INT) { if (static_cast<int64_t>(n.u.s.a) < 0) return Error::NumberOverflow; out = n.u.s.a; return Error::Ok; }
    return Error::TypeMismatch;
}
inline Error MutValue::get_double(double& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const detail::MNode& n = d_->nodes_[i_];
    switch (n.type) {
        case detail::M_INT: out = static_cast<double>(static_cast<int64_t>(n.u.s.a)); return Error::Ok;
        case detail::M_UINT: out = static_cast<double>(n.u.s.a); return Error::Ok;
        case detail::M_DOUBLE: std::memcpy(&out, &n.u.s.a, 8); return Error::Ok;
        default: return Error::TypeMismatch;
    }
}
inline Error MutValue::get_string(std::string_view& out) const noexcept {
    if (!valid() || d_->nodes_[i_].type != detail::M_STRING) return Error::TypeMismatch;
    out = d_->text(d_->nodes_[i_].u.s.a, d_->nodes_[i_].u.s.b);
    return Error::Ok;
}

inline void MutValue::set_null() noexcept { d_->nodes_[i_].type = detail::M_NULL; }
inline void MutValue::set_bool(bool v) noexcept { d_->nodes_[i_].type = v ? detail::M_TRUE : detail::M_FALSE; }
inline void MutValue::set_int64(int64_t v) noexcept { d_->nodes_[i_].type = detail::M_INT; d_->nodes_[i_].u.s.a = static_cast<uint64_t>(v); }
inline void MutValue::set_uint64(uint64_t v) noexcept { d_->nodes_[i_].type = detail::M_UINT; d_->nodes_[i_].u.s.a = v; }
inline void MutValue::set_double(double v) noexcept { d_->nodes_[i_].type = detail::M_DOUBLE; std::memcpy(&d_->nodes_[i_].u.s.a, &v, 8); }
inline void MutValue::set_string(std::string_view v) {
    d_->nodes_[i_].type = detail::M_STRING;
    d_->nodes_[i_].flags = 0;
    uint64_t off, len;
    d_->store(off, len, v);
    d_->nodes_[i_].u.s.a = off;
    d_->nodes_[i_].u.s.b = len;
}

inline size_t MutValue::size() const noexcept {
    if (!valid()) return 0;
    const detail::MNode& n = d_->nodes_[i_];
    return (n.type == detail::M_ARRAY || n.type == detail::M_OBJECT) ? n.u.c.count : 0;
}

inline MutValue MutValue::operator[](size_t index) const noexcept {
    if (!is_array() || index >= size()) return {};
    uint32_t c = d_->nodes_[i_].u.c.first;
    for (size_t k = 0; k < index; ++k) c = d_->nodes_[c].next;
    return MutValue(d_, c);
}

inline MutValue MutValue::operator[](std::string_view key) const noexcept {
    if (!is_object()) return {};
    for (uint32_t m = d_->nodes_[i_].u.c.first; m; m = d_->nodes_[m].next) {
        if (d_->text(d_->nodes_[m].u.m.off, d_->nodes_[m].u.m.len) == key) return MutValue(d_, d_->nodes_[m].u.m.val);
    }
    return {};
}

template <typename Fn>
void MutValue::for_each_element(Fn&& fn) const {
    if (!is_array()) return;
    for (uint32_t c = d_->nodes_[i_].u.c.first; c;) {
        const uint32_t nx = d_->nodes_[c].next;
        fn(MutValue(d_, c));
        c = nx;
    }
}
template <typename Fn>
void MutValue::for_each_member(Fn&& fn) const {
    if (!is_object()) return;
    for (uint32_t m = d_->nodes_[i_].u.c.first; m;) {
        const uint32_t nx = d_->nodes_[m].next;
        fn(d_->text(d_->nodes_[m].u.m.off, d_->nodes_[m].u.m.len), MutValue(d_, d_->nodes_[m].u.m.val));
        m = nx;
    }
}

inline Error MutValue::push_back(MutValue v) {
    if (!is_array() || !v.valid() || v.d_ != d_) return Error::TypeMismatch;
    d_->link_last(*this, v);
    return Error::Ok;
}

inline Error MutValue::insert(size_t index, MutValue v) {
    if (!is_array() || !v.valid() || v.d_ != d_) return Error::TypeMismatch;
    detail::MNode& a = d_->nodes_[i_];
    if (index > a.u.c.count) return Error::KeyNotFound;
    if (index == a.u.c.count) { d_->link_last(*this, v); return Error::Ok; }
    d_->log_node(i_);
    d_->log_node(v.i_);
    d_->nodes_[v.i_].next = 0;
    if (index == 0) {
        d_->nodes_[v.i_].next = a.u.c.first;
        a.u.c.first = v.i_;
    } else {
        uint32_t prev = a.u.c.first;
        for (size_t k = 1; k < index; ++k) prev = d_->nodes_[prev].next;
        d_->log_node(prev);
        d_->nodes_[v.i_].next = d_->nodes_[prev].next;
        d_->nodes_[prev].next = v.i_;
    }
    ++a.u.c.count;
    return Error::Ok;
}

inline Error MutValue::erase(size_t index) {
    if (!is_array()) return Error::TypeMismatch;
    detail::MNode& a = d_->nodes_[i_];
    if (index >= a.u.c.count) return Error::KeyNotFound;
    uint32_t prev = 0, cur = a.u.c.first;
    for (size_t k = 0; k < index; ++k) { prev = cur; cur = d_->nodes_[cur].next; }
    d_->log_node(i_);
    d_->log_node(cur);
    const uint32_t nx = d_->nodes_[cur].next;
    if (prev) { d_->log_node(prev); d_->nodes_[prev].next = nx; } else a.u.c.first = nx;
    if (a.u.c.last == cur) a.u.c.last = prev;
    d_->nodes_[cur].next = 0;
    --a.u.c.count;
    return Error::Ok;
}

inline Error MutValue::replace(size_t index, MutValue v) {
    if (!is_array() || !v.valid() || v.d_ != d_) return Error::TypeMismatch;
    detail::MNode& a = d_->nodes_[i_];
    if (index >= a.u.c.count) return Error::KeyNotFound;
    uint32_t prev = 0, cur = a.u.c.first;
    for (size_t k = 0; k < index; ++k) { prev = cur; cur = d_->nodes_[cur].next; }
    d_->log_node(i_);
    d_->log_node(v.i_);
    d_->log_node(cur);
    d_->nodes_[v.i_].next = d_->nodes_[cur].next;
    if (prev) { d_->log_node(prev); d_->nodes_[prev].next = v.i_; } else a.u.c.first = v.i_;
    if (a.u.c.last == cur) a.u.c.last = v.i_;
    d_->nodes_[cur].next = 0;
    return Error::Ok;
}

inline Error MutValue::add(std::string_view key, MutValue v) {
    if (!is_object() || !v.valid() || v.d_ != d_) return Error::TypeMismatch;
    d_->link_last(*this, d_->make_member(key, v));
    return Error::Ok;
}

inline Error MutValue::set(std::string_view key, MutValue v) {
    if (!is_object() || !v.valid() || v.d_ != d_) return Error::TypeMismatch;
    for (uint32_t m = d_->nodes_[i_].u.c.first; m; m = d_->nodes_[m].next) {
        if (d_->text(d_->nodes_[m].u.m.off, d_->nodes_[m].u.m.len) == key) { d_->log_node(m); d_->nodes_[m].u.m.val = v.i_; return Error::Ok; }
    }
    return add(key, v);
}

inline Error MutValue::erase(std::string_view key) {
    if (!is_object()) return Error::TypeMismatch;
    detail::MNode& o = d_->nodes_[i_];
    uint32_t prev = 0;
    for (uint32_t m = o.u.c.first; m; prev = m, m = d_->nodes_[m].next) {
        if (d_->text(d_->nodes_[m].u.m.off, d_->nodes_[m].u.m.len) != key) continue;
        d_->log_node(i_);
        d_->log_node(m);
        const uint32_t nx = d_->nodes_[m].next;
        if (prev) { d_->log_node(prev); d_->nodes_[prev].next = nx; } else o.u.c.first = nx;
        if (o.u.c.last == m) o.u.c.last = prev;
        d_->nodes_[m].next = 0;
        --o.u.c.count;
        return Error::Ok;
    }
    return Error::KeyNotFound;
}

inline MutValue MutValue::at_pointer(std::string_view ptr) const noexcept {
    MutValue cur = *this;
    if (!cur.valid()) return {};
    if (ptr.empty()) return cur;
    if (ptr[0] != '/') return {};
    std::string tok;
    size_t pos = 0;
    while (pos < ptr.size()) {
        ++pos;
        size_t e = ptr.find('/', pos);
        if (e == std::string_view::npos) e = ptr.size();
        tok.clear();
        for (size_t k = pos; k < e; ++k) {
            if (ptr[k] == '~' && k + 1 < e && (ptr[k + 1] == '0' || ptr[k + 1] == '1')) { tok += ptr[k + 1] == '0' ? '~' : '/'; ++k; }
            else if (ptr[k] == '~') return {};
            else tok += ptr[k];
        }
        pos = e;
        if (cur.is_object()) {
            cur = cur[std::string_view(tok)];
        } else if (cur.is_array()) {
            if (tok.empty() || (tok.size() > 1 && tok[0] == '0') || tok.size() > 18) return {};
            size_t idx = 0;
            for (char c : tok) { if (c < '0' || c > '9') return {}; idx = idx * 10 + static_cast<size_t>(c - '0'); }
            cur = cur[idx];
        } else {
            return {};
        }
        if (!cur.valid()) return {};
    }
    return cur;
}

// ---------------------------------------------------------------------------------------
// Copying and parsing into a MutDoc
// ---------------------------------------------------------------------------------------
inline MutValue MutDoc::import(const Value& v) {
    if (!v.valid()) return {};
    const Document& d = *v.document();
    struct Open { MutValue container; bool object; bool have_key; };
    std::vector<Open> stack;
    MutValue top;
    std::string key;
    size_t i = v.tape_index();
    const size_t stop = d.next(i);
    auto place = [&](MutValue n) {
        if (stack.empty()) { top = n; return; }
        Open& o = stack.back();
        if (o.object) { link_last(o.container, make_member(key, n)); o.have_key = false; }
        else link_last(o.container, n);
    };
    while (i < stop) {
        const uint64_t w = d.word(i);
        const uint8_t t = detail::tag_of(w);
        if (t == detail::T_ARR_END || t == detail::T_OBJ_END) { stack.pop_back(); ++i; continue; }
        if (!stack.empty() && stack.back().object && !stack.back().have_key) {  // a key
            key.assign(d.string_at(i));
            stack.back().have_key = true;
            i += detail::wide_tag(t) ? 2 : 1;
            continue;
        }
        switch (t) {
            case detail::T_NULL: place(null()); ++i; break;
            case detail::T_FALSE: place(boolean(false)); ++i; break;
            case detail::T_TRUE: place(boolean(true)); ++i; break;
            case detail::T_INT: place(integer(static_cast<int64_t>(w << 8) >> 8)); ++i; break;
            case detail::T_INT64: place(integer(static_cast<int64_t>(d.word(i + 1)))); i += 2; break;
            case detail::T_UINT64: place(uinteger(d.word(i + 1))); i += 2; break;
            case detail::T_DOUBLE: { double x; const uint64_t b = d.word(i + 1); std::memcpy(&x, &b, 8); place(real(x)); i += 2; break; }
            case detail::T_STR: case detail::T_STRD: place(string(d.string_at(i))); ++i; break;
            case detail::T_STRL: case detail::T_STRDL: case detail::T_STRE: case detail::T_STRP: place(string(d.string_at(i))); i += 2; break;
            case detail::T_ARR: case detail::T_OBJ: {
                const bool obj = t == detail::T_OBJ;
                MutValue c = obj ? object() : array();
                place(c);
                stack.push_back({c, obj, false});
                ++i;
                break;
            }
            default: ++i; break;
        }
    }
    return top;
}

inline MutValue MutDoc::import(MutValue v) {
    if (!v.valid()) return {};
    // iterative deep copy: (source node, destination container) work list
    struct Job { uint32_t src; MutValue dst_parent; std::string key; bool has_key; };
    MutValue result;
    std::vector<Job> work;
    work.push_back({v.i_, MutValue(), {}, false});
    const MutDoc* sd = v.d_;
    // copy the source nodes' data first: v.d_ may be this document, whose vectors can grow
    while (!work.empty()) {
        Job j = std::move(work.back());
        work.pop_back();
        const detail::MNode n = sd->nodes_[j.src];  // by value: nodes_ may reallocate below
        MutValue copy;
        switch (n.type) {
            case detail::M_STRING: copy = string(std::string(sd->text(n.u.s.a, n.u.s.b))); break;
            case detail::M_ARRAY: copy = array(); break;
            case detail::M_OBJECT: copy = object(); break;
            default: copy = make(n.type); node(copy).u.s.a = n.u.s.a; break;
        }
        if (!j.dst_parent.valid()) result = copy;
        else if (j.has_key) link_last(j.dst_parent, make_member(j.key, copy));
        else link_last(j.dst_parent, copy);
        if (n.type == detail::M_ARRAY || n.type == detail::M_OBJECT) {
            // push children in reverse so they are linked in order
            std::vector<uint32_t> kids;
            for (uint32_t c = n.u.c.first; c; c = sd->nodes_[c].next) kids.push_back(c);
            for (size_t k = kids.size(); k-- > 0;) {
                const uint32_t c = kids[k];
                if (n.type == detail::M_OBJECT) {
                    const detail::MNode& m = sd->nodes_[c];
                    work.push_back({m.u.m.val, copy, std::string(sd->text(m.u.m.off, m.u.m.len)), true});
                } else {
                    work.push_back({c, copy, {}, false});
                }
            }
        }
    }
    return result;
}

namespace detail {
// The SAX events of a document, turned into MutDoc nodes in one pass with direct arena writes.
struct MutBuilder {
    struct Frame { uint32_t node; bool is_obj; };
    MutDoc& doc;
    Frame frames[64];
    size_t depth = 0;
    std::vector<Frame> deep;
    uint32_t pending_member = 0;
    uint32_t top = 0;
    bool strict_clean = true;

    MutBuilder(MutDoc& d, bool clean) : doc(d), strict_clean(clean) {}

    HYPERJSON_INLINE Frame& top_frame() noexcept {
        return HYPERJSON_LIKELY(depth <= 64) ? frames[depth - 1] : deep.back();
    }
    HYPERJSON_INLINE void push(uint32_t node, bool is_obj) {
        if (HYPERJSON_LIKELY(depth < 64)) frames[depth] = {node, is_obj};
        else deep.push_back({node, is_obj});
        ++depth;
    }
    HYPERJSON_INLINE void pop() noexcept {
        --depth;
        if (HYPERJSON_UNLIKELY(depth >= 64)) deep.pop_back();
    }
    HYPERJSON_INLINE uint32_t alloc(uint8_t type, uint8_t flags = 0) {
        const uint32_t id = static_cast<uint32_t>(doc.nodes_.size());
        MNode nd;
        nd.type = type;
        nd.flags = flags;
        doc.nodes_.push_back(nd);
        return id;
    }
    HYPERJSON_INLINE void link(uint32_t parent, uint32_t child) noexcept {
        MNode& p = doc.nodes_[parent];
        if (p.u.c.last) doc.nodes_[p.u.c.last].next = child; else p.u.c.first = child;
        p.u.c.last = child;
        ++p.u.c.count;
    }
    HYPERJSON_INLINE void store_raw(uint64_t& off, uint64_t& len, std::string_view s, bool esc) {
        off = doc.arena_.sz;
        const size_t n = s.size();
        doc.arena_.ensure_extra(n + 16);
        if (HYPERJSON_LIKELY(!esc)) {
            len = n;
            if (HYPERJSON_LIKELY(n <= 16)) {
                // s points into padded/overreadable JSON input; arena_ has +16 slack
                char t[16];
                std::memcpy(t, s.data(), 16);
                std::memcpy(doc.arena_.ptr + off, t, 16);
            } else {
                std::memcpy(doc.arena_.ptr + off, s.data(), n);
            }
            doc.arena_.sz = off + n;
        } else {
            const size_t w = unescape(s, doc.arena_.ptr + off);
            doc.arena_.sz = off + w;
            len = w;
        }
    }
    HYPERJSON_INLINE void place(uint32_t id) noexcept {
        if (HYPERJSON_UNLIKELY(depth == 0)) { top = id; return; }
        const Frame& f = top_frame();
        if (f.is_obj) doc.nodes_[pending_member].u.m.val = id;
        else link(f.node, id);
    }
    HYPERJSON_INLINE void on_object_begin() { const uint32_t id = alloc(M_OBJECT); place(id); push(id, true); }
    HYPERJSON_INLINE void on_object_end() noexcept { pop(); }
    HYPERJSON_INLINE void on_array_begin() { const uint32_t id = alloc(M_ARRAY); place(id); push(id, false); }
    HYPERJSON_INLINE void on_array_end() noexcept { pop(); }
    HYPERJSON_INLINE void on_key(std::string_view k, bool esc) {
        uint64_t off, len;
        store_raw(off, len, k, esc);
        const uint32_t m = alloc(M_MEMBER, (!esc && strict_clean) ? uint8_t{1} : uint8_t{0});
        MNode& nd = doc.nodes_[m];
        nd.u.m.off = off;
        nd.u.m.len = static_cast<uint32_t>(len);
        link(top_frame().node, m);
        pending_member = m;
    }
    HYPERJSON_INLINE void on_string(std::string_view s, bool esc) {
        uint64_t off, len;
        store_raw(off, len, s, esc);
        const uint32_t id = alloc(M_STRING, (!esc && strict_clean) ? uint8_t{1} : uint8_t{0});
        MNode& nd = doc.nodes_[id];
        nd.u.s.a = off;
        nd.u.s.b = len;
        place(id);
    }
    HYPERJSON_INLINE void on_int64(int64_t v, const char*) { const uint32_t id = alloc(M_INT); doc.nodes_[id].u.s.a = static_cast<uint64_t>(v); place(id); }
    HYPERJSON_INLINE void on_uint64(uint64_t v, const char*) { const uint32_t id = alloc(M_UINT); doc.nodes_[id].u.s.a = v; place(id); }
    HYPERJSON_INLINE void on_double(double v, const char*) { const uint32_t id = alloc(M_DOUBLE); std::memcpy(&doc.nodes_[id].u.s.a, &v, 8); place(id); }
    HYPERJSON_INLINE void on_bool(bool v) { place(alloc(v ? M_TRUE : M_FALSE)); }
    HYPERJSON_INLINE void on_null() { place(alloc(M_NULL)); }
};
}  // namespace detail

inline Error MutDoc::parse(std::string_view json, const Options& opt) {
    const size_t est_nodes = json.size() / 20 + 16;
    if (nodes_.capacity() < nodes_.size() + est_nodes) nodes_.reserve(nodes_.size() + est_nodes);
    const size_t est_arena = json.size() * 5 / 8 + 64;
    if (arena_.capacity() < arena_.size() + est_arena) arena_.reserve(arena_.size() + est_arena);
    detail::MutBuilder b(*this, !opt.allow_invalid_unicode);
    const Error e = parse_sax(json, b, opt);
    if (e != Error::Ok) return e;
    root_ = b.top;
    return Error::Ok;
}

inline void MutDoc::compact() {
    if (!root_) return;
    MutDoc fresh;
    fresh.root_ = fresh.import(root()).i_;
    nodes_ = std::move(fresh.nodes_);
    arena_ = std::move(fresh.arena_);
    root_ = fresh.root_;
}

// ---------------------------------------------------------------------------------------
// Serialization
// ---------------------------------------------------------------------------------------
inline Error MutValue::write(Writer& w) const {
    if (!valid()) return Error::TypeMismatch;
    // Forward-order iterative DFS: each open container keeps the next sibling to visit,
    // so children are emitted in order with no per-container reversal allocation.
    struct Frame { uint32_t next; bool is_obj; };
    Frame frames[64];
    size_t nf = 0;
    std::vector<Frame> deep;
    auto push = [&](uint32_t first, bool is_obj) {
        if (HYPERJSON_LIKELY(nf < 64)) frames[nf] = {first, is_obj};
        else deep.push_back({first, is_obj});
        ++nf;
    };
    auto emit_value = [&](uint32_t vnode) {
        const detail::MNode& v = d_->nodes_[vnode];
        switch (v.type) {
            case detail::M_NULL: w.null(); break;
            case detail::M_FALSE: w.boolean(false); break;
            case detail::M_TRUE: w.boolean(true); break;
            case detail::M_INT: w.int64(static_cast<int64_t>(v.u.s.a)); break;
            case detail::M_UINT: w.uint64(v.u.s.a); break;
            case detail::M_DOUBLE: { double x; std::memcpy(&x, &v.u.s.a, 8); w.real(x); break; }
            case detail::M_STRING: w.string(d_->text(v.u.s.a, v.u.s.b)); break;
            case detail::M_ARRAY:
                w.begin_array();
                if (v.u.c.first) push(v.u.c.first, false); else w.end_array();
                break;
            case detail::M_OBJECT:
                w.begin_object();
                if (v.u.c.first) push(v.u.c.first, true); else w.end_object();
                break;
            default: break;
        }
    };
    emit_value(i_);
    while (nf > 0) {
        Frame& f = HYPERJSON_LIKELY(nf <= 64) ? frames[nf - 1] : deep.back();
        const uint32_t cur = f.next;
        if (cur == 0) {
            const bool obj = f.is_obj;
            --nf;
            if (HYPERJSON_UNLIKELY(nf >= 64)) deep.pop_back();
            if (obj) w.end_object(); else w.end_array();
            continue;
        }
        const detail::MNode& n = d_->nodes_[cur];
        f.next = n.next;
        if (n.type == detail::M_MEMBER) {
            w.key(d_->text(n.u.m.off, n.u.m.len));
            emit_value(n.u.m.val);
        } else {
            emit_value(cur);
        }
    }
    return w.status();
}

inline std::string MutDoc::serialize_compact(uint32_t root, bool newline_at_end) const {
    detail::OutBuf out;
    if (!out.room(arena_.size() + nodes_.size() * 6 + 64)) return {};
    const detail::MNode* const ns = nodes_.data();
    const char* const ar = arena_.data();
    const size_t ar_sz = arena_.size();
    char* p = out.p;
    char* limit = out.p + out.cap - 64;
    uint32_t fp_miss = 0;
    auto ensure = [&](size_t need) HYPERJSON_LAMBDA_INLINE -> bool {
        if (HYPERJSON_LIKELY(p + need <= limit)) return true;
        out.n = static_cast<size_t>(p - out.p);
        if (!out.grow(need)) return false;
        p = out.p + out.n;
        limit = out.p + out.cap - 64;
        return true;
    };
    auto put_str = [&](uint64_t off, uint64_t len, uint8_t flags) HYPERJSON_LAMBDA_INLINE -> bool {
        const size_t n = static_cast<size_t>(len);
        if (HYPERJSON_LIKELY(flags & 1u)) {
            if (HYPERJSON_UNLIKELY(!ensure(n + 4))) return false;
            *p++ = '"';
            if (HYPERJSON_LIKELY(n <= 16 && off + 16 <= ar_sz)) {
                char t[16];
                std::memcpy(t, ar + off, 16);
                std::memcpy(p, t, 16);
                p += n;
            } else {
                std::memcpy(p, ar + off, n);
                p += n;
            }
            *p++ = '"';
            return true;
        }
        if (HYPERJSON_UNLIKELY(!ensure(n * 6 + 4))) return false;
        *p++ = '"';
        p = detail::escape_body<false, false>(ar + off, n, p);
        *p++ = '"';
        return true;
    };
    struct Frame { uint32_t next; uint8_t flags; };  // bit 0: is_obj, bit 1: has_emitted
    Frame frames[64];
    size_t nf = 0;
    std::vector<Frame> deep;
    auto push = [&](uint32_t first, bool is_obj) HYPERJSON_LAMBDA_INLINE {
        const Frame fr{first, static_cast<uint8_t>(is_obj ? 1u : 0u)};
        if (HYPERJSON_LIKELY(nf < 64)) frames[nf] = fr;
        else deep.push_back(fr);
        ++nf;
    };
    auto emit_value = [&](uint32_t vnode) HYPERJSON_LAMBDA_INLINE -> bool {
        const detail::MNode& v = ns[vnode];
        switch (v.type) {
            case detail::M_NULL:
                std::memcpy(p, "null", 4); p += 4;
                return true;
            case detail::M_FALSE:
                std::memcpy(p, "false", 5); p += 5;
                return true;
            case detail::M_TRUE:
                std::memcpy(p, "true", 4); p += 4;
                return true;
            case detail::M_INT:
                p = detail::write_i64(static_cast<int64_t>(v.u.s.a), p);
                return true;
            case detail::M_UINT:
                p = detail::write_u64(v.u.s.a, p);
                return true;
            case detail::M_DOUBLE: {
                double x;
                std::memcpy(&x, &v.u.s.a, 8);
                if (HYPERJSON_UNLIKELY(!std::isfinite(x))) return false;
                const auto dr = detail::write_double_adaptive(x, p, fp_miss);
                p = dr.end;
                fp_miss = dr.fp_miss;
                return true;
            }
            case detail::M_STRING:
                return put_str(v.u.s.a, v.u.s.b, v.flags);
            case detail::M_ARRAY:
                *p++ = '[';
                if (v.u.c.first) push(v.u.c.first, false); else *p++ = ']';
                return true;
            case detail::M_OBJECT:
                *p++ = '{';
                if (v.u.c.first) push(v.u.c.first, true); else *p++ = '}';
                return true;
            default:
                return true;
        }
    };
    if (HYPERJSON_UNLIKELY(!ensure(40) || !emit_value(root))) return {};
    while (nf > 0) {
        if (HYPERJSON_UNLIKELY(!ensure(40))) return {};
        Frame& f = HYPERJSON_LIKELY(nf <= 64) ? frames[nf - 1] : deep.back();
        const uint32_t cur = f.next;
        if (cur == 0) {
            const bool obj = (f.flags & 1u) != 0;
            --nf;
            if (HYPERJSON_UNLIKELY(nf >= 64)) deep.pop_back();
            *p++ = obj ? '}' : ']';
            continue;
        }
        const detail::MNode& n = ns[cur];
        f.next = n.next;
        if (f.flags & 2u) *p++ = ','; else f.flags |= 2u;
        if (n.type == detail::M_MEMBER) {
            if (HYPERJSON_UNLIKELY(!put_str(n.u.m.off, n.u.m.len, n.flags))) return {};
            *p++ = ':';
            if (HYPERJSON_UNLIKELY(!ensure(40) || !emit_value(n.u.m.val))) return {};
        } else {
            if (HYPERJSON_UNLIKELY(!emit_value(cur))) return {};
        }
    }
    if (newline_at_end) {
        if (HYPERJSON_UNLIKELY(!ensure(2))) return {};
        *p++ = '\n';
    }
    return std::string(out.p, static_cast<size_t>(p - out.p));
}

inline std::string MutValue::to_string(const WriteOptions& opt) const {
    if (!valid()) return {};
    if (!opt.indent && !opt.escape_slash && !opt.escape_unicode && !opt.allow_nan_inf && !opt.nan_inf_as_null) {
        return d_->serialize_compact(i_, opt.newline_at_end);
    }
    Writer w(opt);
    if (write(w) != Error::Ok) return {};
    w.finish();
    return w.str();
}

// ---------------------------------------------------------------------------------------
// Equality
// ---------------------------------------------------------------------------------------
namespace detail {
// Numbers compare by value across representations (1 == 1.0).
inline bool numbers_equal(const MutValue& a, const MutValue& b) {
    const Type ta = a.type(), tb = b.type();
    if (ta == Type::Double || tb == Type::Double) {
        double x, y;
        a.get_double(x);
        b.get_double(y);
        if (ta != Type::Double || tb != Type::Double) {  // an integer against a double: exact comparison
            const MutValue& iv = ta == Type::Double ? b : a;
            const double dv = ta == Type::Double ? x : y;
            if (dv != std::floor(dv) || dv >= 18446744073709551616.0 || dv < -9223372036854775808.0) return false;
            int64_t i;
            uint64_t u;
            if (iv.get_int64(i) == Error::Ok) return dv < 9223372036854775808.0 && static_cast<int64_t>(dv) == i;
            return iv.get_uint64(u) == Error::Ok && dv >= 0 && static_cast<uint64_t>(dv) == u;
        }
        return x == y;
    }
    int64_t i, j;
    uint64_t u, v;
    if (ta == Type::Int64 && tb == Type::Int64) return a.get_int64(i) == Error::Ok && b.get_int64(j) == Error::Ok && i == j;
    if (ta == Type::UInt64 && tb == Type::UInt64) return a.get_uint64(u) == Error::Ok && b.get_uint64(v) == Error::Ok && u == v;
    return false;  // an int64 and a uint64 value can only be equal if both fit one of them, which they do not
}
}  // namespace detail

inline bool equals(MutValue a, MutValue b) {
    std::vector<std::pair<MutValue, MutValue>> work;
    work.emplace_back(a, b);
    while (!work.empty()) {
        auto [x, y] = work.back();
        work.pop_back();
        if (!x.valid() || !y.valid()) return false;
        const Type t = x.type();
        if (x.is_number() && y.is_number()) { if (!detail::numbers_equal(x, y)) return false; continue; }
        if (t != y.type()) return false;
        switch (t) {
            case Type::Null: break;
            case Type::Bool: if (x.as_bool() != y.as_bool()) return false; break;
            case Type::String: if (x.as_string() != y.as_string()) return false; break;
            case Type::Array: {
                if (x.size() != y.size()) return false;
                std::vector<MutValue> ys;
                ys.reserve(y.size());
                y.for_each_element([&](MutValue v) { ys.push_back(v); });
                size_t k = 0;
                x.for_each_element([&](MutValue v) { work.emplace_back(v, ys[k++]); });
                break;
            }
            case Type::Object: {
                if (x.size() != y.size()) return false;
                // every member of x must have an equal one in y; the first of equal keys counts
                std::unordered_map<std::string_view, MutValue> ym;
                ym.reserve(y.size());
                y.for_each_member([&](std::string_view k, MutValue v) { ym.emplace(k, v); });
                bool ok = true;
                x.for_each_member([&](std::string_view k, MutValue v) {
                    auto it = ym.find(k);
                    if (it == ym.end()) ok = false; else work.emplace_back(v, it->second);
                });
                if (!ok) return false;
                break;
            }
            default: break;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------------------
// JSON Patch (RFC 6902) and JSON Merge Patch (RFC 7396)
// ---------------------------------------------------------------------------------------
namespace detail {

// The container holding the value at `tokens` (all but the last token), or invalid.
inline MutValue walk_to_parent(MutValue root, const std::vector<std::string>& tokens) {
    MutValue cur = root;
    for (size_t k = 0; k + 1 < tokens.size(); ++k) {
        if (cur.is_object()) {
            cur = cur[std::string_view(tokens[k])];
        } else if (cur.is_array()) {
            size_t idx;
            if (!parse_index(tokens[k], idx)) return {};
            cur = cur[idx];
        } else {
            return {};
        }
        if (!cur.valid()) return {};
    }
    return cur;
}

inline Error patch_add(MutDoc& doc, const std::string& path, MutValue value) {
    std::vector<std::string> tk;
    if (!pointer_tokens(path, tk)) return Error::PatchFailed;
    if (tk.empty()) { doc.set_root(value); return Error::Ok; }
    MutValue parent = walk_to_parent(doc.root(), tk);
    if (!parent.valid()) return Error::KeyNotFound;
    const std::string& last = tk.back();
    if (parent.is_object()) return parent.set(last, value);
    if (parent.is_array()) {
        if (last == "-") return parent.push_back(value);
        size_t idx;
        if (!parse_index(last, idx)) return Error::PatchFailed;
        return parent.insert(idx, value);
    }
    return Error::PatchFailed;
}

// Detaches and returns the value at path; invalid if it does not exist.
inline MutValue patch_remove(MutDoc& doc, const std::string& path, Error& err) {
    std::vector<std::string> tk;
    err = Error::Ok;
    if (!pointer_tokens(path, tk)) { err = Error::PatchFailed; return {}; }
    if (tk.empty()) { MutValue r = doc.root(); doc.set_root(MutValue()); return r; }
    MutValue parent = walk_to_parent(doc.root(), tk);
    if (!parent.valid()) { err = Error::KeyNotFound; return {}; }
    const std::string& last = tk.back();
    if (parent.is_object()) {
        MutValue v = parent[std::string_view(last)];
        if (!v.valid()) { err = Error::KeyNotFound; return {}; }
        parent.erase(std::string_view(last));
        return v;
    }
    if (parent.is_array()) {
        size_t idx;
        if (!parse_index(last, idx)) { err = Error::PatchFailed; return {}; }
        MutValue v = parent[idx];
        if (!v.valid()) { err = Error::KeyNotFound; return {}; }
        parent.erase(idx);
        return v;
    }
    err = Error::PatchFailed;
    return {};
}

inline bool is_prefix_path(const std::string& from, const std::string& to) {  // from is a proper prefix of to
    return to.size() > from.size() && to.compare(0, from.size(), from) == 0 && to[from.size()] == '/';
}

}  // namespace detail

// Applies an RFC 6902 patch (an array of operations) to the document. All or nothing: on an
// error the document is left as it was.
inline Error apply_patch(MutDoc& doc, const Value& patch) {
    if (!patch.is_array()) return Error::PatchFailed;
    detail::MutUndoLog undo;
    undo.orig_nodes = doc.nodes_.size();
    undo.orig_arena = doc.arena_.size();
    undo.orig_root = doc.root_;
    struct UndoGuard {
        MutDoc& d;
        explicit UndoGuard(MutDoc& doc_, detail::MutUndoLog* u) noexcept : d(doc_) { d.undo_ = u; }
        ~UndoGuard() { d.undo_ = nullptr; }
    } guard(doc, &undo);
    auto fail = [&](Error e) { doc.undo_ = nullptr; doc.restore_undo(undo); return e; };
    for (Value op : patch.array()) {
        if (!op.is_object()) return fail(Error::PatchFailed);
        const std::string_view name = op["op"].as_string();
        Value path_v = op["path"];
        if (!path_v.is_string()) return fail(Error::PatchFailed);
        const std::string path(path_v.as_string());
        Error e = Error::Ok;
        if (name == "add") {
            if (!op["value"].valid()) return fail(Error::PatchFailed);
            e = detail::patch_add(doc, path, doc.import(op["value"]));
        } else if (name == "remove") {
            detail::patch_remove(doc, path, e);
        } else if (name == "replace") {
            if (!op["value"].valid()) return fail(Error::PatchFailed);
            std::vector<std::string> tk;
            if (!detail::pointer_tokens(path, tk)) return fail(Error::PatchFailed);
            if (!doc.root().at_pointer(path).valid()) return fail(Error::KeyNotFound);
            MutValue replacement = doc.import(op["value"]);
            if (tk.empty()) { doc.set_root(replacement); }
            else {
                MutValue parent = detail::walk_to_parent(doc.root(), tk);
                if (parent.is_object()) e = parent.set(tk.back(), replacement);
                else { size_t idx = 0; detail::parse_index(tk.back(), idx); e = parent.replace(idx, replacement); }
            }
        } else if (name == "move" || name == "copy") {
            Value from_v = op["from"];
            if (!from_v.is_string()) return fail(Error::PatchFailed);
            const std::string from(from_v.as_string());
            if (name == "move") {
                if (from == path) {  // moving a value onto itself changes nothing, but it must exist
                    if (!doc.root().at_pointer(from).valid()) return fail(Error::KeyNotFound);
                    continue;
                }
                if (detail::is_prefix_path(from, path)) return fail(Error::PatchFailed);
                MutValue moved = detail::patch_remove(doc, from, e);
                if (e != Error::Ok) return fail(e);
                e = detail::patch_add(doc, path, moved);
            } else {
                MutValue src = doc.root().at_pointer(from);
                if (!src.valid()) return fail(Error::KeyNotFound);
                e = detail::patch_add(doc, path, doc.import(src));
            }
        } else if (name == "test") {
            if (!op["value"].valid()) return fail(Error::PatchFailed);
            MutValue target = doc.root().at_pointer(path);
            if (!target.valid()) return fail(Error::KeyNotFound);
            MutDoc tmp;
            if (!equals(target, tmp.import(op["value"]))) return fail(Error::PatchFailed);
        } else {
            return fail(Error::PatchFailed);
        }
        if (e != Error::Ok) return fail(e);
    }
    doc.undo_ = nullptr;
    return Error::Ok;
}

inline Error apply_patch(MutDoc& doc, std::string_view patch_json) {
    Document p;
    const Error e = p.parse(patch_json);
    return e != Error::Ok ? e : apply_patch(doc, p.root());
}

// RFC 7396: null removes a member, objects merge recursively, anything else replaces.
inline Error merge_patch(MutDoc& doc, const Value& patch) {
    if (!patch.valid()) return Error::TypeMismatch;
    if (!patch.is_object()) { doc.set_root(doc.import(patch)); return Error::Ok; }
    if (!doc.root().is_object()) doc.set_root(doc.object());
    struct Job { MutValue target; Value patch; };
    std::vector<Job> work;
    work.push_back({doc.root(), patch});
    while (!work.empty()) {
        Job j = work.back();
        work.pop_back();
        for (Member m : j.patch.object()) {
            if (m.value.is_null()) { j.target.erase(m.key); continue; }
            if (m.value.is_object()) {
                MutValue child = j.target[m.key];
                if (!child.is_object()) { child = doc.object(); j.target.set(m.key, child); }
                work.push_back({child, m.value});
            } else {
                j.target.set(m.key, doc.import(m.value));
            }
        }
    }
    return Error::Ok;
}

inline Error merge_patch(MutDoc& doc, std::string_view patch_json) {
    Document p;
    const Error e = p.parse(patch_json);
    return e != Error::Ok ? e : merge_patch(doc, p.root());
}

}  // namespace hyperjson
