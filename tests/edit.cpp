/**
 * tests/edit.cpp — Editor: replace / remove / set on JSON text without a tree.
 * Every random edit is checked against the same change made through MutDoc and RFC 6902.
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson_edit.hpp"
#include "hyperjson/hyperjson_mut.hpp"

#include <cassert>
#include <iostream>
#include <random>

static int g_passed = 0;
#define RUN_TEST(name, ...) do { __VA_ARGS__; ++g_passed; std::cout << "  [PASS] " << name << "\n"; } while (0)

using namespace hyperjson;

static std::string edit_once(std::string_view json, const char* op, std::string_view ptr, std::string_view val, Error* err = nullptr) {
    Editor ed;
    Error e = ed.open(json);
    if (e == Error::Ok) {
        const std::string o = op;
        e = o == "replace" ? ed.replace(ptr, val) : o == "remove" ? ed.remove(ptr) : ed.set(ptr, val);
    }
    std::string out;
    if (e == Error::Ok) e = ed.apply(out);
    if (err) *err = e;
    return e == Error::Ok ? out : std::string();
}

// A random document: nested objects and arrays, unique keys, optional pretty printing.
struct Gen {
    std::mt19937_64 rng{12345};
    uint64_t r(uint64_t n) { return rng() % n; }
    MutValue value(MutDoc& d, int depth) {
        switch (r(depth > 3 ? 5 : 8)) {
            case 0: return d.null();
            case 1: return d.boolean(r(2));
            case 2: return d.integer(static_cast<int64_t>(r(2000000)) - 1000000);
            case 3: return d.real(static_cast<double>(r(100000)) / 64);
            case 4: return d.string(std::string(r(8), 'a' + static_cast<char>(r(26))) + (r(5) == 0 ? "\n\"\\" : ""));
            case 5: case 6: {
                MutValue a = d.array();
                for (size_t i = 0, n = r(5); i < n; ++i) a.push_back(value(d, depth + 1));
                return a;
            }
            default: {
                MutValue o = d.object();
                for (size_t i = 0, n = r(5); i < n; ++i) o.set("k" + std::to_string(r(8)), value(d, depth + 1));
                return o;
            }
        }
    }
    // Every pointer in the document.
    static void pointers(MutValue v, const std::string& prefix, std::vector<std::string>& out) {
        out.push_back(prefix);
        if (v.is_array()) for (size_t i = 0; i < v.size(); ++i) pointers(v[i], prefix + "/" + std::to_string(i), out);
        else if (v.is_object()) v.for_each_member([&](std::string_view k, MutValue c) { pointers(c, prefix + "/" + std::string(k), out); });
    }
};

int main() {
    std::cout << "=== hyperjson Editor tests ===\n";

    RUN_TEST("1. replace keeps every other byte", {
        assert(edit_once(R"({"a": 1, "b": [10, 20, 30], "c": "x"})", "replace", "/b/1", "99") == R"({"a": 1, "b": [10, 99, 30], "c": "x"})");
        assert(edit_once("{\n  \"a\": 1,\n  \"b\": {\n    \"c\": true\n  }\n}\n", "replace", "/b", "[1,2]") == "{\n  \"a\": 1,\n  \"b\": [1,2]\n}\n");
        assert(edit_once(R"( [ 1 , 2 ] )", "replace", "", "{\"x\":null}") == R"( {"x":null} )");
        assert(edit_once(R"({"s":"a\"b,c}","t":1})", "replace", "/t", "2") == R"({"s":"a\"b,c}","t":2})");
        assert(edit_once(R"({"a":1.50,"b":1E5})", "replace", "/a", "2") == R"({"a":2,"b":1E5})");   // the other number keeps its spelling
        Error e;
        edit_once(R"({"a":1})", "replace", "/missing", "1", &e);
        assert(e == Error::KeyNotFound);
        edit_once(R"({"a":1})", "replace", "/a", "{broken", &e);
        assert(e != Error::Ok);
        edit_once(R"({"a":)", "replace", "/a", "1", &e);
        assert(e != Error::Ok);                                                             // the input must be valid
    });

    RUN_TEST("1b. a scalar root with trailing blanks is verified without reading past the buffer", {
        for (size_t pad = 0; pad < 40; ++pad) {
            const std::string text = "\t\"\"" + std::string(pad, '\t') + "\n";
            Editor ed;
            std::string res;
            assert(ed.open(text) == Error::Ok);
            assert(ed.replace("", "\"\"") == Error::Ok);
            assert(ed.apply(res) == Error::Ok && res == text);
        }
    });

    RUN_TEST("2. remove takes the comma with it", {
        assert(edit_once(R"({"a":1,"b":2,"c":3})", "remove", "/a", "") == R"({"b":2,"c":3})");
        assert(edit_once(R"({"a":1,"b":2,"c":3})", "remove", "/b", "") == R"({"a":1,"c":3})");
        assert(edit_once(R"({"a":1,"b":2,"c":3})", "remove", "/c", "") == R"({"a":1,"b":2})");
        assert(edit_once(R"({"a":1})", "remove", "/a", "") == R"({})");
        assert(edit_once(R"({"a": 1, "b": 2})", "remove", "/a", "") == R"({"b": 2})");
        assert(edit_once("[1, 2, 3]", "remove", "/0", "") == "[2, 3]");
        assert(edit_once("[1, 2, 3]", "remove", "/2", "") == "[1, 2]");
        assert(edit_once("[[1,2],[3]]", "remove", "/0/1", "") == "[[1],[3]]");
        assert(edit_once("[7]", "remove", "/0", "") == "[]");
        assert(edit_once("{\n  \"a\": 1,\n  \"b\": 2\n}", "remove", "/b", "") == "{\n  \"a\": 1\n}");
        Error e;
        edit_once("[1]", "remove", "", "", &e);
        assert(e != Error::Ok);                                                             // the root stays
        edit_once("[1]", "remove", "/5", "", &e);
        assert(e == Error::KeyNotFound);
    });

    RUN_TEST("3. set replaces, adds a member, or appends", {
        assert(edit_once(R"({"a":1})", "set", "/a", "2") == R"({"a":2})");
        assert(edit_once(R"({"a":1})", "set", "/b", "\"x\"") == R"({"a":1,"b":"x"})");
        assert(edit_once(R"({})", "set", "/b", "1") == R"({"b":1})");
        assert(edit_once("{\n  \"a\": 1\n}", "set", "/b", "2") == "{\n  \"a\": 1,\"b\":2\n}");
        assert(edit_once(R"({"o":{"p":[1]}})", "set", "/o/p/-", "2") == R"({"o":{"p":[1,2]}})");
        assert(edit_once(R"({"o":{"p":[]}})", "set", "/o/p/-", "2") == R"({"o":{"p":[2]}})");
        assert(edit_once(R"({"o":{}})", "set", "/o/we\"ird~1", "0") == R"({"o":{"we\"ird/":0}})");   // a key with a quote and a slash, escaped on the way in
        assert(edit_once(R"({"a":{"b":1}})", "set", "/a/c/d", "1", nullptr) == "");         // a missing parent is not created
        assert(edit_once("[1,2]", "set", "/1", "9") == "[1,9]");
    });

    RUN_TEST("4. several edits in one pass; overlapping edits are refused", {
        Editor ed;
        assert(ed.open(R"({"a":1,"b":[1,2,3],"c":{"d":"x"},"e":0})") == Error::Ok);
        assert(ed.replace("/a", "100") == Error::Ok && ed.remove("/b/1") == Error::Ok && ed.set("/c/d", "\"y\"") == Error::Ok && ed.set("/f", "true") == Error::Ok);
        std::string out;
        assert(ed.apply(out) == Error::Ok && out == R"({"a":100,"b":[1,3],"c":{"d":"y"},"e":0,"f":true})");
        assert(ed.edit_count() == 0);
        assert(ed.replace("/c", "1") == Error::Ok && ed.replace("/c/d", "2") == Error::Ok);
        assert(ed.apply(out) == Error::PatchFailed);
    });

    RUN_TEST("5. random documents and edits agree with MutDoc + RFC 6902", {
        Gen g;
        int checked = 0;
        for (int it = 0; it < 6000; ++it) {
            MutDoc d;
            MutValue root = g.value(d, 0);
            if (!root.is_object() && !root.is_array()) root = [&] { MutValue a = d.array(); a.push_back(root); return a; }();
            d.set_root(root);
            WriteOptions wo;
            wo.indent = g.r(3) == 0 ? 2u : 0u;
            const std::string text = d.root().to_string(wo);
            std::vector<std::string> ptrs;
            Gen::pointers(d.root(), "", ptrs);
            const std::string& target = ptrs[g.r(ptrs.size())];
            MutDoc vd;
            vd.set_root(vd.import(g.value(d, 2)));  // an arbitrary replacement value, as JSON text
            const std::string val = vd.to_string();
            const int op = static_cast<int>(g.r(3));
            std::string patch;
            Error expect = Error::Ok;
            if (op == 0) patch = "[{\"op\":\"replace\",\"path\":\"" + target + "\",\"value\":" + val + "}]";
            else if (op == 1) { if (target.empty()) continue; patch = "[{\"op\":\"remove\",\"path\":\"" + target + "\"}]"; }
            else {  // set: an existing target is replaced; otherwise append / add below the target container
                patch = "[{\"op\":\"replace\",\"path\":\"" + target + "\",\"value\":" + val + "}]";
            }
            MutDoc ref;
            ref.parse(text);
            // keys in the generator are plain ASCII without '/' or '~', so the pointer needs no escaping
            if (apply_patch(ref, patch) != expect) continue;
            std::string got;
            Error e;
            got = edit_once(text, op == 0 ? "replace" : op == 1 ? "remove" : "set", target, op == 1 ? "" : val, &e);
            if (e != Error::Ok) { std::fprintf(stderr, "edit failed (%s): %s %s on %s\n", error_name(e), op == 0 ? "replace" : op == 1 ? "remove" : "set", target.c_str(), text.c_str()); assert(false); }
            MutDoc after;
            assert(after.parse(got) == Error::Ok);
            if (!equals(after.root(), ref.root())) {
                std::fprintf(stderr, "mismatch: %s %s\n  text: %s\n  got:  %s\n  want: %s\n", op == 0 ? "replace" : op == 1 ? "remove" : "set", target.c_str(), text.c_str(), got.c_str(), ref.to_string().c_str());
                assert(false);
            }
            ++checked;
        }
        std::cout << "         (" << checked << " edits)\n";
        assert(checked > 3000);
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
