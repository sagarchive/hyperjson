#pragma once
/**
 * hyperjson_dom.hpp — an immutable tree (Document / Value) built in one pass by the SAX parser.
 *
 * Layout: a tape of 64-bit words, top byte = type, low 56 bits = payload.
 *   null, true, false, small integers (56 bits), strings        1 word
 *   int64 beyond 56 bits, uint64, double                        2 words (tag, value)
 *   array / object      start word (index of its end word), the children, end word (child count)
 * A string word holds a 20-bit length and a 36-bit offset: into the input for text without
 * escapes (no copy is made), into a side arena for text that had to be decoded. Longer
 * strings take a second word. Skipping a container is O(1); an array's size is one read.
 *
 * Keys and strings are always the decoded text. Duplicate keys are kept; lookups find the
 * first. Large objects can get a hash index (Document::build_index) for repeated lookups.
 */
#include "hyperjson.hpp"
#include "hyperjson_write.hpp"

#include <atomic>
#include <bit>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace hyperjson {

enum class Type : uint8_t { Null, Bool, Int64, UInt64, Double, String, Array, Object };

class Document;
class Value;
class MutDoc;

namespace detail {
struct OutBuf;
template <bool Pretty, bool Checked = true> Error serialize_tape(const Document& d, size_t root, const WriteOptions& opt, OutBuf& out);
bool write_compact(const Document& d, size_t root, const WriteOptions& opt, OutBuf& out);
bool write_pretty(const Document& d, size_t root, const WriteOptions& opt, OutBuf& out);
inline Error write_value(const Document& d, size_t i, const WriteOptions& opt, OutBuf& out);

enum : uint8_t {
    T_NULL = 0, T_FALSE, T_TRUE, T_INT, T_INT64, T_UINT64, T_DOUBLE,
    T_STR, T_STRD, T_STRL, T_STRDL,
    T_STRE,  // a string with escapes, not decoded yet: [tag|raw offset][raw length]; decoded on first access
    T_STRP,  // the same, decoded: [tag|pointer to a block holding {length, bytes}][raw length]
    T_OBJ, T_OBJ_END, T_ARR, T_ARR_END, T_ROOT, T_ROOT_END
};
constexpr uint64_t kPayloadMask = (1ULL << 56) - 1;
constexpr uint64_t kOffMask = (1ULL << 36) - 1;
constexpr size_t kLongString = (1u << 20) - 1;  // lengths from here on take a second word
// Strings whose tape entry takes two words.
HYPERJSON_INLINE bool wide_tag(uint8_t t) noexcept { return t == T_STRL || t == T_STRDL || t == T_STRE || t == T_STRP; }
HYPERJSON_INLINE uint8_t tag_of(uint64_t w) noexcept { return static_cast<uint8_t>(w >> 56); }
HYPERJSON_INLINE uint64_t make_tag(uint8_t t, uint64_t payload) noexcept { return (static_cast<uint64_t>(t) << 56) | payload; }

inline uint64_t hash_bytes(const char* p, size_t n) noexcept {
    uint64_t h = 0x9E3779B97F4A7C15ULL ^ (n * 0xFF51AFD7ED558CCDULL);
    while (n >= 8) {
        h = (h ^ load_le64(p)) * 0xC2B2AE3D27D4EB4FULL;
        h ^= h >> 29;
        p += 8;
        n -= 8;
    }
    if (n) {
        uint64_t t = 0;
        std::memcpy(&t, p, n);
        h = (h ^ t) * 0xC2B2AE3D27D4EB4FULL;
        h ^= h >> 29;
    }
    h *= 0x165667B19E3779F9ULL;
    return h ^ (h >> 32);
}


// "/a/b~1c" -> ["a", "b/c"]. false for a malformed pointer.
inline bool pointer_tokens(std::string_view ptr, std::vector<std::string>& out) {
    out.clear();
    if (ptr.empty()) return true;
    if (ptr[0] != '/') return false;
    size_t pos = 0;
    while (pos < ptr.size()) {
        ++pos;
        size_t e = ptr.find('/', pos);
        if (e == std::string_view::npos) e = ptr.size();
        std::string tok;
        for (size_t k = pos; k < e; ++k) {
            if (ptr[k] == '~') {
                if (k + 1 >= e || (ptr[k + 1] != '0' && ptr[k + 1] != '1')) return false;
                tok += ptr[k + 1] == '0' ? '~' : '/';
                ++k;
            } else {
                tok += ptr[k];
            }
        }
        out.push_back(std::move(tok));
        pos = e;
    }
    return true;
}

inline bool parse_index(const std::string& tok, size_t& idx) {
    if (tok.empty() || (tok.size() > 1 && tok[0] == '0') || tok.size() > 18) return false;
    idx = 0;
    for (char c : tok) { if (c < '0' || c > '9') return false; idx = idx * 10 + static_cast<size_t>(c - '0'); }
    return true;
}

}  // namespace detail

// A handle to one value of a Document: valid while the Document lives and is not modified.
class Value {
public:
    Value() noexcept = default;

    bool valid() const noexcept { return doc_ != nullptr; }
    explicit operator bool() const noexcept { return valid(); }
    Type type() const noexcept;
    bool is_null() const noexcept { return valid() && type() == Type::Null; }
    bool is_bool() const noexcept { return valid() && type() == Type::Bool; }
    bool is_number() const noexcept { const Type t = type(); return valid() && (t == Type::Int64 || t == Type::UInt64 || t == Type::Double); }
    bool is_string() const noexcept { return valid() && type() == Type::String; }
    bool is_array() const noexcept { return valid() && type() == Type::Array; }
    bool is_object() const noexcept { return valid() && type() == Type::Object; }

    // Scalars. TypeMismatch if the value is of another kind (get_double also accepts integers;
    // get_int64 / get_uint64 accept an integer that fits).
    Error get_bool(bool& out) const noexcept;
    Error get_int64(int64_t& out) const noexcept;
    Error get_uint64(uint64_t& out) const noexcept;
    Error get_double(double& out) const noexcept;
    Error get_string(std::string_view& out) const noexcept;
    // With a fallback instead of an error.
    int64_t as_int64(int64_t dflt = 0) const noexcept { int64_t v; return get_int64(v) == Error::Ok ? v : dflt; }
    double as_double(double dflt = 0) const noexcept { double v; return get_double(v) == Error::Ok ? v : dflt; }
    bool as_bool(bool dflt = false) const noexcept { bool v; return get_bool(v) == Error::Ok ? v : dflt; }
    std::string_view as_string(std::string_view dflt = {}) const noexcept { std::string_view v; return get_string(v) == Error::Ok ? v : dflt; }

    // Arrays and objects: number of elements / members (one read).
    size_t size() const noexcept;
    // Array element (O(index)), or an invalid Value.
    Value operator[](size_t index) const noexcept;
    // Object member by key (the first one if the key repeats), or an invalid Value.
    Value operator[](std::string_view key) const noexcept;
    Value operator[](const char* key) const noexcept { return (*this)[std::string_view(key)]; }
    Value operator[](int index) const noexcept { return index < 0 ? Value() : (*this)[static_cast<size_t>(index)]; }  // so v[0] is unambiguous
    // RFC 6901 JSON Pointer, e.g. "/statuses/0/user/name". "" is the value itself.
    Value at_pointer(std::string_view pointer) const noexcept;

    class ArrayRange;
    class ObjectRange;
    ArrayRange array() const noexcept;     // for (Value v : value.array())
    ObjectRange object() const noexcept;   // for (Member m : value.object())  (m.key, m.value)

    // JSON text of this value.
    std::string to_string(const WriteOptions& opt = {}) const;
    Error write(Writer& w) const;
    Error write_to(std::string& out, const WriteOptions& opt = {}) const;  // out is replaced
    // Like yyjson_write: a malloc'd, NUL-terminated buffer the caller frees with std::free, or
    // nullptr on error. No copy into a std::string, so it is the fastest way out.
    char* write(size_t* len, const WriteOptions& opt = {}, Error* err = nullptr) const;

    size_t tape_index() const noexcept { return i_; }

    // Lower-level access for bindings (the C interface): iterate a container by tape index.
    static Value from_index(const Document* d, size_t i) noexcept { return Value(d, i); }
    size_t container_end() const noexcept;                 // tape index of an array's / object's end word
    size_t next_index() const noexcept;                    // the first word after this value
    std::string_view as_string_at_key() const noexcept;    // this tape word read as a string (an object member's key)
    size_t after_key() const noexcept;                     // the member's value index, when this word is a key
    const Document* document() const noexcept { return doc_; }

    bool operator==(const Value& o) const noexcept { return doc_ == o.doc_ && i_ == o.i_; }

private:
    friend class Document;
    friend struct ValueAccess;
    Value(const Document* d, size_t i) noexcept : doc_(d), i_(i) {}
    const Document* doc_ = nullptr;
    size_t i_ = 0;
};

struct Member {
    std::string_view key;
    Value value;
};

class Document {
public:
    Document() = default;
    ~Document() { std::free(tape_); }
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;
    Document(Document&& o) noexcept { take(o); }
    Document& operator=(Document&& o) noexcept {
        if (this != &o) { std::free(tape_); take(o); }
        return *this;
    }

    // Parses json (copied into a buffer the Document owns). On failure the Document is empty.
    Error parse(std::string_view json, const Options& opt = {}) {
        if (opt.allow_comments) {  // the tree keeps the text, so keep it without the comments
            std::string stripped;
            if (Error e = detail::strip_comments(json.data(), json.size(), stripped); e != Error::Ok) return e;
            owned_.assign(stripped.data(), stripped.size());
        } else {
            owned_.assign(json.data(), json.size());
        }
        return build(owned_.data(), owned_.size(), opt);
    }
    // Parses a buffer the Document takes over (no copy).
    Error parse(PaddedBuffer&& buf, const Options& opt = {}) {
        owned_ = std::move(buf);
        if (opt.allow_comments) {
            std::string stripped;
            if (Error e = detail::strip_comments(owned_.data(), owned_.size(), stripped); e != Error::Ok) return e;
            owned_.assign(stripped.data(), stripped.size());
        }
        return build(owned_.data(), owned_.size(), opt);
    }
    // Parses a buffer the caller keeps alive for as long as the Document is used (no copy).
    Error parse_borrowed(const PaddedBuffer& buf, const Options& opt = {}) { owned_ = PaddedBuffer(); return build(buf.data(), buf.size(), opt); }
    Error parse_file(const char* path, const Options& opt = {}) {
        if (!owned_.read_file(path)) return Error::UnexpectedEnd;
        return build(owned_.data(), owned_.size(), opt);
    }

    bool empty() const noexcept { return tape_n_ == 0; }
    Value root() const noexcept { return tape_n_ ? Value(this, 1) : Value(); }
    // Bytes held: the tape, the decoded-string arena, the index, and the input if owned.
    size_t memory_usage() const noexcept {
        return tape_n_ * 8 + arena_.capacity() + (lazy_ ? lazy_->bytes : 0) + pool_.capacity() * 8 + objs_.capacity() * 16 + owned_.cap;
    }
    size_t tape_words() const noexcept { return tape_n_; }

    // Hash tables for objects with at least min_keys members, so lookups by key are O(1).
    void build_index(size_t min_keys = 16);

    std::string to_string(const WriteOptions& opt = {}) const { return root().to_string(opt); }

private:
    friend class Value;
    friend class MutDoc;
    template <bool> friend struct TapeBuilder;
    template <bool Checked> Error build_tape(const char* data, size_t len, const Options& opt);
    template <bool P, bool C> friend Error detail::serialize_tape(const Document&, size_t, const WriteOptions&, detail::OutBuf&);
    friend Error detail::write_value(const Document&, size_t, const WriteOptions&, detail::OutBuf&);
    friend bool detail::write_compact(const Document&, size_t, const WriteOptions&, detail::OutBuf&);
    friend bool detail::write_pretty(const Document&, size_t, const WriteOptions&, detail::OutBuf&);

    void take(Document& o) noexcept {
        owned_ = std::move(o.owned_);
        base_ = owned_.ptr ? owned_.data() : o.base_;
        tape_ = o.tape_; tape_n_ = o.tape_n_; depth_ = o.depth_;
        arena_ = std::move(o.arena_);
        lazy_ = std::move(o.lazy_);
        has_lazy_ = o.has_lazy_;
        pool_ = std::move(o.pool_); objs_ = std::move(o.objs_);
        input_len_ = o.input_len_;
        o.tape_ = nullptr; o.tape_n_ = 0; o.base_ = nullptr;
    }
    Error build(const char* data, size_t len, const Options& opt);

    // Reads of a tape word. Only the words of lazily decoded strings are ever written after the
    // parse, so those reads are atomic (relaxed loads cost nothing).
    static HYPERJSON_INLINE uint64_t ld(const uint64_t* p) noexcept { return std::atomic_ref<uint64_t>(*const_cast<uint64_t*>(p)).load(std::memory_order_relaxed); }
    HYPERJSON_INLINE uint64_t word(size_t i) const noexcept { return ld(tape_ + i); }
    // First word after the value starting at tape index i.
    HYPERJSON_INLINE size_t next(size_t i) const noexcept {
        const uint64_t w = word(i);
        switch (detail::tag_of(w)) {
            case detail::T_OBJ: case detail::T_ARR: return (w & detail::kPayloadMask) + 1;
            case detail::T_INT64: case detail::T_UINT64: case detail::T_DOUBLE: case detail::T_STRL: case detail::T_STRDL: case detail::T_STRE: case detail::T_STRP: return i + 2;
            default: return i + 1;
        }
    }
    std::string_view string_at(size_t i) const noexcept {
        const uint64_t w = word(i);
        const uint8_t t = detail::tag_of(w);
        const size_t off = static_cast<size_t>(w & detail::kOffMask);
        switch (t) {
            case detail::T_STR: return std::string_view(base_ + off, static_cast<size_t>((w >> 36) & 0xFFFFF));
            case detail::T_STRD: return std::string_view(arena_.data() + off, static_cast<size_t>((w >> 36) & 0xFFFFF));
            case detail::T_STRL: return std::string_view(base_ + (w & detail::kPayloadMask), static_cast<size_t>(tape_[i + 1]));
            case detail::T_STRP: {
                // an acquire load pairs with the release store in decode_lazy, which published the block
                const uint64_t pw = std::atomic_ref<uint64_t>(const_cast<uint64_t&>(tape_[i])).load(std::memory_order_acquire);
                const char* b = reinterpret_cast<const char*>(static_cast<uintptr_t>(pw & detail::kPayloadMask));
                uint64_t n;
                std::memcpy(&n, b, 8);
                return std::string_view(b + 8, static_cast<size_t>(n));
            }
            case detail::T_STRE: return decode_lazy(i);
            default: return std::string_view(arena_.data() + (w & detail::kPayloadMask), static_cast<size_t>(tape_[i + 1]));
        }
    }
    size_t find_member(size_t obj, std::string_view key) const noexcept;  // index of the value, or SIZE_MAX

    PaddedBuffer owned_;
    const char* base_ = nullptr;   // raw string offsets are relative to this
    size_t input_len_ = 0;
    uint64_t* tape_ = nullptr;
    size_t tape_n_ = 0;
    size_t depth_ = 0;             // deepest container nesting in the tape (sizes pretty output)
    // Decodes the escaped string at tape index i on first use, under a lock, and publishes it by
    // rewriting the tape word (a release store); later reads take the lock-free path above.
    HYPERJSON_NOINLINE std::string_view decode_lazy(size_t i) const noexcept {
        std::lock_guard<std::mutex> lk(lazy_->mu);
        const uint64_t w = ld(tape_ + i);
        if (detail::tag_of(w) == detail::T_STRP) return string_at(i);
        const std::string_view raw(base_ + (w & detail::kPayloadMask), static_cast<size_t>(tape_[i + 1]));
        char* block = static_cast<char*>(std::malloc(raw.size() + 8 + 32));
        if (!block) return {};  // out of memory: an empty string rather than a crash in a noexcept getter
        const uint64_t n = unescape(raw, block + 8);
        std::memcpy(block, &n, 8);
        lazy_->blocks.push_back(block);
        lazy_->bytes += raw.size() + 40;
        std::atomic_ref<uint64_t>(const_cast<uint64_t&>(tape_[i])).store(detail::make_tag(detail::T_STRP, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(block))), std::memory_order_release);
        return std::string_view(block + 8, static_cast<size_t>(n));
    }
    struct Lazy {
        std::mutex mu;
        std::vector<char*> blocks;
        size_t bytes = 0;
        ~Lazy() { for (char* b : blocks) std::free(b); }
    };
    mutable std::unique_ptr<Lazy> lazy_;
    bool has_lazy_ = false;        // the parse left escaped strings undecoded
    std::string arena_;            // decoded keys
    std::vector<uint64_t> pool_;   // hash tables, see build_index
    std::vector<std::pair<uint64_t, uint64_t>> objs_;  // (object tape index, offset in pool_), sorted
};

// ---------------------------------------------------------------------------------------
// Building the tape: a SAX visitor that appends words.
// ---------------------------------------------------------------------------------------
#ifndef HYPERJSON_DOM_UNCHECKED_MAX
#define HYPERJSON_DOM_UNCHECKED_MAX (size_t(32) << 20)
#endif

// Checked = false sizes the tape for the worst case up front, so no store needs a capacity check:
// every tape word is paid for by at least one input byte (a two-word entry, such as a double, takes
// at least two bytes), so input_len + 2 words always suffice, and so does one frame per input byte
// for the container stack. That is 8 bytes of address space per input byte, of which only the part
// the tape fills is ever touched. Larger inputs use Checked = true, which grows the tape as it goes.
template <bool Checked>
struct TapeBuilder {
    Document& doc;
    const char* base;
    uint64_t* t;       // the tape
    uint64_t* w;       // next word to write
    uint64_t* wend;    // end of the allocation
    size_t cnt = 0;    // children seen so far in the open container (keys and values; halved for objects)
    struct Frame { uint64_t* start; size_t cnt; };
    Frame* st;
    Frame* sp;
    Frame* st_end;
    Frame* hi;         // the deepest the stack has been
    Error err = Error::Ok;

    TapeBuilder(Document& d, const char* b, size_t input_len, size_t max_depth) : doc(d), base(b) {
        const size_t cap = Checked ? input_len / 8 + 64 : input_len + 64;
        const size_t frames = Checked ? 64 : (max_depth < input_len ? max_depth : input_len) + 4;
        t = static_cast<uint64_t*>(std::malloc(cap * sizeof(uint64_t)));
        st = static_cast<Frame*>(std::malloc(frames * sizeof(Frame)));
        if (!t || !st) { err = Error::OutOfMemory; w = wend = t; sp = st_end = hi = st; return; }
        w = t;
        wend = t + cap;
        sp = hi = st;
        st_end = st + frames;
        *w++ = detail::make_tag(detail::T_ROOT, 0);
    }
    ~TapeBuilder() { std::free(st); std::free(t); }
    TapeBuilder(const TapeBuilder&) = delete;
    TapeBuilder& operator=(const TapeBuilder&) = delete;

    // Room for k more words. Once an allocation has failed every call returns false.
    HYPERJSON_INLINE bool ensure(size_t k) {
        if constexpr (Checked) {
            if (HYPERJSON_UNLIKELY(static_cast<size_t>(wend - w) < k)) return grow(k);
        } else {
            (void)k;
        }
        return true;
    }
    // Takes and returns plain values, so the builder's fields can stay in registers.
    HYPERJSON_NOINLINE bool grow(size_t k) {
        if (err != Error::Ok) return false;
        const size_t n = static_cast<size_t>(w - t), cap = static_cast<size_t>(wend - t);
        size_t ncap = cap * 2;
        while (ncap < n + k) ncap *= 2;
        auto* nt = static_cast<uint64_t*>(std::realloc(t, ncap * sizeof(uint64_t)));
        if (!nt) { fail(); return false; }
        for (Frame* f = st; f < sp; ++f) f->start = nt + (f->start - t);  // the open containers' start words moved
        t = nt;
        w = nt + n;
        wend = nt + ncap;
        return true;
    }
    void fail() { err = Error::OutOfMemory; w = wend = t; }

    HYPERJSON_INLINE void open(uint8_t type) {
        if (HYPERJSON_UNLIKELY(!ensure(1))) return;
        if constexpr (Checked) { if (HYPERJSON_UNLIKELY(sp == st_end) && !grow_stack()) return; }
        ++cnt;
        *sp++ = {w, cnt};   // the parent's count includes this child; the child starts at 0
        hi = sp > hi ? sp : hi;
        cnt = 0;
        *w++ = detail::make_tag(type, 0);
    }
    HYPERJSON_NOINLINE bool grow_stack() {
        const size_t n = static_cast<size_t>(sp - st), cap = static_cast<size_t>(st_end - st);
        auto* ns = static_cast<Frame*>(std::realloc(st, cap * 2 * sizeof(Frame)));
        if (!ns) { fail(); return false; }
        hi = ns + (hi - st);
        st = ns;
        sp = ns + n;
        st_end = ns + cap * 2;
        return true;
    }
    HYPERJSON_INLINE void close(uint8_t end_type, bool object) {
        if (HYPERJSON_UNLIKELY(!ensure(1))) return;
        const Frame f = *--sp;
        *f.start |= static_cast<uint64_t>(w - t);
        *w++ = detail::make_tag(end_type, object ? cnt >> 1 : cnt);
        cnt = f.cnt;
    }

    HYPERJSON_INLINE void on_object_begin() { open(detail::T_OBJ); }
    HYPERJSON_INLINE void on_object_end() { close(detail::T_OBJ_END, true); }
    HYPERJSON_INLINE void on_array_begin() { open(detail::T_ARR); }
    HYPERJSON_INLINE void on_array_end() { close(detail::T_ARR_END, false); }

    HYPERJSON_INLINE void put_string(std::string_view sv, bool escaped) {
        if (!escaped) {
            const size_t off = static_cast<size_t>(sv.data() - base);
            if (HYPERJSON_UNLIKELY(off > detail::kOffMask)) { fail(); return; }  // inputs beyond 64 GiB
            if (HYPERJSON_LIKELY(sv.size() < detail::kLongString)) {
                if (HYPERJSON_UNLIKELY(!ensure(1))) return;
                ++cnt;
                *w++ = detail::make_tag(detail::T_STR, (static_cast<uint64_t>(sv.size()) << 36) | off);
            } else {
                if (!ensure(2)) return;
                ++cnt;
                *w++ = detail::make_tag(detail::T_STRL, off);
                *w++ = sv.size();
            }
            return;
        }
        put_decoded(sv);
    }
    HYPERJSON_NOINLINE void put_decoded(std::string_view sv) {  // rare: text with escapes
        std::string& a = doc.arena_;
        const size_t off = a.size();
        a.resize(off + sv.size());
        const size_t m = unescape(sv, a.data() + off);
        a.resize(off + m);
        if (m < detail::kLongString) {
            if (!ensure(1)) return;
            ++cnt;
            *w++ = detail::make_tag(detail::T_STRD, (static_cast<uint64_t>(m) << 36) | (off & detail::kOffMask));
        } else {
            if (!ensure(2)) return;
            ++cnt;
            *w++ = detail::make_tag(detail::T_STRDL, off);
            *w++ = m;
        }
    }
    HYPERJSON_INLINE void on_key(std::string_view k, bool esc) { put_string(k, esc); }
    HYPERJSON_INLINE void on_string(std::string_view v, bool esc) {
        if (HYPERJSON_LIKELY(!esc)) { put_string(v, false); return; }
        put_lazy(v);
    }
    // A string with escapes is left as it is in the text and decoded when first read.
    HYPERJSON_INLINE void put_lazy(std::string_view sv) {
        const size_t off = static_cast<size_t>(sv.data() - base);
        if (off > detail::kPayloadMask || !ensure(2)) { fail(); return; }
        ++cnt;
        doc.has_lazy_ = true;
        *w++ = detail::make_tag(detail::T_STRE, off);
        *w++ = sv.size();
    }

    HYPERJSON_INLINE void on_int64(int64_t v, const char*) {
        if (HYPERJSON_LIKELY(static_cast<uint64_t>(v) + (1ULL << 55) < (1ULL << 56))) {
            if (HYPERJSON_UNLIKELY(!ensure(1))) return;
            ++cnt;
            *w++ = detail::make_tag(detail::T_INT, static_cast<uint64_t>(v) & detail::kPayloadMask);
        } else {
            if (!ensure(2)) return;
            ++cnt;
            *w++ = detail::make_tag(detail::T_INT64, 0);
            *w++ = static_cast<uint64_t>(v);
        }
    }
    HYPERJSON_INLINE void on_uint64(uint64_t v, const char*) { if (!ensure(2)) return; ++cnt; *w++ = detail::make_tag(detail::T_UINT64, 0); *w++ = v; }
    HYPERJSON_INLINE void on_double(double v, const char* raw) {
        if (!ensure(2)) return;
        ++cnt;
        // the payload remembers where the number's text started, for WriteOptions::original_numbers
        *w++ = detail::make_tag(detail::T_DOUBLE, static_cast<uint64_t>(raw - base) & detail::kOffMask);
        std::memcpy(w++, &v, 8);
    }
    HYPERJSON_INLINE void on_bool(bool v) { if (!ensure(1)) return; ++cnt; *w++ = detail::make_tag(v ? detail::T_TRUE : detail::T_FALSE, 0); }
    HYPERJSON_INLINE void on_null() { if (!ensure(1)) return; ++cnt; *w++ = detail::make_tag(detail::T_NULL, 0); }
};

// Scanning helpers shared by the single-pass tape builder (detail::spx) and the struct reader (hyperjson_serde.hpp).
// The single-pass builder's scalar paths (the CJK run loop, the guess at the indentation, integers of 8-19 digits inline, and
// never handing a document to the staged parser) are used without SIMD, and on NEON outside Apple silicon. On a server
// Arm core a NEON build without them took 8.0 instructions per byte on twitter against 5.8 with them, and gave up on the document
// (twitter parse 0.68 of yyjson, against 0.93 for the build with them). Apple's cores run the staged parser fast and
// keep the NEON paths. HYPERJSON_SPX_SCALAR_PATHS forces them, for tests.
#if !HYPERJSON_HAS_SIMD || (HYPERJSON_HAS_NEON && !defined(__APPLE__)) || defined(HYPERJSON_SPX_SCALAR_PATHS)
#define HYPERJSON_SPX_SCALAR 1
#else
#define HYPERJSON_SPX_SCALAR 0
#endif

namespace detail::sp {

[[gnu::always_inline]]
inline bool is_ws(uint8_t c) noexcept {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

[[gnu::noinline]]
inline const uint8_t* skip_ws_slow(const uint8_t* p, const uint8_t* end) noexcept {
    if (p >= end || !is_ws(*p)) return p;
    ++p;
    if (p < end && *p > ' ') return p;
#if HYPERJSON_HAS_NEON
    while (p + 32 <= end) {   // long runs: 32 bytes a step while every byte is whitespace
        const uint8x16_t a = vld1q_u8(p), b = vld1q_u8(p + 16);
        auto is_ws16 = [](uint8x16_t v) {
            return vorrq_u8(vorrq_u8(vceqq_u8(v, vdupq_n_u8(' ')), vceqq_u8(v, vdupq_n_u8('\n'))),
                            vorrq_u8(vceqq_u8(v, vdupq_n_u8('\r')), vceqq_u8(v, vdupq_n_u8('\t'))));
        };
        if (vminvq_u8(vandq_u8(is_ws16(a), is_ws16(b))) != 0xFF) break;
        p += 32;
    }
#endif
    while (p + 8 <= end && (load_le64(p) == bytes_of(' ') || load_le64(p) == bytes_of('\n'))) p += 8;   // otherwise eight bytes a step
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    return p;
}

[[gnu::always_inline]]
inline const uint8_t* skip_ws(const uint8_t* p, const uint8_t* end) noexcept {
    if (*p <= ' ') [[unlikely]] return skip_ws_slow(p, end);
    return p;
}

consteval uint32_t make_u32(char a, char b, char c, char d) noexcept {
    return uint32_t(static_cast<uint8_t>(a)) |
           (uint32_t(static_cast<uint8_t>(b)) << 8) |
           (uint32_t(static_cast<uint8_t>(c)) << 16) |
           (uint32_t(static_cast<uint8_t>(d)) << 24);
}
inline constexpr uint32_t kTrueU32  = make_u32('t', 'r', 'u', 'e');
inline constexpr uint32_t kAlseU32  = make_u32('a', 'l', 's', 'e');
inline constexpr uint32_t kNullU32  = make_u32('n', 'u', 'l', 'l');

#if !defined(HYPERJSON_FORCE_SCALAR) && defined(__ARM_NEON)
  #include <arm_neon.h>
  #define HJSON_SP_NEON 1
#elif !defined(HYPERJSON_FORCE_SCALAR) && defined(__SSE2__)
  #include <emmintrin.h>
  #define HJSON_SP_SSE2 1
#endif

[[gnu::noinline]]
inline const uint8_t* scan_string_slow(const uint8_t* p, const uint8_t* end, bool& has_escape, Error& err) noexcept;

HYPERJSON_NOINLINE
inline const uint8_t* scan_string_long(const uint8_t* p, const uint8_t* end, bool& has_escape, Error& err) noexcept {
#if defined(HJSON_SP_NEON)
    const uint8x16_t v_quote = vdupq_n_u8('"');
    const uint8x16_t v_bs    = vdupq_n_u8('\\');
    const int8x16_t  v_ctrl  = vdupq_n_s8(0x20);
    while (p < end) {
        uint8x16_t v0 = vld1q_u8(p);
        uint8x16_t s0 = vorrq_u8(
            vorrq_u8(vceqq_u8(v0, v_quote), vceqq_u8(v0, v_bs)),
            vcltq_s8(vreinterpretq_s8_u8(v0), v_ctrl)
        );
        uint8x16_t v1 = vld1q_u8(p + 16);
        uint8x16_t s1 = vorrq_u8(
            vorrq_u8(vceqq_u8(v1, v_quote), vceqq_u8(v1, v_bs)),
            vcltq_s8(vreinterpretq_s8_u8(v1), v_ctrl)
        );
        if (vmaxvq_u8(vorrq_u8(s0, s1)) != 0) {
            uint64_t m0 = vget_lane_u64(
                vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(s0), 4)), 0
            );
            if (m0 != 0) {
                const uint8_t* hit = p + (static_cast<unsigned>(ctz64(m0)) >> 2);
                if (hit >= end) { err = Error::UnclosedString; return nullptr; }
                if (*hit == '"') [[likely]] return hit;
                if (*hit < 0x20) { err = Error::UnescapedControlChar; return nullptr; }
                return scan_string_slow(hit, end, has_escape, err);
            }
            uint64_t m1 = vget_lane_u64(
                vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(s1), 4)), 0
            );
            const uint8_t* hit = p + 16 + (static_cast<unsigned>(ctz64(m1)) >> 2);
            if (hit >= end) { err = Error::UnclosedString; return nullptr; }
            if (*hit == '"') [[likely]] return hit;
            if (*hit < 0x20) { err = Error::UnescapedControlChar; return nullptr; }
            return scan_string_slow(hit, end, has_escape, err);
        }
        p += 32;
    }
    err = Error::UnclosedString;
    return nullptr;
#elif defined(HJSON_SP_SSE2)
    const __m128i v_quote = _mm_set1_epi8('"');
    const __m128i v_bs    = _mm_set1_epi8('\\');
    const __m128i v_ctrl  = _mm_set1_epi8(0x20);
    while (p < end) {
        __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        __m128i sp = _mm_or_si128(
            _mm_or_si128(_mm_cmpeq_epi8(v, v_quote), _mm_cmpeq_epi8(v, v_bs)),
            _mm_cmpgt_epi8(v_ctrl, v)
        );
        uint32_t mask = static_cast<uint32_t>(_mm_movemask_epi8(sp));
        if (mask != 0) [[likely]] {
            const uint8_t* hit = p + ctz64(mask);
            if (hit >= end) { err = Error::UnclosedString; return nullptr; }
            if (*hit == '"') [[likely]] return hit;
            if (*hit < 0x20) { err = Error::UnescapedControlChar; return nullptr; }
            return scan_string_slow(hit, end, has_escape, err);
        }
        p += 16;
    }
    err = Error::UnclosedString;
    return nullptr;
#else
    if constexpr (std::endian::native == std::endian::little) {
        constexpr uint64_t kLo = 0x0101010101010101ULL;
        constexpr uint64_t kHi = 0x8080808080808080ULL;
        constexpr uint64_t kQt = 0x2222222222222222ULL;
        constexpr uint64_t kBs = 0x5C5C5C5C5C5C5C5CULL;
        constexpr uint64_t kSp = 0x2020202020202020ULL;
        while (p < end) {
            uint64_t w;
            std::memcpy(&w, p, 8);
            const uint64_t q = w ^ kQt;
            const uint64_t b = w ^ kBs;
            const uint64_t m = ((w - kSp) | (q - kLo) | (b - kLo) | w) & kHi;
            if (m != 0) [[likely]] {
                const uint8_t* hit = p + (ctz64(m) >> 3);
                if (hit >= end) { err = Error::UnclosedString; return nullptr; }
                if (*hit == '"') [[likely]] return hit;
                if (*hit < 0x20) { err = Error::UnescapedControlChar; return nullptr; }
                return scan_string_slow(hit, end, has_escape, err);
            }
            p += 8;
        }
        err = Error::UnclosedString;
        return nullptr;
    } else {
        while (p < end) {
            uint8_t c = *p;
            if (c == '"') return p;
            if (c == '\\' || c < 0x20 || c >= 0x80) return scan_string_slow(p, end, has_escape, err);
            ++p;
        }
        err = Error::UnclosedString;
        return nullptr;
    }
#endif
}

// Fast string scanner for direct readers (flat serde): handles strings up to 24 bytes in
// GPRs via 8-byte SWAR with predicted bit-test exits (avoiding NEON-to-GPR cross-domain
// stalls and ctz64 data-to-address stalls on short keys/fields), delegating longer runs
// to scan_string_long. At most 24 bytes past end may be read (<= kOverread); every hit
// is checked against end.
HYPERJSON_INLINE
const uint8_t* scan_string_fast(const uint8_t* p, const uint8_t* end, bool& has_escape, Error& err) noexcept {
    has_escape = false;
    if constexpr (std::endian::native == std::endian::little) {
        constexpr uint64_t kLo = 0x0101010101010101ULL;
        constexpr uint64_t kHi = 0x8080808080808080ULL;
        constexpr uint64_t kQt = 0x2222222222222222ULL;
        constexpr uint64_t kBs = 0x5C5C5C5C5C5C5C5CULL;
        constexpr uint64_t kSp = 0x2020202020202020ULL;
        uint64_t w, m;
        for (int iter = 0; iter < 3; ++iter) {
            std::memcpy(&w, p, 8);
            const uint64_t q = w ^ kQt, b = w ^ kBs;
            m = ((w - kSp) | (q - kLo) | (b - kLo) | w) & kHi;
            if (m != 0) goto hit;
            p += 8;
        }
        if (HYPERJSON_UNLIKELY(p >= end)) { err = Error::UnclosedString; return nullptr; }
        return scan_string_long(p, end, has_escape, err);
    hit:
        uint8_t x;
        if (m & (1ULL << 7))       { x = static_cast<uint8_t>(w); }
        else if (m & (1ULL << 15)) { p += 1; x = static_cast<uint8_t>(w >> 8); }
        else if (m & (1ULL << 23)) { p += 2; x = static_cast<uint8_t>(w >> 16); }
        else if (m & (1ULL << 31)) { p += 3; x = static_cast<uint8_t>(w >> 24); }
        else if (m & (1ULL << 39)) { p += 4; x = static_cast<uint8_t>(w >> 32); }
        else if (m & (1ULL << 47)) { p += 5; x = static_cast<uint8_t>(w >> 40); }
        else if (m & (1ULL << 55)) { p += 6; x = static_cast<uint8_t>(w >> 48); }
        else                       { p += 7; x = static_cast<uint8_t>(w >> 56); }
        if (HYPERJSON_LIKELY(p < end && x == '"')) return p;
        if (p >= end) { err = Error::UnclosedString; return nullptr; }
        if (x < 0x20) { err = Error::UnescapedControlChar; return nullptr; }
        return scan_string_slow(p, end, has_escape, err);
    } else {
        return scan_string_long(p, end, has_escape, err);
    }
}

template <bool CountEsc>
HYPERJSON_INLINE const uint8_t* scan_string_slow_impl(const uint8_t* p, const uint8_t* end,
                                                      bool& has_escape, uint32_t& esc_cnt, Error& err) noexcept {
    while (p < end) {
        uint8_t c = *p;
        if (c == '"') return p;
        if (c >= 0x20 && c < 0x80 && c != '\\') {   // plain ASCII: eight bytes at a time while none of them ends the run
            ++p;
            if constexpr (std::endian::native == std::endian::little) {
                while (p + 8 <= end) {
                    uint64_t x;
                    std::memcpy(&x, p, 8);
                    const uint64_t q = x ^ 0x2222222222222222ULL, b = x ^ 0x5C5C5C5C5C5C5C5CULL;
                    const uint64_t m = ((x - 0x2020202020202020ULL) | (q - 0x0101010101010101ULL) | (b - 0x0101010101010101ULL) | x) & 0x8080808080808080ULL;
                    if (m) { p += ctz64(m) >> 3; break; }   // the lowest flagged byte is exact: go straight to it
                    p += 8;
                }
            }
            continue;
        }
        if constexpr (std::endian::native == std::endian::little) {
            // Runs of three-byte UTF-8 (CJK), eight at a time (24 bytes), then four (12 bytes),
            // then one at a time via a 32-bit word check covering all valid 3-byte sequences (incl. E0/ED).
            if (c >= 0xE0 && c <= 0xEF && p + 3 <= end) {
                while (p + 24 <= end) {
                    uint64_t w0, w1, w2;
                    std::memcpy(&w0, p, 8);
                    std::memcpy(&w1, p + 8, 8);
                    std::memcpy(&w2, p + 16, 8);
                    if (((w0 & 0xC0F0C0C0F0C0C0F0ULL) ^ 0x80E08080E08080E0ULL)
                      | ((w1 & 0xF0C0C0F0C0C0F0C0ULL) ^ 0xE08080E08080E080ULL)
                      | ((w2 & 0xC0C0F0C0C0F0C0C0ULL) ^ 0x8080E08080E08080ULL)) break;
                    // Lead bytes sit at disjoint byte positions {0,3,6}, {1,4,7}, {2,5}; pack their low nibbles with zero shifts.
                    const uint64_t ln = (w0 & 0x000F00000F00000FULL)
                                      | (w1 & 0x0F00000F00000F00ULL)
                                      | (w2 & 0x00000F00000F0000ULL);
                    // Reject nibble 0x0 (lead 0xE0) or 0xD (lead 0xED): subtracting 1 from a zero byte borrows into bit 4.
                    if (HYPERJSON_UNLIKELY((((ln - 0x0101010101010101ULL)
                                          | ((ln ^ 0x0D0D0D0D0D0D0D0DULL) - 0x0101010101010101ULL))
                                          & 0x1010101010101010ULL) != 0)) break;
                    p += 24;
                }
                if (p + 12 <= end) {
                    uint64_t w0;
                    uint32_t w1;
                    std::memcpy(&w0, p, 8);
                    std::memcpy(&w1, p + 8, 4);
                    if ((((w0 & 0xC0F0C0C0F0C0C0F0ULL) ^ 0x80E08080E08080E0ULL)
                       | ((w1 & 0xC0C0F0C0u) ^ 0x8080E080u)) == 0) {
                        const uint64_t ln = (w0 & 0x000F00000F00000FULL)
                                          | static_cast<uint64_t>(w1 & 0x0F00u)
                                          | 0x0100010100010000ULL;
                        if (HYPERJSON_LIKELY((((ln - 0x0101010101010101ULL)
                                             | ((ln ^ 0x0D0D0D0D0D0D0D0DULL) - 0x0101010101010101ULL))
                                             & 0x1010101010101010ULL) == 0)) p += 12;
                    }
                }
                while (p + 4 <= end) {
                    uint32_t u;
                    std::memcpy(&u, p, 4);
                    const uint32_t tmp = u & 0x0000200Fu;
                    if ((u & 0x00C0C0F0u) != 0x008080E0u || tmp == 0 || tmp == 0x0000200Du) break;
                    p += 3;
                }
                if (p < end && *p == '"') return p;
                if (p >= end) break;
                c = *p;
                if (c < 0xE0 || c > 0xEF) continue;
                // Invalid or truncated 3-byte sequence at *p: fall through to exact validator with updated c.
            }
        }
        if (c == '\\') {
            has_escape = true;
            if constexpr (CountEsc) ++esc_cnt;
            if (++p >= end) { err = Error::UnclosedString; return nullptr; }
            uint8_t e = *p++;
            switch (e) {
                case '"': case '\\': case '/': case 'b': case 'f':
                case 'n': case 'r': case 't': break;
                case 'u':
                    if (p + 4 > end) { err = Error::UnclosedString; return nullptr; }
                    for (int i = 0; i < 4; ++i) {
                        uint8_t h = p[i];
                        if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F')))
                            { err = Error::InvalidSyntax; return nullptr; }
                    }
                    {   // surrogates come in pairs, consumed together here: a low one seen alone is lone
                        const int u = hex4_at(reinterpret_cast<const char*>(p));
                        p += 4;
                        if (u >= 0xDC00 && u <= 0xDFFF) { err = Error::InvalidSyntax; return nullptr; }
                        if (u >= 0xD800 && u <= 0xDBFF) {
                            if (p + 6 > end || p[0] != '\\' || p[1] != 'u') { err = Error::InvalidSyntax; return nullptr; }
                            const int lo = hex4_at(reinterpret_cast<const char*>(p + 2));
                            if (lo < 0xDC00 || lo > 0xDFFF) { err = Error::InvalidSyntax; return nullptr; }
                            p += 6;
                        }
                    }
                    break;
                default: {
                    if (e < 0x20) {
                        err = Error::UnescapedControlChar;
                        return nullptr;
                    }
                    err = Error::InvalidSyntax;
                    return nullptr;
                }
            }
        } else if (c < 0x20) {
            err = Error::UnescapedControlChar;
            return nullptr;
        } else if (c >= 0x80) {
            if (c < 0xC2) { err = Error::InvalidUtf8; return nullptr; }
            if (c <= 0xDF) {
                if (p + 2 > end || (p[1] & 0xC0) != 0x80) { err = Error::InvalidUtf8; return nullptr; }
                p += 2;
            } else if (c <= 0xEF) {
                if (p + 3 > end || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) { err = Error::InvalidUtf8; return nullptr; }
                if ((c == 0xE0 && p[1] < 0xA0) || (c == 0xED && p[1] >= 0xA0)) { err = Error::InvalidUtf8; return nullptr; }
                p += 3;
            } else if (c <= 0xF4) {
                if (p + 4 > end || (p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80 || (p[3] & 0xC0) != 0x80) { err = Error::InvalidUtf8; return nullptr; }
                if ((c == 0xF0 && p[1] < 0x90) || (c == 0xF4 && p[1] >= 0x90)) { err = Error::InvalidUtf8; return nullptr; }
                p += 4;
            } else {
                err = Error::InvalidUtf8;
                return nullptr;
            }
        } else {
            ++p;   // plain ASCII is consumed above; this loop never calls the fast scanner, which calls this one, so the two cannot recurse
        }
    }
    err = Error::UnclosedString;
    return nullptr;
}

HYPERJSON_NOINLINE
inline const uint8_t* scan_string_slow(const uint8_t* p, const uint8_t* end, bool& has_escape, Error& err) noexcept {
    uint32_t dummy = 0;
    return scan_string_slow_impl<false>(p, end, has_escape, dummy, err);
}

// The end of a number the parser accepted: the first of , } ] space \n \r \t (what ends_number allows;
// no number character is one of them), found eight bytes at a time. The input is padded.
[[gnu::always_inline]]
inline const uint8_t* number_end(const uint8_t* p) noexcept {
#if HYPERJSON_HAS_NEON
    for (;;) {   // sixteen bytes at a time
        const uint8x16_t v = vld1q_u8(p);
        const uint8x16_t stop = vorrq_u8(vorrq_u8(vcleq_u8(v, vdupq_n_u8(0x20)), vceqq_u8(v, vdupq_n_u8(','))),
                                         vceqq_u8(vorrq_u8(v, vdupq_n_u8(0x20)), vdupq_n_u8('}')));   // ']' | 0x20 == '}'
        const uint64_t m = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(stop), 4)), 0);
        if (m) return p + (ctz64(m) >> 2);
        p += 16;
    }
#endif
    for (;;) {
        const uint64_t x = load_le64(p);
        const uint64_t y = x ^ bytes_of(','), z = (x | bytes_of(0x20)) ^ bytes_of('}');  // ']' | 0x20 == '}'
        const uint64_t lt21 = ~(((x & bytes_of(0x7F)) + bytes_of(0x5F)) | x);
        const uint64_t zc = ~(((y & bytes_of(0x7F)) + bytes_of(0x7F)) | y);
        const uint64_t zz = ~(((z & bytes_of(0x7F)) + bytes_of(0x7F)) | z);
        const uint64_t m = (lt21 | zc | zz) & bytes_of(0x80);
        if (m) return p + (ctz64(m) >> 3);
        p += 8;
    }
}

// A fraction of 8 to 15 digits after an integer part below 1000 (a coordinate: -65.613616999999977), read as
// one fixed 16-digit window with two 8-byte words: with W = int * 10^16 + the digits padded with zeros on the
// right, the token is exactly W * 10^-16, so Eisel-Lemire runs with a constant exponent and no branch depends
// on how many digits there are. f = the first fraction digit, whose 8 digits are known to be digits. Returns
// the byte after the token, or nullptr when the form is something else (16 or more digits, an exponent, junk).
HYPERJSON_NOINLINE
inline const uint8_t* decimal_window(const uint8_t* f, uint64_t a, uint64_t ival, bool neg, double& out) noexcept {
    const uint64_t b = load_le64(f + 8);
    const uint64_t nb = ((b + 0x4646464646464646ULL) | (b - 0x3030303030303030ULL)) & 0x8080808080808080ULL;
    if (HYPERJSON_UNLIKELY(nb == 0)) return nullptr;                       // 16 or more digits
    const unsigned lb = ctz64(nb) >> 3;                                    // digits in the second word
    const unsigned L = 8 + lb;
    if (HYPERJSON_UNLIKELY(!ends_number(static_cast<char>(f[L])))) return nullptr;
    const uint64_t kept = lb == 0 ? 0 : (1ULL << (8 * lb)) - 1;
    const uint64_t bd = (b & kept) | (0x3030303030303030ULL & ~kept);
    const uint64_t W = ival * 10000000000000000ULL + parse_8_digits_swar(a) * 100000000ULL + parse_8_digits_swar(bd);
    if (HYPERJSON_UNLIKELY(W == 0)) { out = neg ? -0.0 : 0.0; return f + L; }
    if (HYPERJSON_UNLIKELY(!eisel_lemire(W, -16, neg, out))) return nullptr;
    return f + L;
}

} // namespace hyperjson::detail::sp

// ---------------------------------------------------------------------------------------
// Single-pass tape builder (detail::spx): reads the text once with a cursor, no Stage 1. The cursor,
// the tape pointer, the child count and the kind of the open container stay in registers, and
// the tape is the one TapeBuilder writes. It is only used on strict input whose root is an
// object or array; on any failure the caller runs the staged parser, which owns the error codes.
// Strings are read a byte at a time at first, which the branch predictor follows when strings repeat
// in length (keys, short values); after a long string the next one is scanned by vector at once.
// The parser keeps a running cost of its slow paths (non-ASCII or escaped strings, long numbers,
// whitespace runs). When that is large next to the bytes read, it gives up and returns false, and the
// staged parser (which validates UTF-8 and finds tokens with SIMD) takes the document: a document
// that stays on the fast paths never pays for the check.
// ---------------------------------------------------------------------------------------
namespace detail::spx {

#ifdef HYPERJSON_SPX_STATS   // tests: how often the builder takes a document, and how often it hands it over
inline thread_local size_t g_tried = 0, g_taken = 0;
#endif

inline constexpr struct WsTab {
    bool v[256] = {};
    constexpr WsTab() { v[' '] = v['\n'] = v['\r'] = v['\t'] = true; }
} kWsTab{};

// Bytes that end the plain run of a string: '"', '\\', control bytes and anything >= 0x80 (UTF-8 is checked out of line).
inline constexpr struct StrStopTable {
    bool v[256] = {};
    constexpr StrStopTable() { for (int i = 0; i < 256; ++i) v[i] = i < 0x20 || i >= 0x80 || i == '"' || i == '\\'; }
} kStrStop{};

struct Frame {
    uint64_t* start;   // the container's start word
    uint64_t ck;       // the parent's child count (shifted left once) and kind (low bit: 1 = object)
};

inline constexpr bool kNeverBail = HYPERJSON_SPX_SCALAR;   // see HYPERJSON_SPX_SCALAR

struct StrRes {
    const uint8_t* end;
    uint32_t esc_cnt;
};

HYPERJSON_NOINLINE
inline StrRes scan_string_slow_spx(const uint8_t* p, const uint8_t* end) noexcept {
    bool esc = false;
    uint32_t esc_cnt = 0;
    Error err = Error::Ok;
    const uint8_t* r = sp::scan_string_slow_impl<!kNeverBail>(p, end, esc, esc_cnt, err);
    return {r, kNeverBail ? static_cast<uint32_t>(esc) : esc_cnt};
}

HYPERJSON_NOINLINE inline StrRes scan_string_fast_spx(const uint8_t* p, const uint8_t* end) noexcept {
#if defined(HJSON_SP_NEON)
    const uint8x16_t v_quote = vdupq_n_u8('"');
    const uint8x16_t v_bs    = vdupq_n_u8('\\');
    const int8x16_t  v_ctrl  = vdupq_n_s8(0x20);
    uint8x16_t v = vld1q_u8(p);
    uint8x16_t spv = vorrq_u8(
        vorrq_u8(vceqq_u8(v, v_quote), vceqq_u8(v, v_bs)),
        vcltq_s8(vreinterpretq_s8_u8(v), v_ctrl)
    );
    uint64_t mask = vget_lane_u64(
        vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(spv), 4)), 0
    );
    if (mask != 0) [[likely]] {
        unsigned idx = static_cast<unsigned>(ctz64(mask)) >> 2;
        const uint8_t* hit = p + idx;
        if (hit < end && *hit == '"') [[likely]] return {hit, 0u};
        if (*hit < 0x20) return {nullptr, 0u};
        return scan_string_slow_spx(hit, end);
    }
    p += 16;
    while (p < end) {
        uint8x16_t v0 = vld1q_u8(p);
        uint8x16_t s0 = vorrq_u8(
            vorrq_u8(vceqq_u8(v0, v_quote), vceqq_u8(v0, v_bs)),
            vcltq_s8(vreinterpretq_s8_u8(v0), v_ctrl)
        );
        uint8x16_t v1 = vld1q_u8(p + 16);
        uint8x16_t s1 = vorrq_u8(
            vorrq_u8(vceqq_u8(v1, v_quote), vceqq_u8(v1, v_bs)),
            vcltq_s8(vreinterpretq_s8_u8(v1), v_ctrl)
        );
        if (vmaxvq_u8(vorrq_u8(s0, s1)) != 0) {
            uint64_t m0 = vget_lane_u64(
                vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(s0), 4)), 0
            );
            if (m0 != 0) {
                const uint8_t* hit = p + (static_cast<unsigned>(ctz64(m0)) >> 2);
                if (hit < end && *hit == '"') [[likely]] return {hit, 0u};
                if (*hit < 0x20) return {nullptr, 0u};
                return scan_string_slow_spx(hit, end);
            }
            uint64_t m1 = vget_lane_u64(
                vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(s1), 4)), 0
            );
            const uint8_t* hit = p + 16 + (static_cast<unsigned>(ctz64(m1)) >> 2);
            if (hit < end && *hit == '"') [[likely]] return {hit, 0u};
            if (*hit < 0x20) return {nullptr, 0u};
            return scan_string_slow_spx(hit, end);
        }
        p += 32;
    }
    return {nullptr, 0u};
#elif defined(HJSON_SP_SSE2)
    const __m128i v_quote = _mm_set1_epi8('"');
    const __m128i v_bs    = _mm_set1_epi8('\\');
    const __m128i v_ctrl  = _mm_set1_epi8(0x20);
    while (p < end) {
        __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        __m128i spv = _mm_or_si128(
            _mm_or_si128(_mm_cmpeq_epi8(v, v_quote), _mm_cmpeq_epi8(v, v_bs)),
            _mm_cmpgt_epi8(v_ctrl, v)
        );
        uint32_t mask = static_cast<uint32_t>(_mm_movemask_epi8(spv));
        if (mask != 0) [[likely]] {
            const uint8_t* hit = p + ctz64(mask);
            if (hit < end && *hit == '"') [[likely]] return {hit, 0u};
            if (*hit < 0x20) return {nullptr, 0u};
            return scan_string_slow_spx(hit, end);
        }
        p += 16;
    }
    return {nullptr, 0u};
#else
    if constexpr (std::endian::native == std::endian::little) {
        constexpr uint64_t kLo = 0x0101010101010101ULL;
        constexpr uint64_t kHi = 0x8080808080808080ULL;
        constexpr uint64_t kQt = 0x2222222222222222ULL;
        constexpr uint64_t kBs = 0x5C5C5C5C5C5C5C5CULL;
        constexpr uint64_t kSp = 0x2020202020202020ULL;
        // PaddedBuffer places ' ' then NULs after end, so NUL (< 0x20) always terminates the loop.
        for (;;) {
            uint64_t w;
            std::memcpy(&w, p, 8);
            const uint64_t q = w ^ kQt;
            const uint64_t b = w ^ kBs;
            const uint64_t m = ((w - kSp) | (q - kLo) | (b - kLo) | w) & kHi;
            if (m != 0) [[likely]] {
                const uint8_t* hit = p + (ctz64(m) >> 3);
                if (*hit == '"') [[likely]] return {hit < end ? hit : nullptr, 0u};
                if (*hit < 0x20) return {nullptr, 0u};
                return scan_string_slow_spx(hit, end);
            }
            p += 8;
        }
    } else {
        while (p < end) {
            uint8_t c = *p;
            if (c == '"') return {p, 0u};
            if (c == '\\' || c < 0x20 || c >= 0x80) return scan_string_slow_spx(p, end);
            ++p;
        }
        return {nullptr, 0u};
    }
#endif
}

HYPERJSON_NOINLINE
inline bool put_escaped_slow(TapeBuilder<false>& b, uint64_t* w, uint64_t cnt,
                             const uint8_t* s, size_t n, bool key) noexcept {
    b.w = w;
    b.cnt = cnt;
    const std::string_view sv(reinterpret_cast<const char*>(s), n);
    if (key) b.on_key(sv, true); else b.on_string(sv, true);
    return b.err == Error::Ok;
}

struct NumSlowRes {
    const uint8_t* cur;
    uint64_t* w;
};

HYPERJSON_NOINLINE
inline NumSlowRes parse_number_slow(const uint8_t* start, const uint8_t* buf, uint64_t* w) noexcept {
    Number n;
    if (HYPERJSON_UNLIKELY(parse_number(reinterpret_cast<const char*>(start), n) != Error::Ok)) return {nullptr, w};
    const uint8_t* e = sp::number_end(start);
    if (n.kind == NumKind::Int64) {
        if (HYPERJSON_LIKELY(static_cast<uint64_t>(n.i) + (1ULL << 55) < (1ULL << 56))) {
            *w++ = detail::make_tag(detail::T_INT, static_cast<uint64_t>(n.i) & detail::kPayloadMask);
        } else {
            *w++ = detail::make_tag(detail::T_INT64, 0);
            *w++ = static_cast<uint64_t>(n.i);
        }
    } else if (n.kind == NumKind::UInt64) {
        *w++ = detail::make_tag(detail::T_UINT64, 0);
        *w++ = n.u;
    } else {
        *w++ = detail::make_tag(detail::T_DOUBLE, static_cast<uint64_t>(start - buf) & detail::kOffMask);
        std::memcpy(w++, &n.d, 8);
    }
    return {e, w};
}

struct SpxCtx {
    TapeBuilder<false>& b;
    const uint8_t* end;
    Frame* limit;
    Frame* hi;
    size_t debt;
    uint8_t ind;
    bool ws_long;
};

HYPERJSON_NOINLINE
inline const uint8_t* skip_ws_fallback(const uint8_t* cur, size_t lvl, SpxCtx& ctx) noexcept {
    const uint8_t* const b0 = cur;
    const uint8_t* const end = ctx.end;
    auto learn = [&]() HYPERJSON_LAMBDA_INLINE {
        const size_t run = static_cast<size_t>(cur - b0);
        if (*b0 == '\n' && lvl != 0 && run - 1 != static_cast<size_t>(ctx.ind) * lvl && (run - 1) % lvl == 0 && (run - 1) / lvl <= 15)
            ctx.ind = static_cast<uint8_t>((run - 1) / lvl);
    };
    if (ctx.ws_long) {
        cur = sp::skip_ws_slow(cur, end);
        ctx.ws_long = cur - b0 > 8;
        learn();
        return cur;
    }
    const uint8_t* const lim = cur + 8;
    do ++cur; while (kWsTab.v[*cur] && cur < lim);
    if (HYPERJSON_UNLIKELY(cur == lim && kWsTab.v[*cur])) { cur = sp::skip_ws_slow(cur, end); ctx.ws_long = true; }
    if (cur > end) cur = end;
    learn();
    return cur;
}

[[gnu::noinline]]
inline bool parse(TapeBuilder<false>& b, const uint8_t* const buf, const size_t len, const size_t max_depth, const uint8_t* const begin) noexcept {
    const uint8_t* cur = begin;   // the first byte that is not whitespace
    uint64_t* const t = b.t;
    uint64_t* w = b.w;
    uint64_t cnt = 0;                        // children of the open container (keys and values)
    bool in_obj = false;
    Frame* const st = reinterpret_cast<Frame*>(b.st);
    static_assert(sizeof(Frame) == sizeof(TapeBuilder<false>::Frame), "frames share the builder's stack memory");
    Frame* sp = st;
    const size_t room = static_cast<size_t>(b.st_end - b.st);
    SpxCtx ctx{b, buf + len, st + (max_depth < room ? max_depth : room), st, 0, 0, false};
    uint8_t c;
    const uint8_t* start;
    uint64_t num_val = 0;
    bool num_neg = false;
    // false: escape-heavy document where Stage 1 SIMD escape scanning beats single-pass
    auto slow = [&](size_t cost) HYPERJSON_LAMBDA_INLINE -> bool {
        if constexpr (kNeverBail) { (void)cost; return true; }
        ctx.debt += cost;
        const size_t seen = static_cast<size_t>(cur - buf);
        return !(seen >= 2048 && ctx.debt * 2 > seen);
    };

    auto put_plain = [&](const uint8_t* s, size_t n) HYPERJSON_LAMBDA_INLINE {
        const uint64_t off = static_cast<uint64_t>(s - buf);
        ++cnt;
        if (HYPERJSON_LIKELY(n < detail::kLongString)) {
            *w++ = detail::make_tag(detail::T_STR, (static_cast<uint64_t>(n) << 36) | off);
        } else {
            *w++ = detail::make_tag(detail::T_STRL, off);
            *w++ = n;
        }
    };
    auto put_escaped = [&](const uint8_t* s, size_t n, bool key) HYPERJSON_LAMBDA_INLINE -> bool {
        if (!put_escaped_slow(ctx.b, w, cnt, s, n, key)) return false;
        w = ctx.b.w;
        cnt = ctx.b.cnt;
        return true;
    };
    // Scan string starting at s (after opening quote), emit its tape entry, and advance cur past closing quote.
    // Checks bytes 0..1 for 0-1 byte strings, then scans 8 bytes at a time via SWAR with predicted bit-test exits
    // (avoiding both kStrStop load-port saturation on >=8B strings and ctz64 data-to-address stalls on short strings).
    auto read_str = [&](const uint8_t* s, bool is_key) HYPERJSON_LAMBDA_INLINE -> bool {
        const uint8_t* const s0 = s;
        uint8_t x;
        if constexpr (std::endian::native == std::endian::little) {
            constexpr uint64_t kLo = 0x0101010101010101ULL;
            constexpr uint64_t kHi = 0x8080808080808080ULL;
            constexpr uint64_t kQt = 0x2222222222222222ULL;
            constexpr uint64_t kBs = 0x5C5C5C5C5C5C5C5CULL;
            constexpr uint64_t kSp = 0x2020202020202020ULL;
            if (HYPERJSON_UNLIKELY(kStrStop.v[s[0]])) { x = s[0]; goto hit; }
            if (HYPERJSON_UNLIKELY(kStrStop.v[s[1]])) { s += 1; x = *s; goto hit; }
            s += 2;
            uint64_t w, m;
            std::memcpy(&w, s, 8);
            {
                const uint64_t q = w ^ kQt, b = w ^ kBs;
                m = ((w - kSp) | (q - kLo) | (b - kLo) | w) & kHi;
            }
            if (m == 0) {
                s += 8;
                for (int iter = 0; iter < 3; ++iter) {
                    std::memcpy(&w, s, 8);
                    const uint64_t q = w ^ kQt, b = w ^ kBs;
                    m = ((w - kSp) | (q - kLo) | (b - kLo) | w) & kHi;
                    if (m != 0) goto swar_hit;
                    s += 8;
                }
                const StrRes r = scan_string_fast_spx(s, ctx.end);
                if (HYPERJSON_UNLIKELY(!r.end)) return false;
                const size_t n = static_cast<size_t>(r.end - s0);
                if (HYPERJSON_UNLIKELY(r.esc_cnt != 0)) {
                    if (!slow(static_cast<size_t>(r.esc_cnt) * 24) || !put_escaped(s0, n, is_key)) return false;
                } else {
                    put_plain(s0, n);
                }
                cur = r.end + 1;
                return true;
            }
        swar_hit:
            if (m & (1ULL << 7))  { x = static_cast<uint8_t>(w);               goto hit; }
            if (m & (1ULL << 15)) { s += 1; x = static_cast<uint8_t>(w >> 8);  goto hit; }
            if (m & (1ULL << 23)) { s += 2; x = static_cast<uint8_t>(w >> 16); goto hit; }
            if (m & (1ULL << 31)) { s += 3; x = static_cast<uint8_t>(w >> 24); goto hit; }
            if (m & (1ULL << 39)) { s += 4; x = static_cast<uint8_t>(w >> 32); goto hit; }
            if (m & (1ULL << 47)) { s += 5; x = static_cast<uint8_t>(w >> 40); goto hit; }
            if (m & (1ULL << 55)) { s += 6; x = static_cast<uint8_t>(w >> 48); goto hit; }
            s += 7; x = static_cast<uint8_t>(w >> 56); goto hit;
        } else {
            for (const uint8_t* const lim = s + 16; s < lim; ++s) {
                x = *s;
                if (kStrStop.v[x]) goto hit;
            }
            const StrRes r = scan_string_fast_spx(s, ctx.end);
            if (HYPERJSON_UNLIKELY(!r.end)) return false;
            const size_t n = static_cast<size_t>(r.end - s0);
            if (HYPERJSON_LIKELY(r.esc_cnt == 0)) put_plain(s0, n);
            else if (!slow(static_cast<size_t>(r.esc_cnt) * 24) || !put_escaped(s0, n, is_key)) return false;
            cur = r.end + 1;
            return true;
        }
    hit:
        if (HYPERJSON_LIKELY(x == '"')) {
            // PaddedBuffer places ' ' then NULs after end, so '"' before any stop byte is in bounds and < 16 bytes.
            const size_t n = static_cast<size_t>(s - s0);
            ++cnt;
            *w++ = detail::make_tag(detail::T_STR, (static_cast<uint64_t>(n) << 36) | static_cast<uint64_t>(s0 - buf));
            cur = s + 1;
            return true;
        }
        const StrRes r = scan_string_slow_spx(s, ctx.end);
        if (HYPERJSON_UNLIKELY(!r.end)) return false;
        const size_t n = static_cast<size_t>(r.end - s0);
        if (HYPERJSON_UNLIKELY(r.esc_cnt != 0)) {
            if (!slow(static_cast<size_t>(r.esc_cnt) * 24) || !put_escaped(s0, n, is_key)) return false;
        } else {
            put_plain(s0, n);
        }
        cur = r.end + 1;
        return true;
    };
    auto put_int = [&](int64_t v) HYPERJSON_LAMBDA_INLINE {
        ++cnt;
        if (HYPERJSON_LIKELY(static_cast<uint64_t>(v) + (1ULL << 55) < (1ULL << 56))) {
            *w++ = detail::make_tag(detail::T_INT, static_cast<uint64_t>(v) & detail::kPayloadMask);
        } else {
            *w++ = detail::make_tag(detail::T_INT64, 0);
            *w++ = static_cast<uint64_t>(v);
        }
    };
    auto open = [&](uint8_t type, bool obj) HYPERJSON_LAMBDA_INLINE -> bool {
        if (HYPERJSON_UNLIKELY(sp >= ctx.limit)) return false;
        ++cnt;
        sp->start = w;
        sp->ck = (cnt << 1) | static_cast<uint64_t>(in_obj);
        ++sp;
        if (HYPERJSON_UNLIKELY(sp > ctx.hi)) ctx.hi = sp;
        cnt = 0;
        in_obj = obj;
        *w++ = detail::make_tag(type, 0);
        return true;
    };
    auto put_empty = [&](uint8_t type, uint8_t end_type) HYPERJSON_LAMBDA_INLINE -> bool {
        if (HYPERJSON_UNLIKELY(sp >= ctx.limit)) return false;
        ++cnt;
        *w = detail::make_tag(type, static_cast<uint64_t>(w - t) + 1);
        ++w;
        *w++ = detail::make_tag(end_type, 0);
        return true;
    };
    const auto depth = [&]() HYPERJSON_LAMBDA_INLINE { return static_cast<size_t>(sp - st); };   // open containers
    auto skip_ws_body = [&](size_t lvl) HYPERJSON_LAMBDA_INLINE {
        // Precondition: *cur <= ' '.
        const uint8_t c0 = *cur;
        if (c0 == ' ' && cur[1] > ' ') { ++cur; return; }   // single space (", ", ": ")
        if (HYPERJSON_LIKELY(c0 == '\n')) {
            if constexpr (std::endian::native == std::endian::little) {
                const size_t n = 1 + static_cast<size_t>(ctx.ind) * lvl;
                constexpr uint64_t kNlSp7 = 0x202020202020200AULL;
                constexpr uint64_t kSp8   = 0x2020202020202020ULL;
                if (HYPERJSON_LIKELY(n <= 16)) {
                    const uint64_t w0 = load_le64(cur) ^ kNlSp7;
                    const uint64_t x = (n >= 8)
                        ? (w0 | (load_le64(cur + n - 8) ^ kSp8))
                        : (w0 << ((8u - static_cast<unsigned>(n)) << 3));
                    if (HYPERJSON_LIKELY(x == 0 && cur[n] > ' ')) { cur += n; return; }
                } else if (HYPERJSON_LIKELY(n <= 32)) {
                    uint64_t x = (load_le64(cur) ^ kNlSp7) | (load_le64(cur + 8) ^ kSp8) | (load_le64(cur + n - 8) ^ kSp8);
                    if (n > 24) x |= load_le64(cur + 16) ^ kSp8;
                    if (HYPERJSON_LIKELY(x == 0 && cur[n] > ' ')) { cur += n; return; }
                }
            }
            if (cur[1] > ' ') { ++cur; return; }
        } else {
            if (HYPERJSON_UNLIKELY(!kWsTab.v[c0])) return;
            if (cur[1] > ' ') { ++cur; return; }
        }
        cur = skip_ws_fallback(cur, lvl, ctx);
    };
    auto skip_ws = [&](size_t lvl) HYPERJSON_LAMBDA_INLINE {
        if (HYPERJSON_UNLIKELY(*cur <= ' ')) skip_ws_body(lvl);
    };

    if (HYPERJSON_UNLIKELY(cur >= ctx.end || (*cur != '{' && *cur != '['))) return false;

value:   // cur at the first byte of a value
    c = *cur;
    if (c == '"') {
        if (HYPERJSON_UNLIKELY(!read_str(cur + 1, false))) return false;
        goto after_value;
    }
    if (static_cast<uint8_t>(c - '0') <= 9 || c == '-') {
        // Short numbers are read a byte at a time: the loop exits are predicted, so the next token's
        // address does not wait on loaded data. Anything long or unusual goes to the strict parser.
        start = cur;
        num_neg = c == '-';
        cur += num_neg;
        const uint8_t d0 = static_cast<uint8_t>(*cur - '0');
        if (HYPERJSON_LIKELY(static_cast<uint8_t>(d0 - 1) < 9)) {
            uint64_t val = d0;
            uint64_t d;
            if ((d = static_cast<uint8_t>(cur[1] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(cur[2] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(cur[3] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(cur[4] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(cur[5] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(cur[6] - '0')) <= 9) { val = val * 10 + d;
            if ((d = static_cast<uint8_t>(cur[7] - '0')) <= 9) {
                // 8 to 19 digits: up to three 8-byte words via SWAR.
                const uint8_t* const ds = cur;
                const uint64_t b2 = load_le64(ds + 8);
                const uint64_t nb = ((b2 + 0x4646464646464646ULL) | (b2 - 0x3030303030303030ULL)) & 0x8080808080808080ULL;
                uint64_t mag = parse_8_digits_swar(load_le64(ds));
                const uint8_t* e;
                if (HYPERJSON_LIKELY(nb != 0)) {
                    const unsigned lb = ctz64(nb) >> 3;
                    if (lb) mag = mag * POW10_U64[lb] + chunk_value(b2, lb);
                    e = ds + 8 + lb;
                } else {
                    const uint64_t c2 = load_le64(ds + 16);
                    const uint64_t nc = ((c2 + 0x4646464646464646ULL) | (c2 - 0x3030303030303030ULL)) & 0x8080808080808080ULL;
                    const unsigned lc = nc ? ctz64(nc) >> 3 : 8;
                    if (lc > 3) goto number_full;                  // 20 digits or more: maybe a uint64
                    mag = mag * 100000000ULL + parse_8_digits_swar(b2);
                    if (lc) mag = mag * POW10_U64[lc] + chunk_value(c2, lc);
                    e = ds + 16 + lc;
                }
                if (HYPERJSON_LIKELY(ends_number(static_cast<char>(*e)) && mag <= (num_neg ? 1ULL << 63 : static_cast<uint64_t>(INT64_MAX)))) {
                    put_int(num_neg ? static_cast<int64_t>(0 - mag) : static_cast<int64_t>(mag));
                    cur = e;
                    goto after_value;
                }
                goto number_full;
            } else cur += 7;
            } else cur += 6;
            } else cur += 5;
            } else cur += 4;
            } else cur += 3;
            } else cur += 2;
            } else cur += 1;
            const uint8_t sep = *cur;
            if (HYPERJSON_LIKELY(sep != '.' && (sep | 0x20) != 'e')) {
                ++cnt;
                *w++ = detail::make_tag(detail::T_INT, static_cast<uint64_t>(num_neg ? -static_cast<int64_t>(val) : static_cast<int64_t>(val)) & detail::kPayloadMask);
                goto after_value;
            }
            num_val = val;
            if (sep == '.') goto num_frac;
            goto number_full;
        }
        if (HYPERJSON_UNLIKELY(d0 != 0)) goto number_full;
        ++cur;
        if (HYPERJSON_UNLIKELY(static_cast<uint8_t>(*cur - '0') <= 9)) goto number_full;   // leading zero
        num_val = 0;
        if (*cur == '.') goto num_frac;
        if (HYPERJSON_UNLIKELY((*cur | 0x20) == 'e' || num_neg)) goto number_full;   // exponent or "-0"
        ++cnt;
        *w++ = detail::make_tag(detail::T_INT, 0);
        goto after_value;
    num_frac:
#if !defined(FLT_EVAL_METHOD) || FLT_EVAL_METHOD == 0
        {   // Check 8+ fraction digits first via one 8-byte SWAR load so full-precision coordinates
            // (canada.json) skip the 7-multiply serial chain and go straight to decimal_window.
            ++cur;
            const uint8_t* const fs = cur;
            const uint64_t fw = load_le64(fs);
            if (is_8_digits(fw)) {
                double v;
                if (HYPERJSON_LIKELY(num_val < 1000)) {
                    if (const uint8_t* const e = sp::decimal_window(fs, fw, num_val, num_neg, v)) {
                        cur = e;
                        ++cnt;
                        *w++ = detail::make_tag(detail::T_DOUBLE, static_cast<uint64_t>(start - buf) & detail::kOffMask);
                        std::memcpy(w++, &v, 8);
                        goto after_value;
                    }
                }
                goto number_full;
            }
            // int.frac with at most 7 digits each: all digits as one integer below 10^14, one exact division (Clinger)
            uint64_t d = static_cast<uint8_t>(*fs - '0');
            if (HYPERJSON_UNLIKELY(d > 9)) goto number_full;
            uint64_t fr = d;
            if ((d = static_cast<uint8_t>(fs[1] - '0')) <= 9) { fr = fr * 10 + d;
            if ((d = static_cast<uint8_t>(fs[2] - '0')) <= 9) { fr = fr * 10 + d;
            if ((d = static_cast<uint8_t>(fs[3] - '0')) <= 9) { fr = fr * 10 + d;
            if ((d = static_cast<uint8_t>(fs[4] - '0')) <= 9) { fr = fr * 10 + d;
            if ((d = static_cast<uint8_t>(fs[5] - '0')) <= 9) { fr = fr * 10 + d;
            if ((d = static_cast<uint8_t>(fs[6] - '0')) <= 9) { fr = fr * 10 + d;
                cur = fs + 7;
            } else cur = fs + 6;
            } else cur = fs + 5;
            } else cur = fs + 4;
            } else cur = fs + 3;
            } else cur = fs + 2;
            } else cur = fs + 1;
            if (HYPERJSON_UNLIKELY((*cur | 0x20) == 'e')) goto number_full;
            const unsigned nf = static_cast<unsigned>(cur - fs);
            const double v = clinger(num_val * POW10_U64[nf] + fr, nf, num_neg);
            ++cnt;
            *w++ = detail::make_tag(detail::T_DOUBLE, static_cast<uint64_t>(start - buf) & detail::kOffMask);
            std::memcpy(w++, &v, 8);
            goto after_value;
        }
#endif
        goto number_full;
    }
    if (c == '{') {
        ++cur;
    open_obj:
        if (HYPERJSON_LIKELY(*cur == '"')) {
            if (!open(detail::T_OBJ, true)) return false;
            goto obj_key_quote;
        }
        skip_ws(depth() + 1);
        if (*cur == '}') {
            if (!put_empty(detail::T_OBJ, detail::T_OBJ_END)) return false;
            ++cur;
            if (HYPERJSON_UNLIKELY(sp == st)) goto done;
            goto after_value;
        }
        if (!open(detail::T_OBJ, true)) return false;
        goto obj_key_no_ws;
    }
    if (c == '[') {
        ++cur;
        if (HYPERJSON_UNLIKELY(*cur <= ' ')) skip_ws_body(depth() + 1);
        if (*cur == ']') {
            if (!put_empty(detail::T_ARR, detail::T_ARR_END)) return false;
            ++cur;
            if (HYPERJSON_UNLIKELY(sp == st)) goto done;
            goto after_value;
        }
        if (!open(detail::T_ARR, false)) return false;
        goto value;
    }
    if (c == 't') {
        uint32_t x;
        std::memcpy(&x, cur, 4);
        if (x != sp::kTrueU32) return false;
        cur += 4;
        ++cnt;
        *w++ = detail::make_tag(detail::T_TRUE, 0);
        goto after_value;
    }
    if (c == 'f') {
        uint32_t x;
        std::memcpy(&x, cur + 1, 4);
        if (x != sp::kAlseU32) return false;
        cur += 5;
        ++cnt;
        *w++ = detail::make_tag(detail::T_FALSE, 0);
        goto after_value;
    }
    if (c == 'n') {
        uint32_t x;
        std::memcpy(&x, cur, 4);
        if (x != sp::kNullU32) return false;
        cur += 4;
        ++cnt;
        *w++ = detail::make_tag(detail::T_NULL, 0);
        goto after_value;
    }
    return false;

number_full: {   // anything but a short integer: the strict number grammar, then where the token ends
    const NumSlowRes nr = parse_number_slow(start, buf, w);
    if (HYPERJSON_UNLIKELY(!nr.cur)) return false;
    cur = nr.cur;
    w = nr.w;
    ++cnt;
    goto after_value;
}

obj_key:
    if constexpr (std::endian::native == std::endian::little) {
        if (HYPERJSON_LIKELY(*cur == '\n')) {
            const size_t n = 1 + static_cast<size_t>(ctx.ind) * depth();
            if (HYPERJSON_LIKELY(n <= 16)) {
                constexpr uint64_t kNlSp7 = 0x202020202020200AULL;
                constexpr uint64_t kSp8   = 0x2020202020202020ULL;
                const uint64_t w0 = load_le64(cur) ^ kNlSp7;
                const uint64_t x = (n >= 8)
                    ? (w0 | (load_le64(cur + n - 8) ^ kSp8))
                    : (w0 << ((8u - static_cast<unsigned>(n)) << 3));
                if (HYPERJSON_LIKELY(x == 0 && cur[n] == '"')) {
                    cur += n;
                    goto obj_key_quote;
                }
            }
        }
    }
    skip_ws(depth());
obj_key_no_ws:
    if (HYPERJSON_UNLIKELY(*cur != '"')) return false;
obj_key_quote:
    if (HYPERJSON_UNLIKELY(!read_str(cur + 1, true))) return false;
    if (HYPERJSON_UNLIKELY(*cur != ':')) {
        cur = sp::skip_ws_slow(cur, ctx.end);
        if (cur >= ctx.end || *cur != ':') return false;
    }
    ++cur;
    if (*cur == ' ') ++cur;
    if (HYPERJSON_UNLIKELY(*cur <= ' ')) skip_ws_body(depth());
    goto value;

after_value:
    c = *cur;
    if (c == ',') {
        ++cur;
        if (in_obj) {
            if (HYPERJSON_LIKELY(*cur == '"')) goto obj_key_quote;
            goto obj_key;
        }
        if (*cur == ' ') ++cur;
        if (*cur == '{') { ++cur; goto open_obj; }
        if (HYPERJSON_UNLIKELY(*cur <= ' ')) skip_ws_body(depth());
        goto value;
    }
    if (c == (in_obj ? '}' : ']')) {
        ++cur;
        const Frame f = *--sp;
        *f.start |= static_cast<uint64_t>(w - t);
        *w++ = detail::make_tag(in_obj ? detail::T_OBJ_END : detail::T_ARR_END, in_obj ? cnt >> 1 : cnt);
        cnt = f.ck >> 1;
        in_obj = (f.ck & 1) != 0;
        if (HYPERJSON_UNLIKELY(sp == st)) goto done;
        goto after_value;
    }
    if (HYPERJSON_LIKELY(c <= ' ' && kWsTab.v[c])) {
        if (HYPERJSON_UNLIKELY(cur >= ctx.end)) return false;
        skip_ws_body(depth() - 1);
        if (HYPERJSON_UNLIKELY(cur >= ctx.end)) return false;
        goto after_value;
    }
    return false;

done:
    cur = sp::skip_ws_slow(cur, ctx.end);
    if (cur != ctx.end) return false;
    ctx.b.w = w;
    ctx.b.hi = reinterpret_cast<TapeBuilder<false>::Frame*>(ctx.hi);
    return true;
}

} // namespace detail::spx
template <bool Checked>
inline Error Document::build_tape(const char* data, size_t len, const Options& opt) {
    TapeBuilder<Checked> b(*this, data, len, opt.max_depth);
    Error e = detail::sax_run(data, len, b, opt);  // data is padded: a PaddedBuffer
    if (e == Error::Ok && b.err != Error::Ok) e = b.err;
    if (e != Error::Ok) return e;
    if (!b.ensure(1)) return Error::OutOfMemory;
    *b.w++ = detail::make_tag(detail::T_ROOT_END, 0);
    b.t[0] |= static_cast<uint64_t>(b.w - b.t) - 1;
    tape_ = b.t;
    tape_n_ = static_cast<size_t>(b.w - b.t);
    depth_ = static_cast<size_t>(b.hi - b.st);
    b.t = nullptr;
    return Error::Ok;
}

inline Error Document::build(const char* data, size_t len, const Options& opt) {
    std::free(tape_);
    tape_ = nullptr;
    tape_n_ = 0;
    depth_ = 0;
    arena_.clear();
    lazy_.reset();
    has_lazy_ = false;
    pool_.clear();
    objs_.clear();
    base_ = data;
    input_len_ = len;
    constexpr size_t kUncheckedMax = HYPERJSON_DOM_UNCHECKED_MAX;  // beyond this the tape grows as it is written

    // The single-pass builder (detail::spx) first, for documents it can read faster than the staged
    // parser: strict input whose root is an object or array. It gives up (and the staged parser below
    // reads the document, and owns every error code) when it fails or finds the document costly.
#if !defined(HYPERJSON_NO_SINGLE_PASS)
    if (opt.single_pass && !opt.allow_comments && !opt.allow_trailing_commas && !opt.allow_nan_inf &&
        !opt.allow_invalid_unicode && opt.validate_utf8 && len <= kUncheckedMax) {
        const uint8_t* const first = detail::sp::skip_ws_slow(reinterpret_cast<const uint8_t*>(data), reinterpret_cast<const uint8_t*>(data) + len);
        if (first < reinterpret_cast<const uint8_t*>(data) + len && (*first == '{' || *first == '[')) {
            TapeBuilder<false> b(*this, data, len, opt.max_depth);
            if (b.err != Error::Ok) return b.err;
#ifdef HYPERJSON_SPX_STATS
            ++detail::spx::g_tried;
#endif
            if (detail::spx::parse(b, reinterpret_cast<const uint8_t*>(data), len, opt.max_depth, first) && b.ensure(1)) {
#ifdef HYPERJSON_SPX_STATS
                ++detail::spx::g_taken;
#endif
                *b.w++ = detail::make_tag(detail::T_ROOT_END, 0);
                b.t[0] |= static_cast<uint64_t>(b.w - b.t) - 1;
                tape_ = b.t;
                tape_n_ = static_cast<size_t>(b.w - b.t);
                depth_ = static_cast<size_t>(b.hi - b.st);
                b.t = nullptr;
                if (has_lazy_) lazy_ = std::make_unique<Lazy>();
                arena_.append(32, '\0');
                return Error::Ok;
            }
            arena_.clear();   // whatever the attempt decoded
            has_lazy_ = false;
        }
    }
#endif

    const Error e = len <= kUncheckedMax ? build_tape<false>(data, len, opt)
                                         : build_tape<true>(data, len, opt);
    if (e != Error::Ok) return e;
    if (has_lazy_) lazy_ = std::make_unique<Lazy>();
    arena_.append(32, '\0');  // slack so string copies may read a few bytes past a string's end
    return Error::Ok;
}

// ---------------------------------------------------------------------------------------
// Value
// ---------------------------------------------------------------------------------------
inline Type Value::type() const noexcept {
    switch (detail::tag_of(doc_->word(i_))) {
        case detail::T_NULL: return Type::Null;
        case detail::T_FALSE: case detail::T_TRUE: return Type::Bool;
        case detail::T_INT: case detail::T_INT64: return Type::Int64;
        case detail::T_UINT64: return Type::UInt64;
        case detail::T_DOUBLE: return Type::Double;
        case detail::T_STR: case detail::T_STRD: case detail::T_STRL: case detail::T_STRDL: case detail::T_STRE: case detail::T_STRP: return Type::String;
        case detail::T_ARR: return Type::Array;
        default: return Type::Object;
    }
}

inline Error Value::get_bool(bool& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const uint8_t t = detail::tag_of(doc_->word(i_));
    if (t != detail::T_TRUE && t != detail::T_FALSE) return Error::TypeMismatch;
    out = t == detail::T_TRUE;
    return Error::Ok;
}

inline Error Value::get_int64(int64_t& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const uint64_t w = doc_->word(i_);
    switch (detail::tag_of(w)) {
        case detail::T_INT: out = static_cast<int64_t>(w << 8) >> 8; return Error::Ok;  // sign-extend 56 bits
        case detail::T_INT64: out = static_cast<int64_t>(doc_->word(i_ + 1)); return Error::Ok;
        case detail::T_UINT64: return Error::NumberOverflow;                             // always > INT64_MAX
        default: return Error::TypeMismatch;
    }
}

inline Error Value::get_uint64(uint64_t& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const uint64_t w = doc_->word(i_);
    switch (detail::tag_of(w)) {
        case detail::T_INT: { const int64_t v = static_cast<int64_t>(w << 8) >> 8; if (v < 0) return Error::NumberOverflow; out = static_cast<uint64_t>(v); return Error::Ok; }
        case detail::T_INT64: { const int64_t v = static_cast<int64_t>(doc_->word(i_ + 1)); if (v < 0) return Error::NumberOverflow; out = static_cast<uint64_t>(v); return Error::Ok; }
        case detail::T_UINT64: out = doc_->word(i_ + 1); return Error::Ok;
        default: return Error::TypeMismatch;
    }
}

inline Error Value::get_double(double& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    const uint64_t w = doc_->word(i_);
    switch (detail::tag_of(w)) {
        case detail::T_INT: out = static_cast<double>(static_cast<int64_t>(w << 8) >> 8); return Error::Ok;
        case detail::T_INT64: out = static_cast<double>(static_cast<int64_t>(doc_->word(i_ + 1))); return Error::Ok;
        case detail::T_UINT64: out = static_cast<double>(doc_->word(i_ + 1)); return Error::Ok;
        case detail::T_DOUBLE: { const uint64_t b = doc_->word(i_ + 1); std::memcpy(&out, &b, 8); return Error::Ok; }
        default: return Error::TypeMismatch;
    }
}

inline Error Value::get_string(std::string_view& out) const noexcept {
    if (!valid()) return Error::TypeMismatch;
    switch (detail::tag_of(doc_->word(i_))) {
        case detail::T_STR: case detail::T_STRD: case detail::T_STRL: case detail::T_STRDL: case detail::T_STRE: case detail::T_STRP: out = doc_->string_at(i_); return Error::Ok;
        default: return Error::TypeMismatch;
    }
}

inline size_t Value::container_end() const noexcept { return static_cast<size_t>(doc_->word(i_) & detail::kPayloadMask); }
inline size_t Value::next_index() const noexcept { return doc_->next(i_); }
inline std::string_view Value::as_string_at_key() const noexcept { return doc_->string_at(i_); }
inline size_t Value::after_key() const noexcept {
    const uint8_t t = detail::tag_of(doc_->word(i_));
    return i_ + (detail::wide_tag(t) ? 2 : 1);
}

inline size_t Value::size() const noexcept {
    if (!valid()) return 0;
    const uint64_t w = doc_->word(i_);
    const uint8_t t = detail::tag_of(w);
    if (t != detail::T_ARR && t != detail::T_OBJ) return 0;
    return static_cast<size_t>(doc_->word(static_cast<size_t>(w & detail::kPayloadMask)) & detail::kPayloadMask);
}

inline Value Value::operator[](size_t index) const noexcept {
    if (!is_array()) return {};
    size_t j = i_ + 1;
    for (size_t k = 0; detail::tag_of(doc_->word(j)) != detail::T_ARR_END; ++k, j = doc_->next(j)) {
        if (k == index) return Value(doc_, j);
    }
    return {};
}

inline Value Value::operator[](std::string_view key) const noexcept {
    if (!is_object()) return {};
    const size_t j = doc_->find_member(i_, key);
    return j == SIZE_MAX ? Value() : Value(doc_, j);
}

class Value::ArrayRange {
public:
    class iterator {
    public:
        Value operator*() const noexcept { return Value(doc_, j_); }
        iterator& operator++() noexcept { j_ = doc_->next(j_); return *this; }
        bool operator!=(const iterator& o) const noexcept { return j_ != o.j_; }
        bool operator==(const iterator& o) const noexcept { return j_ == o.j_; }
    private:
        friend class ArrayRange;
        iterator(const Document* d, size_t j) noexcept : doc_(d), j_(j) {}
        const Document* doc_;
        size_t j_;
    };
    iterator begin() const noexcept { return iterator(doc_, first_); }
    iterator end() const noexcept { return iterator(doc_, last_); }
    size_t size() const noexcept { return count_; }
private:
    friend class Value;
    ArrayRange(const Document* d, size_t first, size_t last, size_t count) noexcept : doc_(d), first_(first), last_(last), count_(count) {}
    const Document* doc_;
    size_t first_, last_, count_;
};

class Value::ObjectRange {
public:
    class iterator {
    public:
        Member operator*() const noexcept { return Member{doc_->string_at(j_), Value(doc_, j_ + 1)}; }
        iterator& operator++() noexcept { j_ = doc_->next(j_ + 1); return *this; }
        bool operator!=(const iterator& o) const noexcept { return j_ != o.j_; }
        bool operator==(const iterator& o) const noexcept { return j_ == o.j_; }
    private:
        friend class ObjectRange;
        iterator(const Document* d, size_t j) noexcept : doc_(d), j_(j) {}
        const Document* doc_;
        size_t j_;
    };
    iterator begin() const noexcept { return iterator(doc_, first_); }
    iterator end() const noexcept { return iterator(doc_, last_); }
    size_t size() const noexcept { return count_; }
private:
    friend class Value;
    ObjectRange(const Document* d, size_t first, size_t last, size_t count) noexcept : doc_(d), first_(first), last_(last), count_(count) {}
    const Document* doc_;
    size_t first_, last_, count_;
};

inline Value::ArrayRange Value::array() const noexcept {
    if (!is_array()) return ArrayRange(doc_, 0, 0, 0);
    const size_t end = static_cast<size_t>(doc_->word(i_) & detail::kPayloadMask);
    return ArrayRange(doc_, i_ + 1, end, size());
}
inline Value::ObjectRange Value::object() const noexcept {
    if (!is_object()) return ObjectRange(doc_, 0, 0, 0);
    const size_t end = static_cast<size_t>(doc_->word(i_) & detail::kPayloadMask);
    return ObjectRange(doc_, i_ + 1, end, size());
}

// ---------------------------------------------------------------------------------------
// Lookup by key, with an optional hash index for big objects.
// ---------------------------------------------------------------------------------------
inline size_t Document::find_member(size_t obj, std::string_view key) const noexcept {
    auto key_words = [&](size_t j) -> size_t {
        const uint8_t t = detail::tag_of(word(j));
        return detail::wide_tag(t) ? 2 : 1;
    };
    if (!objs_.empty()) {
        auto it = std::lower_bound(objs_.begin(), objs_.end(), obj, [](const std::pair<uint64_t, uint64_t>& a, size_t v) { return a.first < v; });
        if (it != objs_.end() && it->first == obj) {
            const uint64_t* table = pool_.data() + it->second;
            const size_t mask = static_cast<size_t>(table[0]);
            const uint64_t h = detail::hash_bytes(key.data(), key.size());
            const uint64_t tag16 = (h >> 48) | 1;  // never 0, so an empty slot differs
            for (size_t s = static_cast<size_t>(h) & mask;; s = (s + 1) & mask) {
                const uint64_t slot = table[1 + s];
                if (slot == 0) return SIZE_MAX;
                if ((slot >> 48) == tag16) {
                    const size_t kj = static_cast<size_t>(slot & ((1ULL << 48) - 1)) - 1;  // the key's tape index
                    if (string_at(kj) == key) return kj + key_words(kj);
                }
            }
        }
    }
    const size_t end = static_cast<size_t>(tape_[obj] & detail::kPayloadMask);
    for (size_t j = obj + 1; j < end;) {
        const size_t v = j + key_words(j);
        if (string_at(j) == key) return v;
        j = next(v);
    }
    return SIZE_MAX;
}

inline void Document::build_index(size_t min_keys) {
    pool_.clear();
    objs_.clear();
    for (size_t i = 1; i + 1 < tape_n_;) {
        const uint8_t t = detail::tag_of(word(i));
        if (t != detail::T_OBJ) { i = (t == detail::T_ARR) ? i + 1 : next(i); continue; }
        const size_t end = static_cast<size_t>(tape_[i] & detail::kPayloadMask);
        const size_t count = static_cast<size_t>(tape_[end] & detail::kPayloadMask);
        if (count >= min_keys) {
            size_t cap = 4;
            while (cap < count * 2) cap *= 2;
            const size_t base = pool_.size();
            pool_.resize(base + 1 + cap, 0);
            pool_[base] = cap - 1;
            uint64_t* table = pool_.data() + base;
            for (size_t j = i + 1; j < end;) {
                const std::string_view k = string_at(j);
                const uint8_t kt = detail::tag_of(word(j));
                const size_t val = j + (detail::wide_tag(kt) ? 2 : 1);
                const uint64_t h = detail::hash_bytes(k.data(), k.size());
                const uint64_t tag16 = (h >> 48) | 1;
                bool dup = false;
                size_t s = static_cast<size_t>(h) & (cap - 1);
                for (; table[1 + s] != 0; s = (s + 1) & (cap - 1)) {
                    const uint64_t slot = table[1 + s];
                    if ((slot >> 48) == tag16 && string_at(static_cast<size_t>(slot & ((1ULL << 48) - 1)) - 1) == k) { dup = true; break; }
                }
                if (!dup) table[1 + s] = (tag16 << 48) | (static_cast<uint64_t>(j) + 1);  // the first of repeated keys wins
                j = next(val);
            }
            objs_.emplace_back(i, base);
        }
        ++i;  // keep walking inside the object: nested objects are indexed too
    }
}

// ---------------------------------------------------------------------------------------
// JSON Pointer (RFC 6901)
// ---------------------------------------------------------------------------------------
inline Value Value::at_pointer(std::string_view ptr) const noexcept {
    Value cur = *this;
    if (!cur.valid()) return {};
    if (ptr.empty()) return cur;
    if (ptr[0] != '/') return {};
    std::string tok;
    size_t pos = 0;
    while (pos < ptr.size()) {
        ++pos;  // skip '/'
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
// Serialization: one iterative walk over the tape, writing straight into a byte buffer.
// ---------------------------------------------------------------------------------------
namespace detail {

struct OutBuf {
    char* p = nullptr;
    size_t n = 0, cap = 0;
    bool oom = false;
    ~OutBuf() { std::free(p); }
    // room for `need` more bytes (plus a little slack for the unconditional wide stores)
    HYPERJSON_INLINE bool room(size_t need) {
        if (HYPERJSON_LIKELY(n + need + 64 <= cap)) return true;
        return grow(need);
    }
    HYPERJSON_NOINLINE bool grow(size_t need) {
        if (oom) return false;
        size_t ncap;
        if (cap == 0) {
            // The first allocation is exactly what the caller asked for, to whole pages, not the next power of two. A request of
            // 19.7 MB (the bound for a 3.3 MB document) became 32 MB, which glibc will not raise its mmap threshold for (it stops
            // adapting at 32 MB): every write then mapped a fresh buffer and took a page fault for each page of output, 30-38% of
            // the time on x86 and Arm runners, where yyjson took none. Below that size the freed buffer is reused.
            ncap = (n + need + 64 + 4095) & ~size_t(4095);
        } else {
            ncap = cap * 2;
            while (ncap < n + need + 64) ncap *= 2;
        }
        char* np = static_cast<char*>(std::realloc(p, ncap));
        if (!np) { oom = true; return false; }
        p = np;
        cap = ncap;
        return true;
    }
};

// Length of the number token at s: up to the first , ] } or byte below '!' (whitespace, and the
// NUL padding after the input), eight bytes at a time. The lowest flagged byte is exact: the
// borrow that can flag a byte falsely only runs upward from a byte that is flagged truly.
HYPERJSON_INLINE size_t number_length(const char* s) noexcept {
    constexpr uint64_t ones = 0x0101010101010101ULL, high = 0x8080808080808080ULL;
    for (size_t k = 0;; k += 8) {
        const uint64_t x = load_le64(s + k);
        const uint64_t comma = x ^ (ones * ','), close = (x | (ones * 0x20)) ^ (ones * '}');   // ']' | 0x20 == '}'
        const uint64_t m = (((comma - ones) & ~comma) | ((close - ones) & ~close) | ((x - ones * '!') & ~x)) & high;
        if (m) return k + (ctz64(m) >> 3);
    }
}

// Copies n bytes to out; the source must be readable 16 bytes past src + n, and out has slack.
HYPERJSON_INLINE char* copy_bytes(char* out, const char* src, size_t n) noexcept {
    if (HYPERJSON_LIKELY(n <= 16)) { char t[16]; std::memcpy(t, src, 16); std::memcpy(out, t, 16); return out + n; }
    if (n <= 32) {
        char a[16], b[16];
        std::memcpy(a, src, 16);
        std::memcpy(b, src + n - 16, 16);
        std::memcpy(out, a, 16);
        std::memcpy(out + n - 16, b, 16);
        return out + n;
    }
    std::memcpy(out, src, n);
    return out + n;
}

}  // namespace detail

namespace detail {
// Compact output of an object or array, the common case: no escape options, doubles printed (not copied), and a buffer
// the caller sized for the worst case, so nothing is checked for room. Separate entry points for a member and for an
// element, and the comma written between two values, so no value asks whether it is the first. Returns false, with
// out.n unchanged, at a number that is not finite: serialize_tape knows what the options say to do with it.
inline bool write_compact(const Document& d, size_t root, const WriteOptions& opt, OutBuf& out) {
    const uint64_t* const t = d.tape_;
    auto ld = [&](size_t k) HYPERJSON_LAMBDA_INLINE { return Document::ld(t + k); };  // string words may be rewritten by a lazy decode
    const char* const base = d.base_;
    char* p = out.p + out.n;
    uint64_t w = ld(root);
    size_t j = root + 1, end = static_cast<size_t>(w & kPayloadMask);
    bool obj = tag_of(w) == T_OBJ;
    uint32_t fp_miss = 0;
    // The parents of the open container, as end << 1 | object; past 64 levels they go on the heap.
    size_t frames[64];
    size_t nframes = 0;
    std::vector<size_t> deep;
    // A string that is not plain input text: decoded, so it may need escaping. Returns the index after it.
    auto put_decoded = [&](size_t i, uint8_t tg) HYPERJSON_LAMBDA_INLINE -> size_t {
        const std::string_view sv = d.string_at(i);
        p = write_string(sv.data(), sv.size(), p, opt);
        return i + (wide_tag(tg) ? 2 : 1);
    };

    *p++ = obj ? '{' : '[';
    if (HYPERJSON_UNLIKELY(j >= end)) {
        *p++ = obj ? '}' : ']';
        if (opt.newline_at_end) *p++ = '\n';
        out.n = static_cast<size_t>(p - out.p);
        return true;
    }

    for (;;) {
        if (obj) {   // j is at a key
            const uint64_t kw = ld(j);
            if (HYPERJSON_LIKELY(tag_of(kw) == T_STR)) {
                const char* const kp = base + (kw & kOffMask);
                const size_t kn = static_cast<size_t>((kw >> 36) & 0xFFFFF);
                if (HYPERJSON_LIKELY(kn <= 13 && kp[kn + 1] == ':')) {   // compact input: key, both quotes and colon in one copy
                    p = copy_bytes(p, kp - 1, kn + 3);
                } else {
                    p = copy_bytes(p, kp - 1, kn + 2);
                    *p++ = ':';
                }
                ++j;
            } else {
                j = put_decoded(j, tag_of(kw));
                *p++ = ':';
            }
        }
        w = ld(j);
        switch (tag_of(w)) {
            case T_STR: {
                const char* const sp = base + (w & kOffMask);
                const size_t sn = static_cast<size_t>((w >> 36) & 0xFFFFF);
                p = copy_bytes(p, sp - 1, sn + 2);   // T_STR is surrounded by '"' in the padded input
                ++j;
                break;
            }
            case T_INT:
            case T_INT64:
            case T_UINT64: {
                uint64_t u;
                if (HYPERJSON_LIKELY(tag_of(w) == T_INT)) {
                    const int64_t v = static_cast<int64_t>(w << 8) >> 8;
                    if (v < 0) { *p++ = '-'; u = static_cast<uint64_t>(-v); }
                    else u = static_cast<uint64_t>(v);
                    ++j;
                } else if (tag_of(w) == T_INT64) {
                    const int64_t v = static_cast<int64_t>(t[j + 1]);
                    if (v < 0) { *p++ = '-'; u = 0ULL - static_cast<uint64_t>(v); }
                    else u = static_cast<uint64_t>(v);
                    j += 2;
                } else {
                    u = t[j + 1];
                    j += 2;
                }
                p = write_u64(u, p);
                break;
            }
            case T_NULL: case T_FALSE: case T_TRUE: {   // one case for the three: which of them it is selects data, not a branch
                static constexpr char kLit[3][8] = {{'n', 'u', 'l', 'l'}, {'f', 'a', 'l', 's', 'e'}, {'t', 'r', 'u', 'e'}};
                static constexpr uint8_t kLen[3] = {4, 5, 4};
                std::memcpy(p, kLit[tag_of(w)], 8);
                p += kLen[tag_of(w)];
                ++j;
                break;
            }
            case T_DOUBLE: {
                double v;
                std::memcpy(&v, &t[j + 1], 8);
                if (HYPERJSON_UNLIKELY(!std::isfinite(v))) return false;
                const DoubleRes dr = write_double_adaptive(v, p, fp_miss);
                p = dr.end;
                fp_miss = dr.fp_miss;
                j += 2;
                break;
            }
            case T_OBJ: case T_ARR: {
                const size_t cend = static_cast<size_t>(w & kPayloadMask);
                if (cend == j + 1) {   // empty: no frame
                    p[0] = tag_of(w) == T_OBJ ? '{' : '[';
                    p[1] = tag_of(w) == T_OBJ ? '}' : ']';
                    p += 2;
                    j = cend + 1;
                    break;
                }
                const size_t f = end << 1 | static_cast<size_t>(obj);
                if (HYPERJSON_LIKELY(nframes < 64)) frames[nframes] = f; else deep.push_back(f);
                ++nframes;
                end = cend;
                obj = tag_of(w) == T_OBJ;
                *p++ = obj ? '{' : '[';
                ++j;
                continue;
            }
            default:
                j = put_decoded(j, tag_of(w));
                break;
        }
        if (HYPERJSON_LIKELY(j < end)) {
            *p++ = ',';
            continue;
        }
        for (;;) {
            *p++ = obj ? '}' : ']';
            if (nframes == 0) {
                if (opt.newline_at_end) *p++ = '\n';
                out.n = static_cast<size_t>(p - out.p);
                return true;
            }
            j = end + 1;
            --nframes;
            size_t f;
            if (HYPERJSON_LIKELY(nframes < 64)) f = frames[nframes]; else { f = deep.back(); deep.pop_back(); }
            end = f >> 1;
            obj = (f & 1) != 0;
            if (j < end) {
                *p++ = ',';
                break;
            }
        }
    }
}

// Pretty-printed output of an object or array, the common case: no escape options, doubles
// printed (not copied), and a buffer the caller sized for the worst case. Mirrors write_compact:
// reducible loop, no `first` flag, single 16-byte store for "\n   ..." and ",\n   ...",
// combined quote-copy for T_STR keys/values, and adaptive double writer.
inline bool write_pretty(const Document& d, size_t root, const WriteOptions& opt, OutBuf& out) {
    const uint64_t* const t = d.tape_;
    auto ld = [&](size_t k) HYPERJSON_LAMBDA_INLINE { return Document::ld(t + k); };
    const char* const base = d.base_;
    const size_t step = opt.indent;
    char* p = out.p + out.n;
    uint64_t w = ld(root);
    size_t j = root + 1, end = static_cast<size_t>(w & kPayloadMask);
    bool obj = tag_of(w) == T_OBJ;
    size_t ind = step;
    uint32_t fp_miss = 0;
    size_t frames[64];
    size_t nframes = 0;
    std::vector<size_t> deep;

    static constexpr char kSpaces[16] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
    static constexpr char kNlSp[16]   = {'\n', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
    static constexpr char kCmNlSp[16] = {',', '\n', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};

    auto put_nl = [&](size_t n) HYPERJSON_LAMBDA_INLINE {
        if (HYPERJSON_LIKELY(n <= 15)) {
            std::memcpy(p, kNlSp, 16);
            p += 1 + n;
        } else {
            *p++ = '\n';
            char* q = p;
            p += n;
            do { std::memcpy(q, kSpaces, 16); q += 16; } while (q < p);
        }
    };
    auto put_comma_nl = [&](size_t n) HYPERJSON_LAMBDA_INLINE {
        if (HYPERJSON_LIKELY(n <= 14)) {
            std::memcpy(p, kCmNlSp, 16);
            p += 2 + n;
        } else {
            p[0] = ','; p[1] = '\n'; p += 2;
            char* q = p;
            p += n;
            do { std::memcpy(q, kSpaces, 16); q += 16; } while (q < p);
        }
    };
    auto put_decoded = [&](size_t i, uint8_t tg) HYPERJSON_LAMBDA_INLINE -> size_t {
        const std::string_view sv = d.string_at(i);
        p = write_string(sv.data(), sv.size(), p, opt);
        return i + (wide_tag(tg) ? 2 : 1);
    };

    *p++ = obj ? '{' : '[';
    if (HYPERJSON_UNLIKELY(j >= end)) {
        *p++ = obj ? '}' : ']';
        if (opt.newline_at_end) *p++ = '\n';
        out.n = static_cast<size_t>(p - out.p);
        return true;
    }
    put_nl(ind);

    for (;;) {
        if (obj) {
            const uint64_t kw = ld(j);
            if (HYPERJSON_LIKELY(tag_of(kw) == T_STR)) {
                const char* const kp = base + (kw & kOffMask);
                const size_t kn = static_cast<size_t>((kw >> 36) & 0xFFFFF);
                p = copy_bytes(p, kp - 1, kn + 2);
                ++j;
            } else {
                j = put_decoded(j, tag_of(kw));
            }
            p[0] = ':'; p[1] = ' '; p += 2;
        }
        w = ld(j);
        switch (tag_of(w)) {
            case T_STR: {
                const char* const sp = base + (w & kOffMask);
                const size_t sn = static_cast<size_t>((w >> 36) & 0xFFFFF);
                p = copy_bytes(p, sp - 1, sn + 2);
                ++j;
                break;
            }
            case T_INT:
            case T_INT64:
            case T_UINT64: {
                uint64_t u;
                if (HYPERJSON_LIKELY(tag_of(w) == T_INT)) {
                    const int64_t v = static_cast<int64_t>(w << 8) >> 8;
                    if (v < 0) { *p++ = '-'; u = static_cast<uint64_t>(-v); }
                    else u = static_cast<uint64_t>(v);
                    ++j;
                } else if (tag_of(w) == T_INT64) {
                    const int64_t v = static_cast<int64_t>(t[j + 1]);
                    if (v < 0) { *p++ = '-'; u = 0ULL - static_cast<uint64_t>(v); }
                    else u = static_cast<uint64_t>(v);
                    j += 2;
                } else {
                    u = t[j + 1];
                    j += 2;
                }
                p = write_u64(u, p);
                break;
            }
            case T_NULL: case T_FALSE: case T_TRUE: {
                static constexpr char kLit[3][8] = {{'n', 'u', 'l', 'l'}, {'f', 'a', 'l', 's', 'e'}, {'t', 'r', 'u', 'e'}};
                static constexpr uint8_t kLen[3] = {4, 5, 4};
                std::memcpy(p, kLit[tag_of(w)], 8);
                p += kLen[tag_of(w)];
                ++j;
                break;
            }
            case T_DOUBLE: {
                double v;
                std::memcpy(&v, &t[j + 1], 8);
                if (HYPERJSON_UNLIKELY(!std::isfinite(v))) return false;
                const DoubleRes dr = write_double_adaptive(v, p, fp_miss);
                p = dr.end;
                fp_miss = dr.fp_miss;
                j += 2;
                break;
            }
            case T_OBJ: case T_ARR: {
                const size_t cend = static_cast<size_t>(w & kPayloadMask);
                if (cend == j + 1) {
                    p[0] = tag_of(w) == T_OBJ ? '{' : '[';
                    p[1] = tag_of(w) == T_OBJ ? '}' : ']';
                    p += 2;
                    j = cend + 1;
                    break;
                }
                const size_t f = end << 1 | static_cast<size_t>(obj);
                if (HYPERJSON_LIKELY(nframes < 64)) frames[nframes] = f; else deep.push_back(f);
                ++nframes;
                end = cend;
                obj = tag_of(w) == T_OBJ;
                ind += step;
                *p++ = obj ? '{' : '[';
                put_nl(ind);
                ++j;
                continue;
            }
            default:
                j = put_decoded(j, tag_of(w));
                break;
        }
        if (HYPERJSON_LIKELY(j < end)) {
            put_comma_nl(ind);
            continue;
        }
        for (;;) {
            ind -= step;
            put_nl(ind);
            *p++ = obj ? '}' : ']';
            if (nframes == 0) {
                if (opt.newline_at_end) *p++ = '\n';
                out.n = static_cast<size_t>(p - out.p);
                return true;
            }
            j = end + 1;
            --nframes;
            size_t f;
            if (HYPERJSON_LIKELY(nframes < 64)) f = frames[nframes]; else { f = deep.back(); deep.pop_back(); }
            end = f >> 1;
            obj = (f & 1) != 0;
            if (j < end) {
                put_comma_nl(ind);
                break;
            }
        }
    }
}

// Walks the tape once. The write cursor and the cursor of the container being written live
// in locals (a char store aliases everything in memory, so a cursor kept in a struct would be
// reloaded after every byte); only descending into a child saves state on a stack.
// Checked = false: the caller sized the buffer for the worst case (see kCompactBound), so no
// element checks for room.
template <bool Pretty, bool Checked>
inline Error serialize_tape(const Document& d, size_t root, const WriteOptions& opt, OutBuf& out) {
    const uint64_t* const t = d.tape_;
    auto ld = [&](size_t k) HYPERJSON_LAMBDA_INLINE { return Document::ld(t + k); };  // string words may be rewritten by a lazy decode
    const char* const base = d.base_;
    const size_t indent = opt.indent;
    const bool plain = !opt.escape_slash && !opt.escape_unicode;  // input text needs no escaping check
    const bool shortest = !(opt.original_numbers && base != nullptr);  // doubles printed, not copied
    const size_t mult = opt.escape_unicode ? 12 : 6;
    Error status = Error::Ok;

    // The open containers, innermost last: each parent's end index and whether it is an object,
    // as end << 1 | object (so closing a child reads no tape word). After a child the parent is
    // never at its first element. The first 64 levels live in a local array, with no allocation
    // per write; deeper documents continue on the heap.
    size_t frames[64];
    size_t nframes = 0;
    std::vector<size_t> deep;
    auto push_frame = [&](size_t f) HYPERJSON_LAMBDA_INLINE {
        if (HYPERJSON_LIKELY(nframes < 64)) frames[nframes] = f; else deep.push_back(f);
        ++nframes;
    };
    auto pop_frame = [&]() HYPERJSON_LAMBDA_INLINE -> size_t {
        --nframes;
        if (HYPERJSON_LIKELY(nframes < 64)) return frames[nframes];
        const size_t f = deep.back();
        deep.pop_back();
        return f;
    };
    size_t depth = 0;

    char* p = out.p + out.n;
    char* limit = out.p + out.cap - 64;
    // Room for `need` more bytes at p (the buffer keeps 64 bytes of slack for wide stores).
    auto ensure = [&](size_t need) HYPERJSON_LAMBDA_INLINE -> bool {
        if constexpr (!Checked) { (void)need; return true; }
        if (HYPERJSON_LIKELY(p + need <= limit)) return true;
        out.n = static_cast<size_t>(p - out.p);
        const bool ok = out.grow(need);
        p = out.p + out.n;
        limit = out.p + out.cap - 64;
        return ok;
    };
    // Writes the string at tape index i; returns the index after it. (Decoded text may need escaping.)
    auto put_string_w = [&](size_t i, uint64_t w) HYPERJSON_LAMBDA_INLINE -> size_t {   // w = the tape word at i, already loaded
        const uint8_t tg = tag_of(w);
        if (HYPERJSON_LIKELY(tg == T_STR && plain)) {
            *p++ = '"';
            p = copy_bytes(p, base + (w & kOffMask), static_cast<size_t>((w >> 36) & 0xFFFFF));
            *p++ = '"';
            return i + 1;
        }
        const std::string_view sv = d.string_at(i);
        if (!ensure(sv.size() * mult + 8)) return i + 2;
        p = write_string(sv.data(), sv.size(), p, opt);
        return i + (wide_tag(tg) ? 2 : 1);
    };
    auto put_string = [&](size_t i) HYPERJSON_LAMBDA_INLINE -> size_t { return put_string_w(i, ld(i)); };
    // Worst-case bytes for the string at tape index i.
    auto string_bound = [&](size_t i) HYPERJSON_LAMBDA_INLINE -> size_t {
        const uint64_t w = ld(i);
        const uint8_t tg = tag_of(w);
        const size_t len = (tg == T_STR || tg == T_STRD) ? static_cast<size_t>((w >> 36) & 0xFFFFF) : static_cast<size_t>(t[i + 1]);
        return (tg == T_STR && plain ? len : len * mult) + 8;
    };
    auto put_scalar = [&](size_t i) HYPERJSON_LAMBDA_INLINE -> size_t {
        const uint64_t w = t[i];
        switch (tag_of(w)) {
            case T_INT: p = write_i64(static_cast<int64_t>(w << 8) >> 8, p); return i + 1;
            case T_NULL: std::memcpy(p, "null", 4); p += 4; return i + 1;
            case T_TRUE: std::memcpy(p, "true", 4); p += 4; return i + 1;
            case T_FALSE: std::memcpy(p, "false", 5); p += 5; return i + 1;
            case T_INT64: p = write_i64(static_cast<int64_t>(t[i + 1]), p); return i + 2;
            case T_UINT64: p = write_u64(t[i + 1], p); return i + 2;
            default: {  // T_DOUBLE
                double v;
                std::memcpy(&v, &t[i + 1], 8);
                if (opt.original_numbers && base != nullptr) {  // copy the number's text from the input
                    const char* src = base + (w & kOffMask);
                    p = copy_bytes(p, src, number_length(src));
                } else if (HYPERJSON_UNLIKELY(!std::isfinite(v))) {
                    if (opt.allow_nan_inf) {
                        const char* w = std::isnan(v) ? "NaN" : v > 0 ? "Infinity" : "-Infinity";
                        const size_t k = std::strlen(w);
                        std::memcpy(p, w, k);
                        p += k;
                    } else if (opt.nan_inf_as_null) { std::memcpy(p, "null", 4); p += 4; }
                    else if (status == Error::Ok) status = Error::NumberOverflow;
                } else {
                    p = write_double(v, p);
                }
                return i + 2;
            }
        }
    };
    // A newline and the indent, in 16-byte stores of spaces rather than a memset call of a few
    // bytes per line. The last store may pass the indent by up to 15 bytes: every caller has made
    // room for the indent with ensure(), which keeps 64 bytes of slack beyond it.
    auto put_newline = [&](size_t dep) HYPERJSON_LAMBDA_INLINE {
        if (!Pretty) return;
        static constexpr char kSpaces[16] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
        *p++ = '\n';
        char* q = p;
        p += dep * indent;
        do { std::memcpy(q, kSpaces, 16); q += 16; } while (q < p);
    };

    const uint8_t rt = tag_of(ld(root));
    if (rt != T_OBJ && rt != T_ARR) {
        if (!ensure(80 + (rt >= T_STR && rt <= T_STRDL ? string_bound(root) : 0))) return Error::OutOfMemory;
        if (rt >= T_STR && rt <= T_STRP) put_string(root); else put_scalar(root);
    } else {
        // current container
        size_t j = root + 1, end = static_cast<size_t>(t[root] & kPayloadMask);
        bool obj = rt == T_OBJ, first = true;
        if (!ensure(8)) return Error::OutOfMemory;
        *p++ = obj ? '{' : '[';
        ++depth;
        for (;;) {
            if (j >= end) {  // the container's end word
                if (!ensure(16 + depth * indent)) return Error::OutOfMemory;
                --depth;
                if (Pretty && !first) put_newline(depth);
                *p++ = obj ? '}' : ']';
                if (nframes == 0) break;
                j = end + 1;
                const size_t f = pop_frame();
                end = f >> 1;
                obj = (f & 1) != 0;
                first = false;
                continue;
            }
            // one element: [separator] [key ':'] value, with room for the worst case up front
            const uint64_t kw = obj ? ld(j) : 0;
            const size_t vi = obj ? j + (wide_tag(tag_of(kw)) ? 2 : 1) : j;
            const uint64_t vw = ld(vi);
            const uint8_t vt = tag_of(vw);
            if constexpr (Checked) {
                size_t need = 16 + (Pretty ? (depth + 1) * indent : 0);
                if (obj) need += string_bound(j);
                if (vt >= T_STR && vt <= T_STRP) need += string_bound(vi); else need += 64;
                if (HYPERJSON_UNLIKELY(!ensure(need))) return Error::OutOfMemory;
            }
            if (!first) *p++ = ',';
            first = false;
            if (Pretty) put_newline(depth);
            if (obj) {
                if constexpr (!Pretty) {
                    // In compact input the key's text, both quotes and the colon are contiguous: one copy of them all.
                    const char* const kp = base + (kw & kOffMask);
                    const size_t kn = static_cast<size_t>((kw >> 36) & 0xFFFFF);
                    if (HYPERJSON_LIKELY(plain && tag_of(kw) == T_STR && kn <= 13 && kp[kn + 1] == ':')) {
                        p = copy_bytes(p, kp - 1, kn + 3);
                        goto key_done;
                    }
                }
                put_string_w(j, kw);
                *p++ = ':';
                if (Pretty) *p++ = ' ';
            }
          key_done:;
            // One dispatch on the value's tag, with the word already loaded (the common kinds
            // are written right here instead of through put_scalar's second switch).
            switch (vt) {
                case T_INT: p = write_i64(static_cast<int64_t>(vw << 8) >> 8, p); j = vi + 1; continue;
                case T_NULL: case T_FALSE: case T_TRUE: {   // one case for the three: which of them it is selects data, not a branch (a random true/false would mispredict)
                    static constexpr char kLit[3][8] = {{'n', 'u', 'l', 'l'}, {'f', 'a', 'l', 's', 'e'}, {'t', 'r', 'u', 'e'}};
                    static constexpr uint8_t kLen[3] = {4, 5, 4};
                    std::memcpy(p, kLit[vt], 8);
                    p += kLen[vt];
                    j = vi + 1;
                    continue;
                }
                case T_STR:
                    if (HYPERJSON_LIKELY(plain)) {
                        *p++ = '"';
                        p = copy_bytes(p, base + (vw & kOffMask), static_cast<size_t>((vw >> 36) & 0xFFFFF));
                        *p++ = '"';
                        j = vi + 1;
                        continue;
                    }
                    j = put_string(vi);
                    continue;
                case T_STRD: case T_STRL: case T_STRDL: case T_STRE: case T_STRP:
                    j = put_string(vi);
                    continue;
                case T_DOUBLE: {
                    double v;
                    std::memcpy(&v, &t[vi + 1], 8);
                    if (HYPERJSON_LIKELY(shortest && std::isfinite(v))) {
                        p = write_double(v, p);
                        j = vi + 2;
                        continue;
                    }
                    j = put_scalar(vi);
                    continue;
                }
                case T_OBJ: case T_ARR: {
                    const size_t cend = static_cast<size_t>(vw & kPayloadMask);
                    if (cend == vi + 1) {  // empty: no frame
                        p[0] = vt == T_OBJ ? '{' : '[';
                        p[1] = vt == T_OBJ ? '}' : ']';
                        p += 2;
                        j = cend + 1;
                        continue;
                    }
                    push_frame(end << 1 | static_cast<size_t>(obj));
                    *p++ = vt == T_OBJ ? '{' : '[';
                    end = cend;
                    j = vi + 1;
                    obj = vt == T_OBJ;
                    first = true;
                    ++depth;
                    continue;
                }
                default:
                    j = put_scalar(vi);
                    continue;
            }
        }
    }
    if (opt.newline_at_end) { if (!ensure(2)) return Error::OutOfMemory; *p++ = '\n'; }
    out.n = static_cast<size_t>(p - out.p);
    return out.oom ? Error::OutOfMemory : status;
}
}  // namespace detail

namespace detail {
// Compact output never exceeds 6 bytes per input byte: a string byte grows at most to a 6-byte
// \\u escape, a number at most from "1e20" (4 bytes) to "100000000000000000000.0" (23), and
// every bracket, quote, colon and comma of the output has its own byte in the input. So for
// inputs up to 32 MB the buffer is sized once and the writer checks nothing per element
// (untouched pages of the allocation are never faulted in).
constexpr size_t kCompactBound = 6;
inline Error write_value(const Document& d, size_t i, const WriteOptions& opt, OutBuf& out) {
    const size_t len = d.input_len_;
    if (!opt.indent && len <= (size_t(32) << 20)) {
        if (!out.room(kCompactBound * len + 64)) return Error::OutOfMemory;
        const uint8_t tg = tag_of(Document::ld(d.tape_ + i));
        if ((tg == T_OBJ || tg == T_ARR) && !opt.escape_slash && !opt.escape_unicode && !(opt.original_numbers && d.base_ != nullptr) &&
            write_compact(d, i, opt, out))
            return Error::Ok;
        return serialize_tape<false, false>(d, i, opt, out);
    }
    if (opt.indent && len <= (size_t(32) << 20) && opt.indent <= 64) {
        // Pretty output adds to the compact text at most one newline, its indent (depth_ levels
        // at most) and the space after a key per tape word; when that bound is modest the buffer
        // is sized once here too and nothing is checked per element.
        const size_t bound = kCompactBound * len + d.tape_n_ * (2 + opt.indent * d.depth_) + 64;
        if (bound <= 32 * len + 4096) {
            if (!out.room(bound)) return Error::OutOfMemory;
            const uint8_t tg = tag_of(Document::ld(d.tape_ + i));
            if ((tg == T_OBJ || tg == T_ARR) && !opt.escape_slash && !opt.escape_unicode && !(opt.original_numbers && d.base_ != nullptr) &&
                write_pretty(d, i, opt, out))
                return Error::Ok;
            return serialize_tape<true, false>(d, i, opt, out);
        }
    }
    out.room(len + (opt.indent ? len : 0) + 64);
    return opt.indent ? serialize_tape<true>(d, i, opt, out) : serialize_tape<false>(d, i, opt, out);
}
}  // namespace detail

inline Error Value::write_to(std::string& result, const WriteOptions& opt) const {
    if (!valid()) return Error::TypeMismatch;
    detail::OutBuf out;
    const Error e = detail::write_value(*doc_, i_, opt, out);
    if (e != Error::Ok) return e;
    result.assign(out.p, out.n);
    return Error::Ok;
}

inline char* Value::write(size_t* len, const WriteOptions& opt, Error* err) const {
    if (len) *len = 0;
    if (!valid()) { if (err) *err = Error::TypeMismatch; return nullptr; }
    detail::OutBuf out;
    const Error e = detail::write_value(*doc_, i_, opt, out);
    if (err) *err = e;
    if (e != Error::Ok) return nullptr;
    char* p = out.p;
    p[out.n] = '\0';                // the buffer always has slack
    if (len) *len = out.n;
    out.p = nullptr;                  // the caller owns it now
    return p;
}

inline std::string Value::to_string(const WriteOptions& opt) const {
    std::string s;
    if (write_to(s, opt) != Error::Ok) s.clear();
    return s;
}

// Through a Writer: for mixing a tree into hand-written output.
inline Error Value::write(Writer& w) const {
    if (!valid()) return Error::TypeMismatch;
    const Document& d = *doc_;
    struct Frame { bool object, key_next; };
    std::vector<Frame> st;
    size_t i = i_;
    const size_t stop = d.next(i_);
    auto after_value = [&] { if (!st.empty() && st.back().object) st.back().key_next = true; };
    while (i < stop) {
        const uint64_t word = d.word(i);
        const uint8_t t = detail::tag_of(word);
        if (!st.empty() && st.back().object && st.back().key_next && t != detail::T_OBJ_END) {  // a key
            w.key(d.string_at(i));
            st.back().key_next = false;
            i += detail::wide_tag(t) ? 2 : 1;
            continue;
        }
        switch (t) {
            case detail::T_NULL: w.null(); after_value(); ++i; break;
            case detail::T_FALSE: w.boolean(false); after_value(); ++i; break;
            case detail::T_TRUE: w.boolean(true); after_value(); ++i; break;
            case detail::T_INT: w.int64(static_cast<int64_t>(word << 8) >> 8); after_value(); ++i; break;
            case detail::T_INT64: w.int64(static_cast<int64_t>(d.word(i + 1))); after_value(); i += 2; break;
            case detail::T_UINT64: w.uint64(d.word(i + 1)); after_value(); i += 2; break;
            case detail::T_DOUBLE: { double v; const uint64_t b = d.word(i + 1); std::memcpy(&v, &b, 8); w.real(v); after_value(); i += 2; break; }
            case detail::T_STR: case detail::T_STRD: w.string(d.string_at(i)); after_value(); ++i; break;
            case detail::T_STRL: case detail::T_STRDL: case detail::T_STRE: case detail::T_STRP: w.string(d.string_at(i)); after_value(); i += 2; break;
            case detail::T_ARR: w.begin_array(); st.push_back({false, false}); ++i; break;
            case detail::T_OBJ: w.begin_object(); st.push_back({true, true}); ++i; break;
            case detail::T_ARR_END: w.end_array(); st.pop_back(); after_value(); ++i; break;
            case detail::T_OBJ_END: w.end_object(); st.pop_back(); after_value(); ++i; break;
            default: ++i; break;
        }
    }
    return w.status();
}

}  // namespace hyperjson
