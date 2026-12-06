// The C interface: a thin layer over Document, Editor and explain().
#include "hyperjson/hyperjson_c.h"
#include "hyperjson/hyperjson_dom.hpp"
#include "hyperjson/hyperjson_edit.hpp"

#include <cstdlib>
#include <cstring>
#include <new>

using namespace hyperjson;

struct hj_doc { Document d; };

namespace {
Options options_from(unsigned flags) {
    Options o;
    o.allow_comments = flags & HJ_ALLOW_COMMENTS;
    o.allow_trailing_commas = flags & HJ_ALLOW_TRAILING_COMMAS;
    o.allow_nan_inf = flags & HJ_ALLOW_NAN_INF;
    o.allow_invalid_unicode = flags & HJ_ALLOW_INVALID_UNICODE;
    o.validate_utf8 = !(flags & HJ_NO_UTF8_CHECK);
    return o;
}
void fill(hj_error* e, const ErrorInfo& info) {
    if (!e) return;
    e->code = static_cast<int>(info.code);
    e->offset = info.offset;
    e->line = info.line;
    e->column = info.column;
    e->message = info.message;
}
Value to_value(hj_value v) {
    return v.doc ? Value::from_index(&v.doc->d, v.index) : Value();
}
hj_value from_value(const Value& v) {
    if (!v.valid()) return {nullptr, 0};
    return {reinterpret_cast<const hj_doc*>(const_cast<Document*>(v.document())), v.tape_index()};
}
}  // namespace

extern "C" {

const char* hj_version(void) { return HJ_VERSION; }
const char* hj_isa(void) { return detail::Isa::name; }

hj_doc* hj_parse(const char* json, size_t len, unsigned flags, hj_error* err) {
    auto* h = new (std::nothrow) hj_doc;
    if (!h) { if (err) { err->code = static_cast<int>(Error::OutOfMemory); err->message = "out of memory"; } return nullptr; }
    const Options o = options_from(flags);
    const Error e = h->d.parse(std::string_view(json, len), o);
    if (e != Error::Ok) {
        if (err) fill(err, explain(std::string_view(json, len), o));
        if (err && err->code == 0) err->code = static_cast<int>(e);
        delete h;
        return nullptr;
    }
    if (err) { err->code = 0; err->offset = 0; err->line = err->column = 1; err->message = "ok"; }
    return h;
}
void hj_free(hj_doc* doc) { delete doc; }

int hj_validate(const char* json, size_t len, unsigned flags, hj_error* err) {
    const Options o = options_from(flags);
    const Error e = validate(std::string_view(json, len), o);
    if (e != Error::Ok) { if (err) fill(err, explain(std::string_view(json, len), o)); return static_cast<int>(e); }
    if (err) { err->code = 0; err->offset = 0; err->line = err->column = 1; err->message = "ok"; }
    return 0;
}

hj_value hj_root(const hj_doc* doc) { return doc ? from_value(doc->d.root()) : hj_value{nullptr, 0}; }

hj_type hj_get_type(hj_value v) {
    const Value x = to_value(v);
    if (!x.valid()) return HJ_INVALID;
    switch (x.type()) {
        case Type::Null: return HJ_NULL;
        case Type::Bool: return HJ_BOOL;
        case Type::Int64: return HJ_INT64;
        case Type::UInt64: return HJ_UINT64;
        case Type::Double: return HJ_DOUBLE;
        case Type::String: return HJ_STRING;
        case Type::Array: return HJ_ARRAY;
        default: return HJ_OBJECT;
    }
}
int hj_get_bool(hj_value v, int* out) { bool b = false; const Error e = to_value(v).get_bool(b); if (e == Error::Ok) *out = b; return static_cast<int>(e); }
int hj_get_int64(hj_value v, int64_t* out) { return static_cast<int>(to_value(v).get_int64(*out)); }
int hj_get_uint64(hj_value v, uint64_t* out) { return static_cast<int>(to_value(v).get_uint64(*out)); }
int hj_get_double(hj_value v, double* out) { return static_cast<int>(to_value(v).get_double(*out)); }
int hj_get_string(hj_value v, const char** out, size_t* len) {
    std::string_view s;
    const Error e = to_value(v).get_string(s);
    if (e == Error::Ok) { *out = s.data(); *len = s.size(); }
    return static_cast<int>(e);
}
size_t hj_size(hj_value v) { return to_value(v).size(); }
hj_value hj_array_get(hj_value v, size_t index) { return from_value(to_value(v)[index]); }
hj_value hj_object_get(hj_value v, const char* key, size_t key_len) { return from_value(to_value(v)[std::string_view(key, key_len)]); }
hj_value hj_pointer(hj_value v, const char* pointer, size_t len) { return from_value(to_value(v).at_pointer(std::string_view(pointer, len))); }

hj_iter hj_iter_begin(hj_value v) {
    hj_iter it{nullptr, 0, 0, 0};
    const Value x = to_value(v);
    if (!x.is_array() && !x.is_object()) return it;
    it.doc = v.doc;
    it.next = v.index + 1;
    it.end = x.container_end();
    it.is_object = x.is_object();
    return it;
}
int hj_iter_next(hj_iter* it, const char** key, size_t* key_len, hj_value* value) {
    if (!it->doc || it->next >= it->end) return 0;
    const Value first = Value::from_index(&it->doc->d, it->next);
    if (it->is_object) {
        const std::string_view k = first.as_string_at_key();
        *key = k.data();
        *key_len = k.size();
        const Value val = Value::from_index(&it->doc->d, first.after_key());
        *value = from_value(val);
        it->next = val.next_index();
    } else {
        *key = nullptr;
        *key_len = 0;
        *value = from_value(first);
        it->next = first.next_index();
    }
    return 1;
}

char* hj_write(hj_value v, unsigned write_flags, unsigned indent, size_t* len) {
    WriteOptions w;
    w.indent = indent;
    w.escape_unicode = write_flags & HJ_WRITE_ESCAPE_UNICODE;
    w.escape_slash = write_flags & HJ_WRITE_ESCAPE_SLASH;
    w.nan_inf_as_null = write_flags & HJ_WRITE_NAN_INF_AS_NULL;
    w.allow_nan_inf = write_flags & HJ_WRITE_ALLOW_NAN_INF;
    w.original_numbers = write_flags & HJ_WRITE_ORIGINAL_NUMBERS;
    std::string s;
    if (to_value(v).write_to(s, w) != Error::Ok) return nullptr;
    char* out = static_cast<char*>(std::malloc(s.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, s.data(), s.size());
    out[s.size()] = 0;
    if (len) *len = s.size();
    return out;
}
void hj_free_string(char* s) { std::free(s); }

char* hj_edit(const char* json, size_t len, int op, const char* pointer, const char* value_json, size_t value_len, size_t* out_len, hj_error* err) {
    Editor ed;
    Error e = ed.open(std::string_view(json, len));
    const std::string_view ptr(pointer), val(value_json ? value_json : "", value_json ? value_len : 0);
    if (e == Error::Ok) e = op == 0 ? ed.replace(ptr, val) : op == 1 ? ed.remove(ptr) : ed.set(ptr, val);
    std::string result;
    if (e == Error::Ok) e = ed.apply(result);
    if (e != Error::Ok) {
        if (err) { err->code = static_cast<int>(e); err->offset = 0; err->line = err->column = 1; err->message = error_name(e); }
        return nullptr;
    }
    char* out = static_cast<char*>(std::malloc(result.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, result.data(), result.size());
    out[result.size()] = 0;
    if (out_len) *out_len = result.size();
    return out;
}

}  // extern "C"
