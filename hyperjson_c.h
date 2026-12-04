/* hyperjson_c.h — a C interface to hyperjson (build hyperjson_c.cpp into a library). */
#ifndef HYPERJSON_C_H
#define HYPERJSON_C_H

#include <stddef.h>
#include <stdint.h>

/* Symbols are exported from a shared library built with -fvisibility=hidden (or MSVC); define
   HJ_STATIC when linking hyperjson_c.cpp statically on Windows. */
#if defined(_WIN32) && !defined(HJ_STATIC)
#  ifdef HJ_BUILDING
#    define HJ_API __declspec(dllexport)
#  else
#    define HJ_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__)
#  define HJ_API __attribute__((visibility("default")))
#else
#  define HJ_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define HJ_VERSION "1.0.0"

typedef struct hj_doc hj_doc;  /* a parsed document: owns its text and tree */

/* A value inside a document. Valid while its hj_doc lives. doc == NULL means "no value". */
typedef struct { const hj_doc* doc; size_t index; } hj_value;

typedef enum { HJ_NULL, HJ_BOOL, HJ_INT64, HJ_UINT64, HJ_DOUBLE, HJ_STRING, HJ_ARRAY, HJ_OBJECT, HJ_INVALID } hj_type;

/* Parse flags (any combination). */
#define HJ_ALLOW_COMMENTS 1
#define HJ_ALLOW_TRAILING_COMMAS 2
#define HJ_ALLOW_NAN_INF 4
#define HJ_ALLOW_INVALID_UNICODE 8
#define HJ_NO_UTF8_CHECK 16

typedef struct {
    int code;              /* 0 = ok; otherwise a hyperjson::Error value */
    size_t offset;         /* byte offset of the first error */
    size_t line, column;   /* 1-based */
    const char* message;   /* static string */
} hj_error;

/* Write flags. */
#define HJ_WRITE_ESCAPE_UNICODE 1
#define HJ_WRITE_ESCAPE_SLASH 2
#define HJ_WRITE_NAN_INF_AS_NULL 4
#define HJ_WRITE_ALLOW_NAN_INF 8
#define HJ_WRITE_ORIGINAL_NUMBERS 16

HJ_API const char* hj_version(void);
/* "SSE4.2", "AVX2", "AVX-512", "NEON" or "scalar": the instruction set this library was built for. */
HJ_API const char* hj_isa(void);

/* Parses json (copied). Returns NULL on error and fills *err (may be NULL). */
HJ_API hj_doc* hj_parse(const char* json, size_t len, unsigned flags, hj_error* err);
HJ_API void hj_free(hj_doc* doc);
/* 0 if valid, else an error code; fills *err with where and why (may be NULL). */
HJ_API int hj_validate(const char* json, size_t len, unsigned flags, hj_error* err);

HJ_API hj_value hj_root(const hj_doc* doc);
HJ_API hj_type hj_get_type(hj_value v);
HJ_API int hj_get_bool(hj_value v, int* out);                       /* 0 on success */
HJ_API int hj_get_int64(hj_value v, int64_t* out);
HJ_API int hj_get_uint64(hj_value v, uint64_t* out);
HJ_API int hj_get_double(hj_value v, double* out);                  /* also converts integers */
HJ_API int hj_get_string(hj_value v, const char** out, size_t* len); /* decoded text, not NUL-terminated; valid while the doc lives */
HJ_API size_t hj_size(hj_value v);                                  /* elements of an array / members of an object */
HJ_API hj_value hj_array_get(hj_value v, size_t index);
HJ_API hj_value hj_object_get(hj_value v, const char* key, size_t key_len);
HJ_API hj_value hj_pointer(hj_value v, const char* pointer, size_t len);  /* RFC 6901 */

/* Iteration: hj_iter it = hj_iter_begin(v); while (hj_iter_next(&it, &key, &key_len, &value)) ... (key is NULL for arrays) */
typedef struct { const hj_doc* doc; size_t next; size_t end; int is_object; } hj_iter;
HJ_API hj_iter hj_iter_begin(hj_value v);
HJ_API int hj_iter_next(hj_iter* it, const char** key, size_t* key_len, hj_value* value);

/* JSON text of a value (indent 0 = compact). Returns a malloc'd NUL-terminated string (free with hj_free_string), or NULL. */
HJ_API char* hj_write(hj_value v, unsigned write_flags, unsigned indent, size_t* len);
HJ_API void hj_free_string(char* s);

/* Replaces / removes / sets the value at an RFC 6901 pointer in a JSON text without building a tree. Returns a malloc'd
   string (hj_free_string) or NULL with *err filled. op: 0 replace, 1 remove, 2 set; value_json is ignored for remove. */
HJ_API char* hj_edit(const char* json, size_t len, int op, const char* pointer, const char* value_json, size_t value_len, size_t* out_len, hj_error* err);

#ifdef __cplusplus
}
#endif
#endif
