/**
 * Differential fuzz of the higher-level APIs against yyjson. For every valid input:
 *   - the Document tree equals yyjson's tree, and its serialization re-parses to the same tree
 *   - a MutDoc copy writes the same text as the Document
 *   - the PushParser, fed in random pieces, produces the events parse_sax produces
 *   - parse_sax_many of the input twice finds two documents (when it is a container or string)
 *   - the Editor replacing the root with the input yields the input (and an edit round trip stays valid)
 * For every input: the Document, the PushParser and parse_sax agree on valid versus invalid.
 */
#include "hyperjson/hyperjson.hpp"
#include "hyperjson/hyperjson_dom.hpp"
#include "hyperjson/hyperjson_edit.hpp"
#include "hyperjson/hyperjson_mut.hpp"
#include "hyperjson/hyperjson_stream.hpp"
#include "yy_same.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
[[noreturn]] void fail(const char* what, const std::string& s) {
    std::fprintf(stderr, "MISMATCH: %s\ninput (%zu bytes): %.*s\n", what, s.size(), int(s.size() > 300 ? 300 : s.size()), s.data());
    if (const char* path = std::getenv("HYPERJSON_FUZZ_DUMP")) { if (FILE* f = std::fopen(path, "wb")) { std::fwrite(s.data(), 1, s.size(), f); std::fclose(f); } }
    std::abort();
}
struct Log {
    std::string s;
    size_t docs = 0;
    void on_document_begin() { ++docs; }
    void on_document_end() {}
    void on_object_begin() { s += '{'; } void on_object_end() { s += '}'; }
    void on_array_begin() { s += '['; } void on_array_end() { s += ']'; }
    void on_key(std::string_view k, bool e) { s += "k("; s.append(k); s += e ? ")!" : ")"; }
    void on_string(std::string_view v, bool e) { s += "s("; s.append(v); s += e ? ")!" : ")"; }
    void on_int64(int64_t v, const char*) { s += "i" + std::to_string(v) + ";"; }
    void on_uint64(uint64_t v, const char*) { s += "u" + std::to_string(v) + ";"; }
    void on_double(double v, const char*) { char b[48]; std::snprintf(b, sizeof b, "d%a;", v); s += b; }
    void on_bool(bool v) { s += v ? "T" : "F"; } void on_null() { s += "N"; }
};
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string s(reinterpret_cast<const char*>(data), size);
    static uint64_t rng = 0x9E3779B97F4A7C15ULL;
    auto rnd = [&] { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; };

    Log ref;
    const bool ok = hyperjson::parse_sax(s, ref) == hyperjson::Error::Ok;
    hyperjson::Document d;
    if ((d.parse(s) == hyperjson::Error::Ok) != ok) fail("Document and parse_sax disagree on validity", s);
    // push parser in random pieces
    {
        Log got;
        hyperjson::PushParser<Log> p(got);
        hyperjson::Error e = hyperjson::Error::Ok;
        for (size_t i = 0; i < s.size() && e == hyperjson::Error::Ok;) {
            const size_t n = std::min(s.size() - i, size_t(1 + rnd() % 70));
            e = p.feed(std::string(s.substr(i, n)));
            i += n;
        }
        if (e == hyperjson::Error::Ok) e = p.finish();
        if ((e == hyperjson::Error::Ok) != ok) fail("PushParser and parse_sax disagree on validity", s);
        if (ok && got.s != ref.s) fail("PushParser events differ", s);
    }
    if (!ok) return 0;

    yyjson_doc* y = yyjson_read(s.data(), s.size(), 0);
    if (!y) fail("yyjson rejects what hyperjson accepts", s);
    if (!fuzz::same(d.root(), yyjson_doc_get_root(y))) fail("tree differs from yyjson", s);
    const std::string out = d.to_string();
    yyjson_doc* y2 = yyjson_read(out.data(), out.size(), 0);
    if (!y2) fail("serialized tree is not valid JSON", s);
    if (!fuzz::same(d.root(), yyjson_doc_get_root(y2))) fail("serialization changed the tree", s);
    hyperjson::Document d2;
    if (d2.parse(out) != hyperjson::Error::Ok || d2.to_string() != out) fail("serialization is not stable", s);
    hyperjson::WriteOptions pretty;
    pretty.indent = 2;
    pretty.escape_unicode = true;
    hyperjson::Document d3;
    if (d3.parse(d.to_string(pretty)) != hyperjson::Error::Ok || d3.to_string() != out) fail("pretty/escaped serialization changed the tree", s);
    hyperjson::MutDoc m;
    m.set_root(m.import(d.root()));
    if (m.to_string() != out) fail("MutDoc copy writes different text", s);
    hyperjson::MutDoc m2;
    if (m2.parse(s) != hyperjson::Error::Ok || m2.to_string() != out) fail("MutDoc::parse writes different text", s);
    {
        Log many;
        const std::string twice = s + "\n" + s;
        const hyperjson::Error e = hyperjson::parse_sax_many(twice, many);
        const char c = s[s.find_first_not_of(" \t\r\n")];
        const bool container_or_string = c == '{' || c == '[' || c == '"';
        if (container_or_string && (e != hyperjson::Error::Ok || many.docs != 2 || many.s != ref.s + ref.s)) fail("parse_sax_many of the input twice", s);
    }
    {   // the Editor replacing the root value by itself reproduces the input
        hyperjson::Editor ed;
        if (ed.open(s) != hyperjson::Error::Ok) fail("Editor rejects valid input", s);
        std::string val(s, s.find_first_not_of(" \t\r\n"));
        val.resize(val.find_last_not_of(" \t\r\n") + 1);
        std::string res;
        if (ed.replace("", val) != hyperjson::Error::Ok || ed.apply(res) != hyperjson::Error::Ok || res != s) fail("Editor identity replace changed the text", s);
    }
    yyjson_doc_free(y);
    yyjson_doc_free(y2);
    return 0;
}
