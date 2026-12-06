/* tests/c_api.c — the C interface, compiled as C. */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson_c.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    printf("hyperjson C interface %s (%s)\n", hj_version(), hj_isa());
    const char* json = "{\"name\":\"Ada\",\"tags\":[\"a\",\"b\\n\"],\"n\":42,\"big\":18446744073709551615,\"f\":2.5,\"ok\":true,\"none\":null,\"nest\":{\"x\":[1,2,3]}}";
    hj_error err;
    hj_doc* d = hj_parse(json, strlen(json), 0, &err);
    assert(d && err.code == 0);
    hj_value root = hj_root(d);
    assert(hj_get_type(root) == HJ_OBJECT && hj_size(root) == 8);
    const char* s; size_t n;
    assert(hj_get_string(hj_object_get(root, "name", 4), &s, &n) == 0 && n == 3 && memcmp(s, "Ada", 3) == 0);
    hj_value tags = hj_object_get(root, "tags", 4);
    assert(hj_get_type(tags) == HJ_ARRAY && hj_size(tags) == 2);
    assert(hj_get_string(hj_array_get(tags, 1), &s, &n) == 0 && n == 2 && s[0] == 'b' && s[1] == '\n');
    int64_t i; uint64_t u; double f; int b;
    assert(hj_get_int64(hj_object_get(root, "n", 1), &i) == 0 && i == 42);
    assert(hj_get_uint64(hj_object_get(root, "big", 3), &u) == 0 && u == 18446744073709551615ULL && hj_get_type(hj_object_get(root, "big", 3)) == HJ_UINT64);
    assert(hj_get_double(hj_object_get(root, "f", 1), &f) == 0 && f == 2.5);
    assert(hj_get_bool(hj_object_get(root, "ok", 2), &b) == 0 && b == 1);
    assert(hj_get_type(hj_object_get(root, "none", 4)) == HJ_NULL);
    assert(hj_get_type(hj_object_get(root, "missing", 7)) == HJ_INVALID);
    assert(hj_get_int64(hj_pointer(root, "/nest/x/2", 9), &i) == 0 && i == 3);
    assert(hj_get_type(hj_pointer(root, "/nest/y", 7)) == HJ_INVALID);
    /* iteration */
    hj_iter it = hj_iter_begin(root);
    const char* key; size_t klen; hj_value v; size_t seen = 0, keybytes = 0;
    while (hj_iter_next(&it, &key, &klen, &v)) { ++seen; keybytes += klen; assert(hj_get_type(v) != HJ_INVALID); }
    assert(seen == 8 && keybytes == strlen("name") + strlen("tags") + 1 + 3 + 1 + 2 + 4 + 4);
    it = hj_iter_begin(hj_object_get(root, "nest", 4));
    assert(hj_iter_next(&it, &key, &klen, &v) && klen == 1 && key[0] == 'x' && hj_get_type(v) == HJ_ARRAY && !hj_iter_next(&it, &key, &klen, &v));
    it = hj_iter_begin(tags);
    assert(hj_iter_next(&it, &key, &klen, &v) && key == NULL && hj_iter_next(&it, &key, &klen, &v) && !hj_iter_next(&it, &key, &klen, &v));
    /* writing */
    size_t out_len;
    char* out = hj_write(root, 0, 0, &out_len);
    assert(out && out_len == strlen(json) && strcmp(out, json) == 0);  /* compact output of canonical input is the input */
    hj_doc* d2 = hj_parse(out, out_len, 0, NULL);
    assert(d2);
    char* again = hj_write(hj_root(d2), 0, 0, NULL);
    assert(strcmp(out, again) == 0);
    hj_free_string(again); hj_free_string(out); hj_free(d2);
    char* pretty = hj_write(hj_object_get(root, "nest", 4), 0, 2, NULL);
    assert(strcmp(pretty, "{\n  \"x\": [\n    1,\n    2,\n    3\n  ]\n}") == 0);
    hj_free_string(pretty);
    hj_free(d);
    /* errors */
    assert(hj_parse("[1,2,]", 6, 0, &err) == NULL && err.code != 0 && err.offset == 5 && err.line == 1 && err.column == 6 && strstr(err.message, "trailing"));
    hj_doc* lenient = hj_parse("[1,2,] // c", 11, HJ_ALLOW_TRAILING_COMMAS | HJ_ALLOW_COMMENTS, &err);
    assert(lenient && hj_size(hj_root(lenient)) == 2);
    hj_free(lenient);
    assert(hj_validate("{\"a\":1}", 7, 0, NULL) == 0 && hj_validate("{\"a\":", 5, 0, &err) != 0 && err.code != 0);
    /* editing */
    char* e1 = hj_edit("{\"a\": 1, \"b\": [1, 2]}", 21, 0, "/b/0", "9", 1, &out_len, &err);
    assert(e1 && strcmp(e1, "{\"a\": 1, \"b\": [9, 2]}") == 0);
    hj_free_string(e1);
    char* e2 = hj_edit("{\"a\":1,\"b\":2}", 13, 1, "/a", NULL, 0, &out_len, &err);
    assert(e2 && strcmp(e2, "{\"b\":2}") == 0);
    hj_free_string(e2);
    assert(hj_edit("{\"a\":1}", 7, 0, "/zz", "1", 1, &out_len, &err) == NULL && err.code != 0);
    printf("C interface: all checks passed\n");
    return 0;
}
