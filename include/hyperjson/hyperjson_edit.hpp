#pragma once
/**
 * hyperjson_edit.hpp — change a JSON text without building a tree: locate the values to change
 * with the bitmask index, then copy everything else through unchanged.
 *
 *   Editor ed;
 *   ed.open(text);                          // validates the document, builds the index
 *   ed.replace("/user/name", "\"Ada\"");    // JSON Pointer; the new value is JSON text
 *   ed.remove("/tags/0");
 *   ed.set("/user/active", "true");         // replaces a member or element, or adds a member / appends with "-"
 *   ed.apply(out);                          // out = the edited text
 *
 * Everything outside the edited values is byte for byte the input (whitespace, number
 * spelling, escapes), and the cost is one pass to index plus memcpy of the untouched text.
 * Keys are matched as written in the text (escape sequences in a key are not decoded).
 */
#include "hyperjson_dom.hpp"

namespace hyperjson {

class Editor {
public:
    // Copies json and indexes it, after validating it against RFC 8259 unless validate_input
    // is false. Without the full validation the index pass still checks strings, control
    // characters and UTF-8, and every edit checks the grammar along its own path, but a
    // malformed value elsewhere goes unnoticed: use it for documents you produced yourself.
    Error open(std::string_view json, bool validate_input = true) {
        edits_.clear();
        buf_.assign(json.data(), json.size());
        ready_ = false;
        const Error e = validate_input ? detail::validate_and_scan(parser_, buf_) : parser_.scan(buf_);
        if (e != Error::Ok) return e;
        ready_ = true;
        return Error::Ok;
    }

    // Replaces the value at pointer with a JSON value (text). KeyNotFound if it does not exist.
    Error replace(std::string_view pointer, std::string_view value_json) {
        Loc l;
        if (Error e = prepare(pointer, value_json, l); e != Error::Ok) return e;
        if (!l.found) return Error::KeyNotFound;
        edits_.push_back({l.begin, l.end, std::string(value_json)});
        return Error::Ok;
    }

    // Removes the member or element at pointer, and the comma that separated it.
    Error remove(std::string_view pointer) {
        Loc l;
        if (Error e = prepare(pointer, {}, l); e != Error::Ok) return e;
        if (!l.found) return Error::KeyNotFound;
        if (l.parent == Parent::None) return Error::PatchFailed;  // the root cannot be removed
        size_t b = l.parent == Parent::Object ? l.member_begin : l.begin;
        size_t e = l.end;
        const char* d = buf_.data();
        size_t after = skip_ws(e);
        if (after < buf_.size() && d[after] == ',') {          // there is a next sibling: take the comma and the space after it
            e = skip_ws(after + 1);
        } else {                                                // the last one: take the comma before it
            size_t before = b;
            while (before > 0 && is_ws(d[before - 1])) --before;
            if (before > 0 && d[before - 1] == ',') b = before - 1;
        }
        edits_.push_back({b, e, {}});
        return Error::Ok;
    }

    // Replaces the member or element at pointer, or adds it: a missing last token of an object
    // appends a member; "-" as the last token of an array appends an element.
    Error set(std::string_view pointer, std::string_view value_json) {
        Loc l;
        if (Error e = prepare(pointer, value_json, l); e != Error::Ok) return e;
        if (l.found) { edits_.push_back({l.begin, l.end, std::string(value_json)}); return Error::Ok; }
        if (l.parent == Parent::Object || l.parent == Parent::ArrayEnd) {
            std::string text;
            const bool empty = l.container_empty;
            if (!empty) text += ',';
            if (l.parent == Parent::Object) { text += '"'; text += escape_key(l.missing_key); text += "\":"; }
            text.append(value_json);
            edits_.push_back({l.insert_at, l.insert_at, std::move(text)});
            return Error::Ok;
        }
        return Error::KeyNotFound;
    }

    size_t edit_count() const noexcept { return edits_.size(); }
    void discard() { edits_.clear(); }

    // Writes the edited text and clears the edit list. Edits must not overlap (PatchFailed
    // otherwise). The Editor keeps the original document: call open(out) to edit the result.
    // verify_output re-validates the result; every replacement value was already validated and the
    // splice points come from the validated input, so it only guards against a bug.
    Error apply(std::string& out, bool verify_output = true) {
        if (!ready_) return Error::UnexpectedEnd;
        std::stable_sort(edits_.begin(), edits_.end(), [](const Splice& a, const Splice& b) { return a.begin < b.begin; });
        for (size_t k = 1; k < edits_.size(); ++k) {
            if (edits_[k].begin < edits_[k - 1].end) return Error::PatchFailed;
        }
        std::string result;
        size_t total = buf_.size();
        for (const Splice& s : edits_) total += s.text.size();
        result.reserve(total + (verify_output ? detail::kOverread : 0));
        size_t pos = 0;
        for (const Splice& s : edits_) {
            result.append(buf_.data() + pos, s.begin - pos);
            result += s.text;
            pos = s.end;
        }
        result.append(buf_.data() + pos, buf_.size() - pos);
        edits_.clear();
        if (verify_output) {
            const size_t n = result.size();
            // the same padding PaddedBuffer gives: one space, then zeros. Spaces all the way would let a scan over trailing
            // whitespace (a scalar root such as "x" followed by blanks) run off the end of the buffer.
            result.append(1, ' ');
            result.append(detail::kOverread - 1, '\0');
            detail::NullVisitor v;
            const Error e = detail::sax_dispatch<false>(result.data(), n, v, {});
            result.resize(n);
            if (e != Error::Ok) return e;  // an edit produced invalid JSON
        }
        out = std::move(result);
        return Error::Ok;
    }

private:
    enum class Parent { None, Object, Array, ArrayEnd };
    struct Splice { size_t begin, end; std::string text; };
    struct Loc {
        bool found = false;
        size_t begin = 0, end = 0;     // the value's bytes
        size_t member_begin = 0;       // object members: where the key's opening quote is
        Parent parent = Parent::None;
        size_t insert_at = 0;          // where a new member / element would go (just after the last one)
        bool container_empty = false;
        std::string missing_key;
    };

    static bool is_ws(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
    size_t skip_ws(size_t i) const noexcept {
        while (i < buf_.size() && is_ws(buf_.data()[i])) ++i;
        return i;
    }
    // One past the last non-whitespace byte before i.
    size_t trim_back(size_t i) const noexcept {
        while (i > 0 && is_ws(buf_.data()[i - 1])) --i;
        return i;
    }
    static std::string escape_key(const std::string& k) {
        std::string out(k.size() * 6 + 1, '\0');
        out.resize(static_cast<size_t>(detail::escape_body<false, false>(k.data(), k.size(), out.data()) - out.data()));
        return out;
    }

    Error prepare(std::string_view pointer, std::string_view value_json, Loc& l) {
        if (!ready_) return Error::UnexpectedEnd;
        if (!value_json.empty() || false) {
            const Error v = validate(value_json);
            if (v != Error::Ok) return v;
        }
        std::vector<std::string> tk;
        if (!detail::pointer_tokens(pointer, tk)) return Error::PatchFailed;
        return locate(tk, l);
    }

    // The end (exclusive, before trailing whitespace) of the value starting at the cursor.
    size_t value_end(Cursor c) const {
        c.skip_value();
        return trim_back(c.at_end() ? buf_.size() : c.pos());
    }

    Error locate(const std::vector<std::string>& tk, Loc& l) {
        Cursor c(parser_.index);
        if (c.at_end()) return Error::UnexpectedEnd;
        Parent parent = Parent::None;
        size_t member_begin = 0;
        Cursor container = c;
        for (size_t k = 0; k < tk.size(); ++k) {
            const bool last = k + 1 == tk.size();
            const char open = c.peek();
            container = c;
            if (open == '{') {
                Cursor f = c;
                const Error e = f.find_field(tk[k]);
                if (e == Error::KeyNotFound) {
                    if (!last) return Error::KeyNotFound;
                    l.parent = Parent::Object;
                    l.missing_key = tk[k];
                    const size_t close = f.pos();                           // find_field leaves the cursor on the closing '}'
                    l.insert_at = trim_back(close);
                    const char before = buf_.data()[l.insert_at - 1];
                    l.container_empty = before == '{';
                    return Error::Ok;
                }
                if (e != Error::Ok) return e;
                parent = Parent::Object;
                member_begin = key_start(f.pos());
                c = f;
            } else if (open == '[') {
                if (last && tk[k] == "-") {
                    const size_t close = value_end(c) - 1;                  // the ']'
                    l.parent = Parent::ArrayEnd;
                    l.insert_at = trim_back(close);
                    l.container_empty = buf_.data()[l.insert_at - 1] == '[';
                    return Error::Ok;
                }
                size_t idx;
                if (!detail::parse_index(tk[k], idx)) return Error::PatchFailed;
                Cursor hit;
                bool got = false;
                size_t i = 0;
                Cursor it = c;
                const Error e = it.for_each_array([&](Cursor& item) {
                    if (i++ == idx) { hit = item; got = true; return Error::KeyNotFound; }  // a sentinel that stops the walk
                    return item.skip_value();
                });
                (void)e;
                if (!got) return Error::KeyNotFound;
                parent = Parent::Array;
                c = hit;
            } else {
                return Error::KeyNotFound;
            }
        }
        l.found = true;
        l.parent = parent;
        l.begin = c.pos();
        l.end = value_end(c);
        l.member_begin = member_begin;
        return Error::Ok;
    }

    // The opening quote of the key whose value starts at value_pos.
    size_t key_start(size_t value_pos) const {
        const char* d = buf_.data();
        size_t i = trim_back(value_pos);       // before the value: ':'
        i = trim_back(i - 1);                  // before the colon: the key's closing quote
        size_t q = i - 1;                      // index of the closing quote
        while (q > 0) {
            --q;
            if (d[q] != '"') continue;
            size_t bs = 0;
            while (q > bs && d[q - 1 - bs] == '\\') ++bs;
            if ((bs & 1) == 0) return q;       // an unescaped quote opens the string
        }
        return 0;
    }

    PaddedBuffer buf_;
    Parser parser_;
    std::vector<Splice> edits_;
    bool ready_ = false;
};

}  // namespace hyperjson
