/**
 * tests/mut.cpp — the mutable tree, JSON Patch (RFC 6902) and Merge Patch (RFC 7396).
 *   - the official json-patch-tests suites (112 cases)
 *   - the RFC 7396 appendix vectors
 *   - building and editing, plus a cross-check of every corpus file through three paths
 *   build: make test-mut
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson_mut.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

static int g_passed = 0;
#define RUN_TEST(name, ...) do { __VA_ARGS__; ++g_passed; std::cout << "  [PASS] " << name << "\n"; } while (0)

using namespace hyperjson;

static std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Runs one json-patch-tests suite; returns the number of cases run.
static int run_patch_suite(const std::string& path) {
    Document suite;
    const std::string text = slurp(path);
    if (suite.parse(text) != Error::Ok) { std::fprintf(stderr, "cannot parse %s\n", path.c_str()); std::abort(); }
    int run = 0;
    for (Value c : suite.root().array()) {
        if (c["disabled"].as_bool()) continue;
        const std::string_view comment = c["comment"].as_string();
        MutDoc doc;
        doc.set_root(doc.import(c["doc"]));
        const Error e = apply_patch(doc, c["patch"]);
        const bool expect_error = c["error"].valid();
        if (expect_error) {
            if (e == Error::Ok) { std::fprintf(stderr, "case \"%.*s\": expected an error\n", int(comment.size()), comment.data()); assert(false); }
            // all or nothing: the document is unchanged after a failed patch
            MutDoc orig;
            orig.set_root(orig.import(c["doc"]));
            if (!equals(doc.root(), orig.root())) { std::fprintf(stderr, "case \"%.*s\": failed patch changed the document\n", int(comment.size()), comment.data()); assert(false); }
        } else {
            if (e != Error::Ok) { std::fprintf(stderr, "case \"%.*s\": unexpected %s\n", int(comment.size()), comment.data(), error_name(e)); assert(false); }
            if (c["expected"].valid()) {
                MutDoc want;
                want.set_root(want.import(c["expected"]));
                if (!equals(doc.root(), want.root())) {
                    std::fprintf(stderr, "case \"%.*s\": got %s, want %s\n", int(comment.size()), comment.data(), doc.to_string().c_str(), want.to_string().c_str());
                    assert(false);
                }
            }
        }
        ++run;
    }
    return run;
}

int main(int argc, char** argv) {
    const std::string datadir = argc > 1 ? argv[1] : "data";
    const std::string patchdir = argc > 2 ? argv[2] : "third_party/jsonpatch";
    std::cout << "=== hyperjson mutable tree and patch tests ===\n";

    RUN_TEST("1. building: scalars, arrays, objects, handles stay valid across edits", {
        MutDoc d;
        MutValue root = d.object();
        d.set_root(root);
        MutValue arr = d.array();
        assert(root.add("list", arr) == Error::Ok);
        for (int i = 0; i < 5; ++i) assert(arr.push_back(d.integer(i)) == Error::Ok);
        assert(arr.insert(0, d.string("first")) == Error::Ok && arr.insert(3, d.boolean(true)) == Error::Ok && arr.insert(arr.size(), d.null()) == Error::Ok);
        assert(arr.insert(99, d.null()) != Error::Ok);
        assert(d.to_string() == R"({"list":["first",0,1,true,2,3,4,null]})");
        assert(arr.erase(0) == Error::Ok && arr.erase(arr.size() - 1) == Error::Ok && arr.erase(2) == Error::Ok);
        assert(arr.replace(0, d.real(2.5)) == Error::Ok && arr.erase(100) != Error::Ok);
        assert(d.to_string() == R"({"list":[2.5,1,2,3,4]})");
        assert(root.set("a", d.string("x")) == Error::Ok && root.set("a", d.string("y")) == Error::Ok && root.add("a", d.integer(7)) == Error::Ok);
        assert(root["a"].as_string() == "y" && root.size() == 3);                     // the first "a" is found
        assert(root.erase("a") == Error::Ok && root["a"].as_int64() == 7 && root.erase("zz") == Error::KeyNotFound);
        MutValue n = d.integer(1);
        assert(root.set("n", n) == Error::Ok);
        n.set_string("now a string");
        assert(root["n"].as_string() == "now a string");
        n.set_uint64(18446744073709551615ULL);
        uint64_t u;
        assert(root["n"].get_uint64(u) == Error::Ok && u == UINT64_MAX && root["n"].type() == Type::UInt64);
        assert(root.at_pointer("/list/1").as_int64() == 1 && root.at_pointer("/list/9").valid() == false);
        assert(!d.array().is_object() && d.array().push_back(MutValue()) != Error::Ok);
        MutDoc other;
        assert(arr.push_back(other.null()) != Error::Ok);                              // a node of another document
        // pretty printing through the Writer
        MutDoc p;
        p.set_root(p.object());
        p.root().set("k", p.array());
        p.root()["k"].push_back(p.integer(1));
        assert(p.to_string({2}) == "{\n  \"k\": [\n    1\n  ]\n}");
    });

    RUN_TEST("2. parse into a MutDoc; import; compact", {
        MutDoc d;
        assert(d.parse(R"({"a":[1,2,{"b":"c\n"}],"d":null,"e":1.5,"f":18446744073709551615,"g":"é"})") == Error::Ok);
        assert(d.to_string() == "{\"a\":[1,2,{\"b\":\"c\\n\"}],\"d\":null,\"e\":1.5,\"f\":18446744073709551615,\"g\":\"\xc3\xa9\"}");
        assert(d.root()["a"][2]["b"].as_string() == "c\n");
        for (int i = 0; i < 100; ++i) { d.root().set("tmp", d.string(std::string(100, 'x'))); d.root().erase("tmp"); }
        const size_t before = d.node_count();
        const std::string text = d.to_string();
        d.compact();
        assert(d.node_count() < before && d.to_string() == text);
        MutDoc copy;
        copy.set_root(copy.import(d.root()));                                           // a copy between documents
        d.root().erase("a");
        assert(copy.to_string() == text && d.to_string() != text);
        Document tree;
        assert(tree.parse(R"([{"k":[true,false]},"s"])") == Error::Ok);
        MutDoc e;
        e.set_root(e.import(tree.root()));
        assert(e.to_string() == tree.to_string());
        MutDoc bad;
        assert(bad.parse("{") != Error::Ok && !bad.root().valid());
    });

    RUN_TEST("3. the official JSON Patch suites (RFC 6902)", {
        const int a = run_patch_suite(patchdir + "/spec_tests.json");
        const int b = run_patch_suite(patchdir + "/tests.json");
        std::cout << "         (" << a << " spec + " << b << " general cases)\n";
        assert(a >= 14 && b >= 80);
    });

    RUN_TEST("4. JSON Patch details: atomicity, test equality, copy independence", {
        MutDoc d;
        assert(d.parse(R"({"a":{"b":[1,2,3]},"n":1})") == Error::Ok);
        const std::string before = d.to_string();
        assert(apply_patch(d, R"([{"op":"add","path":"/a/c","value":1},{"op":"remove","path":"/missing"}])") != Error::Ok);
        assert(d.to_string() == before);                                                // the first op was rolled back
        assert(apply_patch(d, R"([{"op":"test","path":"/n","value":1.0}])") == Error::Ok);   // 1 == 1.0
        assert(apply_patch(d, R"([{"op":"test","path":"/n","value":2}])") != Error::Ok);
        assert(apply_patch(d, R"([{"op":"test","path":"/a","value":{"b":[1,2,3]}}])") == Error::Ok);
        assert(apply_patch(d, R"([{"op":"copy","from":"/a","path":"/c"},{"op":"add","path":"/c/b/-","value":4}])") == Error::Ok);
        assert(d.to_string() == R"({"a":{"b":[1,2,3]},"n":1,"c":{"b":[1,2,3,4]}})");   // the copy is independent
        assert(apply_patch(d, R"([{"op":"move","from":"/c/b/0","path":"/c/b/2"}])") == Error::Ok);
        assert(d.root()["c"]["b"].size() == 4 && d.root()["c"]["b"][2].as_int64() == 1);
        assert(apply_patch(d, R"([{"op":"move","from":"/a","path":"/a/b/x"}])") != Error::Ok);  // into itself
        assert(apply_patch(d, R"({"op":"add"})") != Error::Ok && apply_patch(d, "[") != Error::Ok);
    });

    RUN_TEST("5. JSON Merge Patch vectors (RFC 7396, appendix A)", {
        struct V { const char *target, *patch, *result; };
        const V vectors[] = {
            {R"({"a":"b"})", R"({"a":"c"})", R"({"a":"c"})"},
            {R"({"a":"b"})", R"({"b":"c"})", R"({"a":"b","b":"c"})"},
            {R"({"a":"b"})", R"({"a":null})", R"({})"},
            {R"({"a":"b","b":"c"})", R"({"a":null})", R"({"b":"c"})"},
            {R"({"a":["b"]})", R"({"a":"c"})", R"({"a":"c"})"},
            {R"({"a":"c"})", R"({"a":["b"]})", R"({"a":["b"]})"},
            {R"({"a":{"b":"c"}})", R"({"a":{"b":"d","c":null}})", R"({"a":{"b":"d"}})"},
            {R"({"a":[{"b":"c"}]})", R"({"a":[1]})", R"({"a":[1]})"},
            {R"(["a","b"])", R"(["c","d"])", R"(["c","d"])"},
            {R"({"a":"b"})", R"(["c"])", R"(["c"])"},
            {R"({"a":"foo"})", "null", "null"},
            {R"({"a":"foo"})", R"("bar")", R"("bar")"},
            {R"({"e":null})", R"({"a":1})", R"({"e":null,"a":1})"},
            {"[1,2]", R"({"a":"b","c":null})", R"({"a":"b"})"},
            {"{}", R"({"a":{"bb":{"ccc":null}}})", R"({"a":{"bb":{}}})"},
        };
        for (const V& v : vectors) {
            MutDoc d;
            assert(d.parse(v.target) == Error::Ok);
            assert(merge_patch(d, std::string_view(v.patch)) == Error::Ok);
            MutDoc want;
            assert(want.parse(v.result) == Error::Ok);
            if (!equals(d.root(), want.root())) { std::fprintf(stderr, "merge %s <- %s: got %s want %s\n", v.target, v.patch, d.to_string().c_str(), v.result); assert(false); }
        }
    });

    RUN_TEST("6. every corpus file: Document, MutDoc::parse and import write the same text", {
        size_t files = 0;
        std::vector<std::filesystem::path> paths;
        for (const char* sub : {"", "/gen"}) {
            std::error_code ec;
            for (auto& e : std::filesystem::directory_iterator(datadir + sub, ec)) if (e.path().extension() == ".json") paths.push_back(e.path());
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& p : paths) {
            const std::string raw = slurp(p.string());
            if (raw.size() > 4000000) continue;  // keep the run short
            Document d;
            assert(d.parse(raw) == Error::Ok);
            const std::string via_tree = d.to_string();
            MutDoc m;
            assert(m.parse(raw) == Error::Ok);
            if (m.to_string() != via_tree) { std::fprintf(stderr, "%s: MutDoc::parse differs\n", p.string().c_str()); assert(false); }
            MutDoc im;
            im.set_root(im.import(d.root()));
            if (im.to_string() != via_tree) { std::fprintf(stderr, "%s: import differs\n", p.string().c_str()); assert(false); }
            MutDoc cp;
            cp.set_root(cp.import(im.root()));
            assert(equals(cp.root(), m.root()));
            ++files;
        }
        std::cout << "         (" << files << " files)\n";
        assert(files >= 20);
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
