/**
 * tests/serde.cpp — structs from JSON and back (hyperjson_serde.hpp).
 *   build: make test-serde
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson_serde.hpp"

#include <array>
#include <cassert>
#include <functional>
#include <iostream>

static int g_passed = 0;
#define RUN_TEST(name, ...) do { __VA_ARGS__; ++g_passed; std::cout << "  [PASS] " << name << "\n"; } while (0)

struct User {
    int64_t id = 0;
    std::string name;
    std::optional<std::string> email;
    bool verified = false;
};
struct Tweet {
    uint64_t id = 0;
    std::string text;
    double score = 0;
    std::vector<std::string> tags;
    User user;
    std::map<std::string, int32_t> counts;
    std::array<int, 3> rgb{};
    std::unique_ptr<User> reply_to;
    uint8_t small = 0;
};
HYPERJSON_FIELDS(User, id, name, email, verified)
struct Flat {   // every member kind the flat reader takes
    uint8_t u8 = 0;
    int32_t i32 = 0;
    uint64_t u64 = 0;
    double d = 0;
    float f = 0;
    bool b = false;
    std::string s;
    std::optional<int64_t> oi;
    std::optional<std::string> os;
    std::optional<double> od;
};
HYPERJSON_FIELDS(Flat, u8, i32, u64, d, f, b, s, oi, os, od)
struct Edge {   // the direct reader's cases: declaration order is i, u, b, s, note
    int64_t i = -5;
    uint64_t u = 7;
    bool b = false;
    std::string s;
    std::optional<std::string> note;
    bool operator==(const Edge&) const = default;
};
HYPERJSON_FIELDS(Edge, i, u, b, s, note)
HYPERJSON_FIELDS(Tweet, id, text, score, tags, user, counts, rgb, reply_to, small)

using namespace hyperjson;

int main() {
    std::cout << "=== hyperjson serde tests ===\n";

    RUN_TEST("1. read a nested struct; unknown members are skipped", {
        Tweet t;
        const char* j = R"({"extra":{"deep":[1,2,{"x":null}]},"id":18446744073709551615,"text":"héllo\n","score":2.5,
            "tags":["a","b"],"user":{"id":-7,"name":"ann","email":null,"unknown":[true],"verified":true},
            "counts":{"x":1,"y":-2},"rgb":[1,2,3],"reply_to":{"id":9,"name":"bob","email":"b@x"},"small":255,"tail":1})";
        assert(from_json(j, t) == Error::Ok);
        assert(t.id == UINT64_MAX && t.text == "h\xc3\xa9llo\n" && t.score == 2.5);
        assert(t.tags.size() == 2 && t.tags[1] == "b");
        assert(t.user.id == -7 && t.user.name == "ann" && !t.user.email && t.user.verified);
        assert(t.counts.size() == 2 && t.counts["y"] == -2);
        assert((t.rgb == std::array<int, 3>{1, 2, 3}));
        assert(t.reply_to && t.reply_to->id == 9 && *t.reply_to->email == "b@x");
        assert(t.small == 255);
    });

    RUN_TEST("2. round trip struct -> JSON -> struct -> JSON", {
        Tweet t;
        t.id = 42; t.text = "quote \" and \\ and \x01"; t.score = 0.1; t.tags = {"x", "y", ""};
        t.user = {5, "u", std::string("e@x"), true};
        t.counts = {{"a", 1}, {"b", 2}};
        t.rgb = {7, 8, 9};
        t.reply_to = std::make_unique<User>(User{1, "r", std::nullopt, false});
        const std::string a = to_json(t);
        Tweet u;
        assert(from_json(a, u) == Error::Ok);
        const std::string b = to_json(u);
        assert(a == b);
        assert(u.text == t.text && u.score == t.score && u.user.email == t.user.email && u.counts == t.counts);
        Document d;                                  // the output is valid JSON the tree reads
        assert(d.parse(a) == Error::Ok && d.root()["user"]["name"].as_string() == "u");
        assert(to_json(User{1, "n", std::nullopt, false}) == R"({"id":1,"name":"n","email":null,"verified":false})");
        assert(to_json(User{1, "n", std::nullopt, false}, WriteOptions{2}).find("\n  \"id\": 1") != std::string::npos);
    });

    RUN_TEST("3. type and range errors", {
        User u;
        assert(from_json(R"({"id":"x"})", u) == Error::TypeMismatch);
        assert(from_json(R"({"id":1.5})", u) == Error::TypeMismatch);
        assert(from_json(R"({"name":5})", u) == Error::TypeMismatch);
        assert(from_json(R"({"verified":1})", u) == Error::TypeMismatch);
        assert(from_json(R"({"id":9223372036854775808})", u) == Error::NumberOverflow);
        assert(from_json("[1]", u) == Error::TypeMismatch);
        assert(from_json(R"({"id":)", u) != Error::Ok);
        Tweet t;
        assert(from_json(R"({"small":256})", t) == Error::NumberOverflow);
        assert(from_json(R"({"small":-1})", t) != Error::Ok);
        assert(from_json(R"({"counts":{"a":2147483648}})", t) == Error::NumberOverflow);
        assert(from_json(R"({"rgb":[1,2]})", t) == Error::TypeMismatch);
        assert(from_json(R"({"tags":{}})", t) == Error::TypeMismatch);
    });

    RUN_TEST("4. require_all_fields and deny_unknown_fields", {
        User u;
        SerdeOptions strict;
        strict.require_all_fields = true;
        assert(from_json(R"({"id":1,"name":"a","verified":true})", u, {}, strict) == Error::Ok);   // optional may be absent
        assert(from_json(R"({"id":1,"name":"a"})", u, {}, strict) == Error::KeyNotFound);
        SerdeOptions deny;
        deny.deny_unknown_fields = true;
        assert(from_json(R"({"id":1,"zz":2})", u, {}, deny) == Error::KeyNotFound);
        assert(from_json(R"({"id":1})", u, {}, deny) == Error::Ok);
        User keep{77, "keep", std::nullopt, false};          // a missing member keeps its value
        assert(from_json(R"({"id":3})", keep) == Error::Ok && keep.id == 3 && keep.name == "keep");
    });

    RUN_TEST("5. top-level containers and scalars", {
        std::vector<User> v;
        assert(from_json(R"([{"id":1,"name":"a"},{"id":2,"name":"b"}])", v) == Error::Ok && v.size() == 2 && v[1].name == "b");
        assert(to_json(v) == R"([{"id":1,"name":"a","email":null,"verified":false},{"id":2,"name":"b","email":null,"verified":false}])");
        std::vector<int> n;
        assert(from_json("[1,2,3]", n) == Error::Ok && n.size() == 3);
        double d = 0;
        assert(from_json("1e3", d) == Error::Ok && d == 1000.0);
        std::map<std::string, std::vector<double>> m;
        assert(from_json(R"({"a":[1,2.5],"b":[]})", m) == Error::Ok && m["a"][1] == 2.5 && m["b"].empty());
        std::unordered_map<std::string, std::string> um;
        assert(from_json(R"({"k":"v"})", um) == Error::Ok && um["k"] == "v");
        std::optional<int> o = 5;
        assert(from_json("null", o) == Error::Ok && !o);
        assert(to_json(std::optional<int>{}) == "null" && to_json(true) == "true" && to_json(std::string("é")) == "\"\xc3\xa9\"");
    });

    RUN_TEST("6. duplicate keys: the last one wins; large inputs", {
        User u;
        assert(from_json(R"({"id":1,"id":2})", u) == Error::Ok && u.id == 2);
        std::string big = "[";
        for (int i = 0; i < 20000; ++i) { if (i) big += ','; big += "{\"id\":" + std::to_string(i) + ",\"name\":\"n" + std::to_string(i) + "\",\"email\":\"e@x\",\"pad\":[1,2,3]}"; }
        big += "]";
        std::vector<User> users;
        assert(from_json(big, users) == Error::Ok && users.size() == 20000 && users[19999].name == "n19999" && *users[5].email == "e@x");
    });

    RUN_TEST("7. direct reading matches the tree path on 300,000 generated documents", {
        uint64_t st = 0x2545F4914F6CDD1DULL;
        auto rnd = [&] { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; };
        auto pick = [&](size_t n) { return static_cast<size_t>(rnd() % n); };
        const char* strs[] = {"\"\"", "\"ann\"", "\"a\\nb\"", "\"Jos\xc3\xa9\"", "\"\\u00e9\\ud83d\\ude00\"", "\"q\\\"x\"", "\"\\\\\"", "\"tab\\tz\""};
        const char* nums[] = {"0", "-1", "255", "256", "-129", "127", "2147483648", "9223372036854775807", "9223372036854775808",
                              "18446744073709551615", "18446744073709551616", "-9223372036854775808", "1.5", "-0", "1e3", "0.1", "3.0e-5"};
        const char* other[] = {"true", "false", "null", "[]", "{}", "[1,\"x\",{\"a\":[null]}]", "{\"k\":{\"j\":[1,2,{}]}}"};
        std::function<std::string(int)> value = [&](int depth) -> std::string {
            switch (pick(depth > 2 ? 3 : 6)) {
                case 0: return strs[pick(8)];
                case 1: return nums[pick(17)];
                case 2: return other[pick(7)];
                case 3: { std::string a = "["; for (size_t i = 0, n = pick(4); i < n; ++i) { if (i) a += ','; a += value(depth + 1); } return a + "]"; }
                case 4: { std::string o = "{"; for (size_t i = 0, n = pick(3); i < n; ++i) { if (i) o += ','; o += strs[pick(8)]; o += ':'; o += value(depth + 1); } return o + "}"; }
                default: { std::string o = "{"; const char* k[] = {"\"id\"", "\"name\"", "\"email\"", "\"verified\""}; for (size_t i = 0, n = pick(5); i < n; ++i) { if (i) o += ','; o += k[pick(4)]; o += ':'; o += value(depth + 1); } return o + "}"; }
            }
        };
        const char* keys[] = {"\"id\"", "\"text\"", "\"score\"", "\"tags\"", "\"user\"", "\"counts\"", "\"rgb\"", "\"reply_to\"", "\"small\"", "\"zz\"", "\"\\u0069d\""};
        auto ws = [&] { const char* w[] = {"", "", " ", "\n  ", "\t"}; return std::string(w[pick(5)]); };
        size_t ok = 0, errs = 0;
        for (int it = 0; it < 300000; ++it) {
            std::string j = "{";
            for (size_t i = 0, n = pick(9); i < n; ++i) {
                if (i) j += ',';
                j += ws() + keys[pick(11)] + ws() + ":" + ws();
                const size_t kind = pick(10);
                if (kind == 0) j += "[" + std::string(strs[pick(8)]) + "," + strs[pick(8)] + "]";
                else if (kind == 1) j += "[1,2,3]";
                else if (kind == 2) j += "{\"a\":1,\"b\":-2}";
                else if (kind == 3) j += "{\"id\":7,\"name\":\"u\",\"email\":null}";
                else j += value(0);
                j += ws();
            }
            j += "}";
            if (pick(8) == 0 && !j.empty()) j[pick(j.size())] = "{}[]:,\"\\ 0a-"[pick(13)];   // corruption
            SerdeOptions so;
            so.require_all_fields = pick(6) == 0;
            so.deny_unknown_fields = pick(6) == 0;
            Tweet a, b;
            Document d;
            Error ea = d.parse(j);
            if (ea == Error::Ok) ea = from_value(d.root(), a, so);
            const Error eb = from_json(j, b, {}, so);
            if (ea != eb || (ea == Error::Ok && to_json(a) != to_json(b))) {
                std::fprintf(stderr, "mismatch on %s\n  tree: %s %s\n  direct: %s %s\n", j.c_str(), error_name(ea), to_json(a).c_str(), error_name(eb), to_json(b).c_str());
                std::abort();
            }
            (ea == Error::Ok ? ok : errs)++;
        }
        std::cout << "         (" << ok << " read, " << errs << " rejected, all identical)\n";
        assert(ok > 20000 && errs > 20000);
    });

    RUN_TEST("8. flat structs and vectors of them (the specialized reader) match the tree path on 300,000 documents", {
        static_assert(detail::FlatRoot<Flat>::value && detail::FlatRoot<std::vector<User>>::value && !detail::FlatRoot<Tweet>::value);
        uint64_t st = 0x9E3779B97F4A7C15ULL;
        auto rnd = [&] { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; };
        auto pick = [&](size_t n) { return static_cast<size_t>(rnd() % n); };
        const char* vals[] = {"0", "1", "-1", "255", "256", "-129", "2147483647", "2147483648", "-2147483649", "9223372036854775807",
                              "9223372036854775808", "18446744073709551615", "18446744073709551616", "-0", "1.5", "-2.25e3", "1e400", "3.4e39",
                              "true", "false", "null", "\"\"", "\"ab\"", "\"a\\nb\"", "\"\\u00e9\\ud83d\\ude00\"", "\"Jos\xc3\xa9\"",
                              "[]", "{}", "[1,{\"x\":[null]}]", "{\"k\":{\"j\":[1,2]}}"};
        const char* fkeys[] = {"\"u8\"", "\"i32\"", "\"u64\"", "\"d\"", "\"f\"", "\"b\"", "\"s\"", "\"oi\"", "\"os\"", "\"od\"", "\"zz\"", "\"\\u0073\"",
                               "\"id\"", "\"name\"", "\"email\"", "\"verified\""};
        auto ws = [&] { const char* w[] = {"", "", " ", "\n "}; return std::string(w[pick(4)]); };
        auto object = [&](size_t key_from, size_t key_count) {
            std::string j = "{";
            for (size_t i = 0, n = pick(9); i < n; ++i) {
                if (i) j += ',';
                j += ws() + fkeys[key_from + pick(key_count)] + ws() + ":" + ws() + vals[pick(30)] + ws();
            }
            return j + "}";
        };
        size_t ok = 0, errs = 0;
        auto check = [&](auto& a, auto& b, const std::string& j, const SerdeOptions& so) {
            Document d;
            Error ea = d.parse(j);
            if (ea == Error::Ok) ea = from_value(d.root(), a, so);
            const Error eb = from_json(j, b, {}, so);
            if (ea != eb || (ea == Error::Ok && to_json(a) != to_json(b))) {
                std::fprintf(stderr, "mismatch on %s\n  tree: %s %s\n  flat: %s %s\n", j.c_str(), error_name(ea), to_json(a).c_str(), error_name(eb), to_json(b).c_str());
                std::abort();
            }
            (ea == Error::Ok ? ok : errs)++;
        };
        for (int it = 0; it < 300000; ++it) {
            SerdeOptions so;
            so.require_all_fields = pick(6) == 0;
            so.deny_unknown_fields = pick(6) == 0;
            std::string j;
            const size_t kind = pick(4);
            if (kind == 0) j = object(0, 12);                                         // Flat
            else if (kind == 1) j = object(10, 6);                                    // User
            else {                                                                    // [User...], sometimes not objects
                j = "[";
                for (size_t i = 0, n = pick(4); i < n; ++i) { if (i) j += ','; j += pick(10) ? object(10, 6) : std::string(vals[pick(30)]); }
                j += "]";
                if (pick(10) == 0) j = vals[pick(30)];
            }
            if (pick(8) == 0 && !j.empty()) j[pick(j.size())] = "{}[]:,\"\\ 0a-"[pick(13)];   // corruption
            if (kind == 0) { Flat a, b; check(a, b, j, so); }
            else if (kind == 1) { User a, b; check(a, b, j, so); }
            else { std::vector<User> a, b; check(a, b, j, so); }
        }
        std::cout << "         (" << ok << " read, " << errs << " rejected, all identical)\n";
        assert(ok > 20000 && errs > 20000);
    });

    RUN_TEST("9. the direct flat reader: order, gaps, repeats, escapes, junk in skipped values, limits, truncation", {
        // Every input goes through from_json (the direct reader, then the event reader on failure) and through the
        // event reader alone: same error code, same members.
        auto both = [](std::string_view j, const SerdeOptions& so = {}) {
            Edge a, b;
            const Error ea = from_json(j, a, {}, so);
            const Error eb = detail::from_json_events(j, b, {}, so);
            if (ea != eb || (ea == Error::Ok && !(a == b))) { std::fprintf(stderr, "differs: %.*s\n", int(j.size()), j.data()); std::abort(); }
            if (eb == Error::Ok) {   // and the direct reader itself takes everything the event reader takes (it does not just fall back)
                Edge c;
                detail::InputGuard g(j.data(), j.size());
                if (!detail::read_flat(c, reinterpret_cast<const uint8_t*>(g.data()), j.size(), so, 1024) || !(c == b)) { std::fprintf(stderr, "direct reader declined: %.*s\n", int(j.size()), j.data()); std::abort(); }
            }
            return std::pair{ea, a};
        };
        auto ok = [&](std::string_view j, const SerdeOptions& so = {}) { auto r = both(j, so); assert(r.first == Error::Ok); return r.second; };
        auto bad = [&](std::string_view j, Error want = Error::Ok) {
            auto r = both(j);
            if (r.first == Error::Ok || (want != Error::Ok && r.first != want)) { std::fprintf(stderr, "expected %s, got %s: %.*s\n", error_name(want), error_name(r.first), int(j.size()), j.data()); std::abort(); }
        };

        // a long string that keeps switching between plain text, multi-byte characters and escapes, as a field and as a skipped value
        {
            std::string t;
            for (size_t i = 0; i < 300000; ++i) t += "a\xc3\xa9\\n";
            Edge e = ok("{\"s\":\"" + t + "\",\"skipped\":\"" + t + "\"}");
            assert(e.s.size() == 300000 * 4);
        }

        // in order, out of order, gaps, unknown members anywhere, whitespace everywhere
        { Edge e = ok(R"({"i":1,"u":2,"b":true,"s":"x","note":"n"})"); assert(e.i == 1 && e.u == 2 && e.b && e.s == "x" && e.note == "n"); }
        { Edge e = ok(R"({"note":"n","s":"x","b":true,"u":2,"i":1})"); assert(e.i == 1 && e.u == 2 && e.b && e.s == "x" && e.note == "n"); }
        { Edge e = ok(R"({"i":1,"zz":{"a":[1,{"b":null}]},"u":2,"yy":[],"b":true,"s":"x"})"); assert(e.u == 2 && e.s == "x" && !e.note); }
        { Edge e = ok("{ \"i\" : 1 ,\n\t\"u\"\t:2 , \"b\" :true,\"s\":\"\",\"note\":null }"); assert(e.i == 1 && e.u == 2 && e.b && !e.note); }
        { Edge e = ok(R"({})"); assert(e.i == -5 && e.u == 7); }                    // nothing present: members keep their values
        { Edge e = ok(R"({"u":9})"); assert(e.i == -5 && e.u == 9); }
        { Edge e = ok(R"({"i":1,"u":2,"b":true,"s":"x","extra":1})"); assert(e.s == "x"); }
        // missing optionals and required members
        assert(!ok(R"({"i":1,"u":2,"b":true,"s":"x"})").note);
        { SerdeOptions so; so.require_all_fields = true;
          ok(R"({"s":"x","b":true,"u":2,"i":1})", so);                                // note is optional
          assert(both(R"({"i":1,"u":2,"b":true})", so).first == Error::KeyNotFound);
          assert(both(R"({"i":1,"u":2,"b":true,"s":"x","note":null,"i":3})", so).first == Error::Ok); }
        { SerdeOptions so; so.deny_unknown_fields = true;
          assert(both(R"({"i":1,"x":2})", so).first == Error::KeyNotFound); ok(R"({"i":1,"s":"y"})", so); }
        // duplicate keys: the last one wins, also after an out-of-order drop
        assert(ok(R"({"i":1,"i":2})").i == 2);
        assert(ok(R"({"i":1,"u":3,"i":2,"u":4})").u == 4);
        assert(!ok(R"({"note":"a","note":null})").note && ok(R"({"note":null,"note":"a"})").note == "a");
        assert(ok(R"({"s":"first","s":"second"})").s == "second");
        // escaped keys and values
        assert(ok(R"({"i":5,"s":"é\n😀","note":"q"})").i == 5);
        assert(ok(R"({"s":"a\"b\\c\/d\b\f\n\r\tA"})").s == "a\"b\\c/d\b\f\n\r\tA");
        assert(ok(R"({"i\u0000":1,"i":2})").i == 2);                           // a key that only starts like "i"
        bad(R"({"s":"\ud83d"})"); bad(R"({"s":"\ude00"})"); bad(R"({"s":"\ud83dA"})"); bad(R"({"s":"\x"})"); bad(R"({"s":"\u12"})");
        bad(R"({"\ud83d":1})");
        // skipped (unknown) values are validated in full: invalid UTF-8, control characters, bad numbers, bad literals, bad nesting
        bad("{\"i\":1,\"x\":{\"k\":[\"\xff\"]},\"u\":2}");
        bad("{\"i\":1,\"x\":[\"\xc3(\"]}");
        bad("{\"i\":1,\"x\":[\"\xe2\x82\"]}");
        bad("{\"i\":1,\"x\":{\"\xc0\xaf\":1}}");
        bad("{\"i\":1,\"x\":[\"\xed\xa0\x80\"]}");                                  // an encoded surrogate
        bad("{\"i\":1,\"x\":{\"a\":\"\xf4\x90\x80\x80\"}}");                        // past U+10FFFF
        bad("{\"i\":1,\"x\":[\"a\tb\"]}");
        bad(R"({"i":1,"x":[01]})"); bad(R"({"i":1,"x":[1.]})"); bad(R"({"i":1,"x":[.5]})"); bad(R"({"i":1,"x":[-]})"); bad(R"({"i":1,"x":[1e]})");
        bad(R"({"i":1,"x":[+1]})"); bad(R"({"i":1,"x":[tru]})"); bad(R"({"i":1,"x":[nul]})"); bad(R"({"i":1,"x":[truex]})");
        bad(R"({"i":1,"x":[1e400]})", Error::NumberOverflow); bad(R"({"i":1,"x":[-1e400]})", Error::NumberOverflow);   // a double overflow is an error even when skipped
        bad("{\"i\":1,\"x\":[1" + std::string(400, '0') + "]}", Error::NumberOverflow);
        ok(R"({"i":1,"x":[1e-400,1E+2,0.5e1,-0,-0.0,0e0,123456789012345678901234567890]})");
        bad(R"({"i":1,"x":[1 2]})"); bad(R"({"i":1,"x":{"a" 1}})"); bad(R"({"i":1,"x":{1:2}})"); bad(R"({"i":1,"x":[}]})"); bad(R"({"i":1,"x":{]})");
        bad(R"({"i":1,"x":[1,2})"); bad(R"({"i":1,"x":{"a":1])"); bad(R"({"i":1,"x":"unterminated})");
        // trailing commas and other punctuation errors
        bad(R"({"i":1,})"); bad(R"({"i":1,"u":2,})"); bad(R"({,"i":1})"); bad(R"({"i":1,,"u":2})"); bad(R"({"i":1 "u":2})"); bad(R"({"i" 1})");
        bad(R"({"i":1,"x":[1,]})"); bad(R"({"i":1,"x":{"a":1,}})"); bad(R"({"i":1,"x":[,1]})"); bad(R"({"x":[1,2,],"i":1})");
        bad(R"({"i":,"u":2})"); bad(R"({"i":})"); bad(R"({"i":1}})"); bad(R"({"i":1} x)"); bad(R"({"i":1}{"i":2})"); bad(R"({)"); bad(""); bad("   ");
        bad(R"([{"i":1},])"); bad(R"([,{"i":1}])"); bad(R"([{"i":1}{"i":2}])");
        // integer limits
        assert(ok(R"({"i":-9223372036854775808})").i == INT64_MIN);
        assert(ok(R"({"i":9223372036854775807})").i == INT64_MAX);
        assert(ok(R"({"u":18446744073709551615})").u == UINT64_MAX);
        assert(ok(R"({"u":0,"i":0})").u == 0);
        bad(R"({"i":-9223372036854775809})", Error::TypeMismatch);   // below INT64_MIN the tree holds a double
        bad(R"({"i":9223372036854775808})", Error::NumberOverflow);
        bad(R"({"i":18446744073709551615})", Error::NumberOverflow);
        bad(R"({"u":18446744073709551616})", Error::TypeMismatch);   // above UINT64_MAX it is a double
        bad(R"({"u":-1})", Error::NumberOverflow);
        bad(R"({"u":99999999999999999999999})");
        bad(R"({"i":-0})", Error::TypeMismatch); bad(R"({"i":1.0})", Error::TypeMismatch); bad(R"({"i":1e2})", Error::TypeMismatch);
        bad(R"({"i":01})"); bad(R"({"i":-})"); bad(R"({"i":"1"})", Error::TypeMismatch); bad(R"({"b":1})", Error::TypeMismatch); bad(R"({"s":null})", Error::TypeMismatch);
        // a vector of structs, and where the text ends
        {
            std::vector<Edge> v;
            assert(from_json(R"([{"i":1},{"u":2,"i":3,"s":"a"}, {} ,{"note":"n"}])", v) == Error::Ok && v.size() == 4 && v[1].i == 3 && v[3].note == "n");
            assert(from_json("[]", v) == Error::Ok && v.empty());
            assert(from_json(" [ ] ", v) == Error::Ok && v.empty());
            assert(from_json(R"([1])", v) != Error::Ok && from_json(R"({"i":1})", v) != Error::Ok && from_json(R"([{"i":1}] x)", v) != Error::Ok);
            std::vector<Edge> w;   // the vector is rebuilt from scratch each time
            for (int k = 0; k < 3; ++k) assert(from_json(R"([{"i":7},{"i":8}])", w) == Error::Ok && w.size() == 2);
        }
        // truncation: the bytes after the view are junk that looks like closers; no prefix may read them as part of the document
        {
            const std::string docs[] = {R"({"i":1,"u":2,"b":true,"s":"x\n","note":null,"z":[1,{"a":2}]})", R"({"z":{"a":[1,2]},"i":-1,"s":"é"})",
                                        R"([{"i":1,"s":"a"},{"u":2,"zz":[3]},{"note":"q"}])", R"([ { "i" : 1 } , { "s" : "a" } ])"};
            size_t checked = 0;
            for (const std::string& d : docs) {
                const bool vec = d[0] == '[';
                const std::string buf = d + std::string(128, '}') + std::string(128, ']');   // readable junk after every prefix
                for (size_t n = 0; n <= d.size(); ++n) {
                    const std::string_view j(buf.data(), n);
                    Error ea, eb;
                    if (vec) { std::vector<Edge> a, b; ea = from_json(j, a); eb = detail::from_json_events(j, b, {}, {}); assert(ea != Error::Ok || a == b); }
                    else { Edge a, b; ea = from_json(j, a); eb = detail::from_json_events(j, b, {}, {}); assert(ea != Error::Ok || a == b); }
                    assert(ea == eb);
                    assert((ea == Error::Ok) == (n == d.size()));
                    ++checked;
                }
            }
            assert(checked > 150);
        }
        // nesting: skipped containers obey Options::max_depth like the event reader
        for (size_t depth : {size_t(1), size_t(2), size_t(3), size_t(50), size_t(1024), size_t(1025), size_t(5000)}) {
            std::string j = R"({"i":1,"x":)" + std::string(depth, '[') + std::string(depth, ']') + "}";
            for (size_t md : {size_t(1), size_t(2), size_t(10), size_t(1024), size_t(100000)}) {
                Options o; o.max_depth = md;
                Edge a, b;
                assert(from_json(j, a, o) == detail::from_json_events(j, b, o, {}));
            }
        }
        // generated in-order and shuffled documents against the event reader
        {
            uint64_t st = 0x2545F4914F6CDD1DULL;
            auto rnd = [&](size_t n) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return static_cast<size_t>(st % n); };
            const std::string members[] = {R"("i":-12)", R"("u":340)", R"("b":false)", R"("s":"hello wörld")", R"("note":"n")", R"("note":null)", R"("junk":{"a":[1,2,{"b":"c"}]})"};
            for (int it = 0; it < 20000; ++it) {
                std::string j = rnd(2) ? "[" : "";
                const bool vec = !j.empty();
                for (size_t e = 0, ne = vec ? 1 + rnd(3) : 1; e < ne; ++e) {
                    if (e) j += ',';
                    j += '{';
                    size_t order[7] = {0, 1, 2, 3, 4, 6, 5};   // note, then junk, usually in order
                    if (rnd(3) == 0) for (size_t k = 6; k > 0; --k) std::swap(order[k], order[rnd(k + 1)]);
                    bool first = true;
                    for (size_t k = 0; k < 7; ++k) if (rnd(5)) { if (!first) j += ','; first = false; j += members[order[k]]; }
                    j += '}';
                }
                if (vec) j += ']';
                if (rnd(10) == 0) j.erase(rnd(j.size()), 1);
                if (vec) { std::vector<Edge> a, b; assert(from_json(j, a) == detail::from_json_events(j, b, {}, {})); }
                else {
                    Edge a, b, c;
                    const Error ea = from_json(j, a);
                    assert(ea == detail::from_json_events(j, b, {}, {}) && (ea != Error::Ok || a == b));
                    detail::InputGuard g(j.data(), j.size());
                    assert((ea == Error::Ok) == detail::read_flat(c, reinterpret_cast<const uint8_t*>(g.data()), j.size(), {}, 1024));
                }
            }
        }
    });

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
