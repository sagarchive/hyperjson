#pragma once
/**
 * hyperjson_stream.hpp — documents that arrive in pieces or in bulk.
 *
 *   parse_ndjson_parallel   one buffer of newline-delimited documents, parsed on all cores
 *   PushParser              a document (or a stream of them) fed in chunks of any size
 *
 * Both deliver the same events as parse_sax / parse_sax_many (same visitor interface, typed
 * numbers and escape flags included); the tests compare the event streams.
 */
#include "hyperjson.hpp"
#include "hyperjson_parallel.hpp"
#include "hyperjson_write.hpp"

namespace hyperjson {

// ---------------------------------------------------------------------------------------
// NDJSON on all cores
// ---------------------------------------------------------------------------------------
// text holds documents separated by newlines (JSON Lines). It is cut at newlines into chunks,
// each parsed with parse_sax_many on its own thread into its own visitor, make(chunk_index),
// and the visitors come back in input order. A newline never occurs inside a valid JSON
// string, so the cuts only fall between tokens: if every chunk parses, the whole input is a
// valid sequence of documents. If any chunk fails (a document that itself spans lines, or a
// real error), the whole text is parsed again on one thread into a single visitor, so the
// result and the error are exactly those of parse_sax_many.
template <class V, class Make>
Error parse_ndjson_parallel(ThreadPool& pool, std::string_view text, Make&& make, std::vector<V>& visitors,
                            const Options& opt = {}, size_t min_chunk = 1u << 20) {
    visitors.clear();
    const size_t n = text.size();
    size_t chunks = std::min<size_t>(n / std::max<size_t>(min_chunk, 64), static_cast<size_t>(pool.size()) * 4);
    std::vector<size_t> cut{0};
    if (chunks >= 2) {
        for (size_t i = 1; i < chunks; ++i) {
            size_t at = std::max(cut.back(), n / chunks * i);
            const void* nl = at < n ? std::memchr(text.data() + at, '\n', n - at) : nullptr;
            if (!nl) break;
            at = static_cast<size_t>(static_cast<const char*>(nl) - text.data()) + 1;
            if (at > cut.back() && at < n) cut.push_back(at);
        }
    }
    cut.push_back(n);
    const size_t parts = cut.size() - 1;
    if (parts >= 2) {
        visitors.reserve(parts);
        for (size_t i = 0; i < parts; ++i) visitors.push_back(make(i));
        std::vector<Error> errs(parts, Error::Ok);
        pool.run(parts, [&](size_t i) {
            errs[i] = parse_sax_many(text.substr(cut[i], cut[i + 1] - cut[i]), visitors[i], opt);
        });
        bool ok = true;
        for (Error e : errs) ok = ok && e == Error::Ok;
        if (ok) return Error::Ok;
        visitors.clear();
    }
    visitors.push_back(make(0));
    return parse_sax_many(text, visitors[0], opt);
}

// ---------------------------------------------------------------------------------------
// PushParser
// ---------------------------------------------------------------------------------------
// A byte-at-a-time automaton that keeps its whole state between calls, so a document can be
// handed over in pieces cut anywhere (also inside a string, a number or an escape). Strings
// and keys that lie within one piece are passed to the visitor as views into it; a token cut
// by a piece boundary is assembled in an internal buffer. All views are valid only during
// the visitor call. With `stream` set, any number of documents may follow one another.
//
//   PushParser<MyVisitor> p(visitor);
//   while (read(chunk)) if (Error e = p.feed(chunk); e != Error::Ok) break;
//   Error done = p.finish();
//
// The grammar and the checks are those of parse_sax (RFC 8259, UTF-8, escapes, surrogate
// pairs, nesting limit). After an error every call returns it again; offset() says where.
template <class V>
class PushParser {
public:
    explicit PushParser(V& vis, const Options& opt = {}, bool stream = false) : vis_(vis), opt_(opt), stack_(opt.max_depth), stream_(stream) {}

    Error feed(std::string_view chunk) {
        if (failed_ != Error::Ok) return failed_;
        const char* p = chunk.data();
        const char* const end = p + chunk.size();
        base_ = offset_;
        chunk_begin_ = p;
        if (tok_ == Tok::String) seg_ = p;  // a string cut by the previous piece continues from the start of this one
        while (p < end) {
            switch (tok_) {
                case Tok::None: p = run_none(p, end); break;
                case Tok::String: p = run_string(p, end); break;
                case Tok::Number: p = run_number(p, end); break;
                case Tok::Literal: p = run_literal(p, end); break;
            }
            if (failed_ != Error::Ok) return failed_;
        }
        offset_ = base_ + chunk.size();
        // a string cut by the end of the piece: keep what it has so far (the piece may not outlive this call)
        if (tok_ == Tok::String) { tok_buf_.append(seg_, static_cast<size_t>(end - seg_)); seg_ = nullptr; }
        return Error::Ok;
    }

    // The input is over. Ok if it held a complete document (a stream: complete documents only).
    Error finish() {
        if (failed_ != Error::Ok) return failed_;
        if (tok_ == Tok::String) return fail(Error::UnclosedString);
        if (tok_ == Tok::Literal) return fail(Error::UnexpectedEnd);
        if (utf8_need_) return fail(Error::InvalidUtf8);
        if (tok_ == Tok::Number) { if (!finish_number()) return failed_; }
        if (gram_ == Gram::Done) return Error::Ok;
        if (!stack_.empty()) return fail(Error::UnexpectedEnd);
        if (stream_ && !doc_started_) return Error::Ok;  // nothing, or only whitespace
        return fail(doc_started_ ? Error::UnexpectedEnd : Error::InvalidSyntax);
    }

    // Byte offset (from the first byte ever fed) of the byte that caused the error.
    size_t offset() const noexcept { return err_offset_; }
    // A complete document has been seen (a non-stream parser accepts only whitespace after it).
    bool document_complete() const noexcept { return gram_ == Gram::Done; }

private:
    enum class Gram : uint8_t { Value, ValueOrClose, KeyOrClose, Key, Colon, CommaOrClose, Done };
    enum class Tok : uint8_t { None, String, Number, Literal };
    // inside a string: escapes
    enum class Esc : uint8_t { Plain, Backslash, U1, U2, U3, U4, SurBackslash, SurU, S1, S2, S3, S4 };

    static constexpr bool kTyped = detail::TypedNumbers<V>;
    static constexpr bool kFlags = detail::StringFlags<V>;

    Error fail(Error e, size_t at_offset = SIZE_MAX) {
        failed_ = e;
        err_offset_ = at_offset == SIZE_MAX ? offset_ : at_offset;
        return e;
    }
    size_t here(const char* p) const noexcept { return base_ + static_cast<size_t>(p - chunk_begin_); }

    void after_value() {
        if (stack_.empty()) {
            gram_ = Gram::Done;
            if constexpr (detail::DocumentHooks<V>) { if (stream_) vis_.on_document_end(); }
        } else {
            gram_ = Gram::CommaOrClose;
        }
    }

    void doc_begin() {
        doc_started_ = true;
        if constexpr (detail::DocumentHooks<V>) { if (stream_) vis_.on_document_begin(); }
    }

    // Outside any token: whitespace, structure, and the start of strings, numbers and literals.
    const char* run_none(const char* p, const char* end) {
        while (p < end) {
            const char c = *p;
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') { ++p; continue; }
            switch (gram_) {
                case Gram::Done:
                    if (!stream_) { fail(Error::InvalidSyntax, here(p)); return end; }
                    gram_ = Gram::Value;
                    [[fallthrough]];
                case Gram::Value:
                case Gram::ValueOrClose:
                    if (c == ']' && gram_ == Gram::ValueOrClose) {
                        stack_.pop();
                        vis_.on_array_end();
                        after_value();
                        ++p;
                        continue;
                    }
                    if (stack_.empty()) doc_begin();  // the first token of a document
                    if (c == '{') {
                        if (!stack_.push(true)) { fail(Error::NestingTooDeep, here(p)); return end; }
                        vis_.on_object_begin();
                        gram_ = Gram::KeyOrClose;
                    } else if (c == '[') {
                        if (!stack_.push(false)) { fail(Error::NestingTooDeep, here(p)); return end; }
                        vis_.on_array_begin();
                        gram_ = Gram::ValueOrClose;
                    } else if (c == '"') {
                        begin_string(p + 1, false);
                        return p + 1;
                    } else if (c == 't' || c == 'f' || c == 'n') {
                        lit_ = c == 't' ? "true" : c == 'f' ? "false" : "null";
                        lit_len_ = c == 'f' ? 5 : 4;
                        lit_pos_ = 1;
                        tok_ = Tok::Literal;
                        return p + 1;
                    } else if (c == '-' || (c >= '0' && c <= '9')) {
                        tok_buf_.assign(1, c);
                        tok_ = Tok::Number;
                        return p + 1;
                    } else {
                        fail(Error::InvalidSyntax, here(p));
                        return end;
                    }
                    ++p;
                    continue;
                case Gram::KeyOrClose:
                    if (c == '}') { stack_.pop(); vis_.on_object_end(); after_value(); ++p; continue; }
                    [[fallthrough]];
                case Gram::Key:
                    if (c != '"') { fail(Error::InvalidSyntax, here(p)); return end; }
                    begin_string(p + 1, true);
                    return p + 1;
                case Gram::Colon:
                    if (c != ':') { fail(Error::InvalidSyntax, here(p)); return end; }
                    gram_ = Gram::Value;
                    ++p;
                    continue;
                case Gram::CommaOrClose:
                    if (c == ',') { gram_ = stack_.top_is_object() ? Gram::Key : Gram::Value; ++p; continue; }
                    if (c == (stack_.top_is_object() ? '}' : ']')) {
                        stack_.pop();
                        if (c == '}') vis_.on_object_end(); else vis_.on_array_end();
                        after_value();
                        ++p;
                        continue;
                    }
                    fail(Error::InvalidSyntax, here(p));
                    return end;
            }
        }
        return p;
    }

    void begin_string(const char* body_start, bool is_key) {
        tok_ = Tok::String;
        str_key_ = is_key;
        esc_ = Esc::Plain;
        str_escaped_ = false;
        tok_buf_.clear();
        seg_ = body_start;
        utf8_need_ = 0;
    }

    // Inside a string: bytes up to the closing quote, checking escapes, control characters and UTF-8.
    const char* run_string(const char* p, const char* end) {
        while (p < end) {
            if (esc_ == Esc::Plain && utf8_need_ == 0) {
                // skip a run of ordinary ASCII quickly
                const size_t k = detail::clean_prefix<false, true>(reinterpret_cast<const uint8_t*>(p), static_cast<size_t>(end - p));
                p += k;
                if (p >= end) break;
            }
            const uint8_t c = static_cast<uint8_t>(*p);
            if (utf8_need_) {
                if (c < utf8_lo_ || c > utf8_hi_) { fail(Error::InvalidUtf8, here(p)); return end; }
                --utf8_need_;
                utf8_lo_ = 0x80; utf8_hi_ = 0xBF;
                ++p;
                continue;
            }
            switch (esc_) {
                case Esc::Plain:
                    if (c == '"') { finish_string(p); return p + 1; }
                    if (c == '\\') { esc_ = Esc::Backslash; str_escaped_ = true; ++p; continue; }
                    if (c < 0x20) { fail(Error::UnescapedControlChar, here(p)); return end; }
                    if (c >= 0x80 && opt_.validate_utf8) {
                        if (c >= 0xC2 && c <= 0xDF) { utf8_need_ = 1; utf8_lo_ = 0x80; utf8_hi_ = 0xBF; }
                        else if (c == 0xE0) { utf8_need_ = 2; utf8_lo_ = 0xA0; utf8_hi_ = 0xBF; }
                        else if (c == 0xED) { utf8_need_ = 2; utf8_lo_ = 0x80; utf8_hi_ = 0x9F; }
                        else if (c >= 0xE1 && c <= 0xEF) { utf8_need_ = 2; utf8_lo_ = 0x80; utf8_hi_ = 0xBF; }
                        else if (c == 0xF0) { utf8_need_ = 3; utf8_lo_ = 0x90; utf8_hi_ = 0xBF; }
                        else if (c >= 0xF1 && c <= 0xF3) { utf8_need_ = 3; utf8_lo_ = 0x80; utf8_hi_ = 0xBF; }
                        else if (c == 0xF4) { utf8_need_ = 3; utf8_lo_ = 0x80; utf8_hi_ = 0x8F; }
                        else { fail(Error::InvalidUtf8, here(p)); return end; }
                    }
                    ++p;
                    continue;
                case Esc::Backslash:
                    if (c == 'u') { esc_ = Esc::U1; cp_ = 0; }
                    else if (c == '"' || c == '\\' || c == '/' || c == 'b' || c == 'f' || c == 'n' || c == 'r' || c == 't') esc_ = Esc::Plain;
                    else { fail(Error::InvalidSyntax, here(p)); return end; }
                    ++p;
                    continue;
                case Esc::U1: case Esc::U2: case Esc::U3: case Esc::U4: {
                    const int h = hex(c);
                    if (h < 0) { fail(Error::InvalidSyntax, here(p)); return end; }
                    cp_ = cp_ * 16 + static_cast<unsigned>(h);
                    if (esc_ == Esc::U4) {
                        if (cp_ >= 0xD800 && cp_ <= 0xDBFF) esc_ = Esc::SurBackslash;       // a low surrogate must follow
                        else if (cp_ >= 0xDC00 && cp_ <= 0xDFFF) { fail(Error::InvalidSyntax, here(p)); return end; }
                        else esc_ = Esc::Plain;
                    } else {
                        esc_ = static_cast<Esc>(static_cast<uint8_t>(esc_) + 1);
                    }
                    ++p;
                    continue;
                }
                case Esc::SurBackslash:
                    if (c != '\\') { fail(Error::InvalidSyntax, here(p)); return end; }
                    esc_ = Esc::SurU; ++p; continue;
                case Esc::SurU:
                    if (c != 'u') { fail(Error::InvalidSyntax, here(p)); return end; }
                    esc_ = Esc::S1; cp_ = 0; ++p; continue;
                case Esc::S1: case Esc::S2: case Esc::S3: case Esc::S4: {
                    const int h = hex(c);
                    if (h < 0) { fail(Error::InvalidSyntax, here(p)); return end; }
                    cp_ = cp_ * 16 + static_cast<unsigned>(h);
                    if (esc_ == Esc::S4) {
                        if (cp_ < 0xDC00 || cp_ > 0xDFFF) { fail(Error::InvalidSyntax, here(p)); return end; }
                        esc_ = Esc::Plain;
                    } else {
                        esc_ = static_cast<Esc>(static_cast<uint8_t>(esc_) + 1);
                    }
                    ++p;
                    continue;
                }
            }
        }
        return p;
    }

    static int hex(uint8_t c) noexcept { return detail::HEX.v[c]; }

    // p points at the closing quote; the body is tok_buf_ (earlier pieces) followed by [seg_, p).
    void finish_string(const char* p) {
        std::string_view body;
        if (tok_buf_.empty()) {
            body = std::string_view(seg_, static_cast<size_t>(p - seg_));
        } else {
            tok_buf_.append(seg_, static_cast<size_t>(p - seg_));
            body = tok_buf_;
        }
        tok_ = Tok::None;
        if (str_key_) {
            if constexpr (kFlags) vis_.on_key(body, str_escaped_); else vis_.on_key(body);
            gram_ = Gram::Colon;
        } else {
            if constexpr (kFlags) vis_.on_string(body, str_escaped_); else vis_.on_string(body);
            after_value();
        }
    }

    const char* run_literal(const char* p, const char* end) {
        while (p < end && lit_pos_ < lit_len_) {
            if (*p != lit_[lit_pos_]) { fail(Error::InvalidSyntax, here(p)); return end; }
            ++p;
            ++lit_pos_;
        }
        if (lit_pos_ == lit_len_) {
            tok_ = Tok::None;
            if (lit_[0] == 't') vis_.on_bool(true);
            else if (lit_[0] == 'f') vis_.on_bool(false);
            else vis_.on_null();
            after_value();
        }
        return p;
    }

    const char* run_number(const char* p, const char* end) {
        while (p < end) {
            const char c = *p;
            if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
                tok_buf_.push_back(c);
                ++p;
                continue;
            }
            if (!finish_number(here(p))) return end;
            return p;  // the byte after the number is handled as ordinary input
        }
        return p;
    }

    // The accumulated token is a complete number: parse it strictly and report it.
    bool finish_number(size_t at = SIZE_MAX) {
        tok_ = Tok::None;
        const size_t token_end = at == SIZE_MAX ? offset_ : at;
        std::string tmp = tok_buf_;
        tmp.append(64, ' ');  // the number parsers want a delimiter and some readable bytes after the token
        if constexpr (kTyped) {
            detail::Number n;
            const Error e = detail::parse_number(tmp.data(), n);
            if (e != Error::Ok) { fail(e == Error::TypeMismatch ? Error::InvalidSyntax : e, token_end - tok_buf_.size()); return false; }
            if (n.kind == detail::NumKind::Int64) vis_.on_int64(n.i, tmp.data());
            else if (n.kind == detail::NumKind::UInt64) vis_.on_uint64(n.u, tmp.data());
            else vis_.on_double(n.d, tmp.data());
        } else {
            double x;
            const Error e = detail::parse_double_fast(tmp.data(), x);
            if (e != Error::Ok) { fail(e == Error::TypeMismatch ? Error::InvalidSyntax : e, token_end - tok_buf_.size()); return false; }
            vis_.on_number(x, tmp.data());
        }
        after_value();
        return true;
    }

    V& vis_;
    Options opt_;
    detail::KindStack stack_;
    const bool stream_;
    Error failed_ = Error::Ok;
    size_t offset_ = 0, base_ = 0, err_offset_ = 0;
    const char* chunk_begin_ = nullptr;
    Gram gram_ = Gram::Value;
    Tok tok_ = Tok::None;
    bool doc_started_ = false;
    // string state
    bool str_key_ = false, str_escaped_ = false;
    Esc esc_ = Esc::Plain;
    unsigned cp_ = 0;
    unsigned utf8_need_ = 0;
    uint8_t utf8_lo_ = 0x80, utf8_hi_ = 0xBF;
    const char* seg_ = nullptr;
    std::string tok_buf_;
    // literal state
    const char* lit_ = nullptr;
    unsigned lit_len_ = 0, lit_pos_ = 0;
};

}  // namespace hyperjson
