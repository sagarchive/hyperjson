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
    uint32_t next = 0;             // next sibling (0 = last)
    uint32_t first = 0, last = 0;  // containers: first / last child. A member: first = its value node
    uint32_t count = 0;            // containers: number of children
    uint64_t a = 0, b = 0;         // int / uint / double bits; string: offset, length; member: key offset, length
};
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
    MutDoc() { nodes_.emplace_back(); }  // index 0 is "no node"
    MutDoc(const MutDoc&) = default;
    MutDoc& operator=(const MutDoc&) = default;
    MutDoc(MutDoc&&) = default;
    MutDoc& operator=(MutDoc&&) = default;

    MutValue null() { return make(detail::M_NULL); }
    MutValue boolean(bool v) { return make(v ? detail::M_TRUE : detail::M_FALSE); }
    MutValue integer(int64_t v) { MutValue n = make(detail::M_INT); node(n).a = static_cast<uint64_t>(v); return n; }
    MutValue uinteger(uint64_t v) { MutValue n = make(detail::M_UINT); node(n).a = v; return n; }
    MutValue real(double v) { MutValue n = make(detail::M_DOUBLE); std::memcpy(&node(n).a, &v, 8); return n; }
    MutValue string(std::string_view s) { MutValue n = make(detail::M_STRING); store(node(n).a, node(n).b, s); return n; }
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
    Snapshot snapshot() const { return {nodes_, arena_.size(), root_}; }
    void restore(Snapshot&& s) { nodes_ = std::move(s.nodes); arena_.resize(s.arena); root_ = s.root; }

private:
    friend class MutValue;
    detail::MNode& node(MutValue v) noexcept { return nodes_[v.i_]; }
    const detail::MNode& node(MutValue v) const noexcept { return nodes_[v.i_]; }
    MutValue make(uint8_t type) {
        nodes_.emplace_back();
        nodes_.back().type = type;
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
        store(node(m).a, node(m).b, key);
        node(m).first = v.i_;
        return m;
    }
    void link_last(MutValue parent, MutValue child) {
        detail::MNode& p = node(parent);
        if (p.last) nodes_[p.last].next = child.i_; else p.first = child.i_;
        p.last = child.i_;
        ++p.count;
    }

    std::vector<detail::MNode> nodes_;
    std::string arena_;
    uint32_t root_ = 0;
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
    if (n.type == detail::M_INT) { out = static_cast<int64_t>(n.a); return Error::Ok; }
    return n.type == detail::M_UINT ? Error::NumberOverflow : Error::TypeMismatch;
}
inline Error MutValue::get_uint64(uint64_t& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const detail::MNode& n = d_->nodes_[i_];
    if (n.type == detail::M_UINT) { out = n.a; return Error::Ok; }
    if (n.type == detail::M_INT) { if (static_cast<int64_t>(n.a) < 0) return Error::NumberOverflow; out = n.a; return Error::Ok; }
    return Error::TypeMismatch;
}
inline Error MutValue::get_double(double& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const detail::MNode& n = d_->nodes_[i_];
    switch (n.type) {
        case detail::M_INT: out = static_cast<double>(static_cast<int64_t>(n.a)); return Error::Ok;
        case detail::M_UINT: out = static_cast<double>(n.a); return Error::Ok;
        case detail::M_DOUBLE: std::memcpy(&out, &n.a, 8); return Error::Ok;
        default: return Error::TypeMismatch;
    }
}
inline Error MutValue::get_string(std::string_view& out) const noexcept {
    if (!valid() || d_->nodes_[i_].type != detail::M_STRING) return Error::TypeMismatch;
    out = d_->text(d_->nodes_[i_].a, d_->nodes_[i_].b);
    return Error::Ok;
}

inline void MutValue::set_null() noexcept { d_->nodes_[i_].type = detail::M_NULL; }
inline void MutValue::set_bool(bool v) noexcept { d_->nodes_[i_].type = v ? detail::M_TRUE : detail::M_FALSE; }
inline void MutValue::set_int64(int64_t v) noexcept { d_->nodes_[i_].type = detail::M_INT; d_->nodes_[i_].a = static_cast<uint64_t>(v); }
inline void MutValue::set_uint64(uint64_t v) noexcept { d_->nodes_[i_].type = detail::M_UINT; d_->nodes_[i_].a = v; }
inline void MutValue::set_double(double v) noexcept { d_->nodes_[i_].type = detail::M_DOUBLE; std::memcpy(&d_->nodes_[i_].a, &v, 8); }
inline void MutValue::set_string(std::string_view v) {
    d_->nodes_[i_].type = detail::M_STRING;
    uint64_t off, len;
    d_->store(off, len, v);
    d_->nodes_[i_].a = off;
    d_->nodes_[i_].b = len;
}

inline size_t MutValue::size() const noexcept {
    if (!valid()) return 0;
    const detail::MNode& n = d_->nodes_[i_];
    return (n.type == detail::M_ARRAY || n.type == detail::M_OBJECT) ? n.count : 0;
}

inline MutValue MutValue::operator[](size_t index) const noexcept {
    if (!is_array() || index >= size()) return {};
    uint32_t c = d_->nodes_[i_].first;
    for (size_t k = 0; k < index; ++k) c = d_->nodes_[c].next;
    return MutValue(d_, c);
}

inline MutValue MutValue::operator[](std::string_view key) const noexcept {
    if (!is_object()) return {};
    for (uint32_t m = d_->nodes_[i_].first; m; m = d_->nodes_[m].next) {
        if (d_->text(d_->nodes_[m].a, d_->nodes_[m].b) == key) return MutValue(d_, d_->nodes_[m].first);
    }
    return {};
}

template <typename Fn>
void MutValue::for_each_element(Fn&& fn) const {
    if (!is_array()) return;
    for (uint32_t c = d_->nodes_[i_].first; c;) {
        const uint32_t nx = d_->nodes_[c].next;
        fn(MutValue(d_, c));
        c = nx;
    }
}
template <typename Fn>
void MutValue::for_each_member(Fn&& fn) const {
    if (!is_object()) return;
    for (uint32_t m = d_->nodes_[i_].first; m;) {
        const uint32_t nx = d_->nodes_[m].next;
        fn(d_->text(d_->nodes_[m].a, d_->nodes_[m].b), MutValue(d_, d_->nodes_[m].first));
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
    if (index > a.count) return Error::KeyNotFound;
    if (index == a.count) { d_->link_last(*this, v); return Error::Ok; }
    d_->nodes_[v.i_].next = 0;
    if (index == 0) {
        d_->nodes_[v.i_].next = a.first;
        a.first = v.i_;
    } else {
        uint32_t prev = a.first;
        for (size_t k = 1; k < index; ++k) prev = d_->nodes_[prev].next;
        d_->nodes_[v.i_].next = d_->nodes_[prev].next;
        d_->nodes_[prev].next = v.i_;
    }
    ++a.count;
    return Error::Ok;
}

inline Error MutValue::erase(size_t index) {
    if (!is_array()) return Error::TypeMismatch;
    detail::MNode& a = d_->nodes_[i_];
    if (index >= a.count) return Error::KeyNotFound;
    uint32_t prev = 0, cur = a.first;
    for (size_t k = 0; k < index; ++k) { prev = cur; cur = d_->nodes_[cur].next; }
    const uint32_t nx = d_->nodes_[cur].next;
    if (prev) d_->nodes_[prev].next = nx; else a.first = nx;
    if (a.last == cur) a.last = prev;
    d_->nodes_[cur].next = 0;
    --a.count;
    return Error::Ok;
}

inline Error MutValue::replace(size_t index, MutValue v) {
    if (!is_array() || !v.valid() || v.d_ != d_) return Error::TypeMismatch;
    detail::MNode& a = d_->nodes_[i_];
    if (index >= a.count) return Error::KeyNotFound;
    uint32_t prev = 0, cur = a.first;
    for (size_t k = 0; k < index; ++k) { prev = cur; cur = d_->nodes_[cur].next; }
    d_->nodes_[v.i_].next = d_->nodes_[cur].next;
    if (prev) d_->nodes_[prev].next = v.i_; else a.first = v.i_;
    if (a.last == cur) a.last = v.i_;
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
    for (uint32_t m = d_->nodes_[i_].first; m; m = d_->nodes_[m].next) {
        if (d_->text(d_->nodes_[m].a, d_->nodes_[m].b) == key) { d_->nodes_[m].first = v.i_; return Error::Ok; }
    }
    return add(key, v);
}

inline Error MutValue::erase(std::string_view key) {
    if (!is_object()) return Error::TypeMismatch;
    detail::MNode& o = d_->nodes_[i_];
    uint32_t prev = 0;
    for (uint32_t m = o.first; m; prev = m, m = d_->nodes_[m].next) {
        if (d_->text(d_->nodes_[m].a, d_->nodes_[m].b) != key) continue;
        const uint32_t nx = d_->nodes_[m].next;
        if (prev) d_->nodes_[prev].next = nx; else o.first = nx;
        if (o.last == m) o.last = prev;
        d_->nodes_[m].next = 0;
        --o.count;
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
            case detail::M_STRING: copy = string(std::string(sd->text(n.a, n.b))); break;
            case detail::M_ARRAY: copy = array(); break;
            case detail::M_OBJECT: copy = object(); break;
            default: copy = make(n.type); node(copy).a = n.a; break;
        }
        if (!j.dst_parent.valid()) result = copy;
        else if (j.has_key) link_last(j.dst_parent, make_member(j.key, copy));
        else link_last(j.dst_parent, copy);
        if (n.type == detail::M_ARRAY || n.type == detail::M_OBJECT) {
            // push children in reverse so they are linked in order
            std::vector<uint32_t> kids;
            for (uint32_t c = n.first; c; c = sd->nodes_[c].next) kids.push_back(c);
            for (size_t k = kids.size(); k-- > 0;) {
                const uint32_t c = kids[k];
                if (n.type == detail::M_OBJECT) {
                    const detail::MNode& m = sd->nodes_[c];
                    work.push_back({m.first, copy, std::string(sd->text(m.a, m.b)), true});
                } else {
                    work.push_back({c, copy, {}, false});
                }
            }
        }
    }
    return result;
}

namespace detail {
// The SAX events of a document, turned into MutDoc nodes.
struct MutBuilder {
    MutDoc& doc;
    std::vector<MutValue> stack;
    std::string key;
    std::string scratch;
    MutValue top;
    bool have_key = false;

    explicit MutBuilder(MutDoc& d) : doc(d) {}
    void place(MutValue n) {
        if (stack.empty()) { top = n; return; }
        MutValue c = stack.back();
        if (c.is_object()) { c.add(key, n); } else { c.push_back(n); }
    }
    void on_object_begin() { MutValue o = doc.object(); place(o); stack.push_back(o); }
    void on_object_end() { stack.pop_back(); }
    void on_array_begin() { MutValue a = doc.array(); place(a); stack.push_back(a); }
    void on_array_end() { stack.pop_back(); }
    void on_key(std::string_view k, bool) { key.assign(unescape(k, scratch)); }
    void on_string(std::string_view s, bool) { place(doc.string(unescape(s, scratch))); }
    void on_int64(int64_t v, const char*) { place(doc.integer(v)); }
    void on_uint64(uint64_t v, const char*) { place(doc.uinteger(v)); }
    void on_double(double v, const char*) { place(doc.real(v)); }
    void on_bool(bool v) { place(doc.boolean(v)); }
    void on_null() { place(doc.null()); }
};
}  // namespace detail

inline Error MutDoc::parse(std::string_view json, const Options& opt) {
    detail::MutBuilder b(*this);
    const Error e = parse_sax(json, b, opt);
    if (e != Error::Ok) return e;
    root_ = b.top.i_;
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
    // a depth-first walk with an explicit stack: children are visited by following `next`
    struct Item { uint32_t node; bool is_member; };
    std::vector<Item> work;
    work.push_back({i_, false});
    constexpr uint32_t kClose = 0xFFFFFFFFu;
    std::vector<bool> closers;  // true = object
    while (!work.empty()) {
        const Item it = work.back();
        work.pop_back();
        if (it.node == kClose) {
            if (closers.back()) w.end_object(); else w.end_array();
            closers.pop_back();
            continue;
        }
        const detail::MNode& n = d_->nodes_[it.node];
        uint32_t vnode = it.node;
        if (n.type == detail::M_MEMBER) {
            w.key(d_->text(n.a, n.b));
            vnode = n.first;
        }
        const detail::MNode& v = d_->nodes_[vnode];
        switch (v.type) {
            case detail::M_NULL: w.null(); break;
            case detail::M_FALSE: w.boolean(false); break;
            case detail::M_TRUE: w.boolean(true); break;
            case detail::M_INT: w.int64(static_cast<int64_t>(v.a)); break;
            case detail::M_UINT: w.uint64(v.a); break;
            case detail::M_DOUBLE: { double x; std::memcpy(&x, &v.a, 8); w.real(x); break; }
            case detail::M_STRING: w.string(d_->text(v.a, v.b)); break;
            case detail::M_ARRAY:
            case detail::M_OBJECT: {
                const bool obj = v.type == detail::M_OBJECT;
                if (obj) w.begin_object(); else w.begin_array();
                closers.push_back(obj);
                work.push_back({kClose, false});
                std::vector<uint32_t> kids;
                for (uint32_t c = v.first; c; c = d_->nodes_[c].next) kids.push_back(c);
                for (size_t k = kids.size(); k-- > 0;) work.push_back({kids[k], obj});
                break;
            }
            default: break;
        }
    }
    return w.status();
}

inline std::string MutValue::to_string(const WriteOptions& opt) const {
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
    MutDoc::Snapshot snap = doc.snapshot();
    auto fail = [&](Error e) { doc.restore(std::move(snap)); return e; };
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
