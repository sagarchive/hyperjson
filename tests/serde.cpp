/**
 * tests/serde.cpp — structs from JSON and back (hyperjson_serde.hpp).
 *   build: make test-serde
 */
#undef NDEBUG  // the checks are asserts with side effects: keep them in release builds
#include "hyperjson/hyperjson_serde.hpp"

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

    std::cout << "\nALL " << g_passed << " TESTS PASSED!\n";
    return 0;
}
