/**
 * Standalone driver for the differential fuzz target: runs LLVMFuzzerTestOneInput on
 * JSON-aware mutations of a seed corpus, with no libFuzzer runtime. It exists so the same
 * oracle comparison can run in builds libFuzzer cannot (x86 under Rosetta, SIMDe-emulated
 * AVX2/AVX-512, scalar, ...). It has no coverage feedback; the mutations are what find bugs.
 *
 *   standalone_fuzz <corpus dir>... [-n iterations] [-seed s] [-max_len n]
 *
 * A mismatch aborts inside the target and prints the offending input.
 */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace {
uint64_t g_state = 0x9E3779B97F4A7C15ULL;
uint64_t rnd() { g_state ^= g_state << 13; g_state ^= g_state >> 7; g_state ^= g_state << 17; return g_state; }
size_t below(size_t n) { return n ? static_cast<size_t>(rnd() % n) : 0; }

const char* const kTokens[] = {
    "\"", "\\", "\\u", "\\uD83D", "\\uDE00", "\\uD83D\\uDE00", "\\u00e9", "\\n", "\\\"", "\\\\", "\\/", "\\x",
    "{", "}", "[", "]", ",", ":", ":", ",", "0", "1", "9", "-", "-0", ".", "e", "E", "e+", "e-", "+", "0.5",
    "1.5e300", "123456789012345678901234567890", "1e-400", "true", "false", "null", "tru", "nul", " ", "\n", "\t",
    "\r", "\x01", "\x1f", "\x7f", "\x80", "\xbf", "\xc0\x80", "\xc3\xa9", "\xe2\x82\xac", "\xf0\x9f\x98\x80",
    "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xef\xbb\xbf", "\"a\"", "\"a\":", "{\"a\":", "[1,", "\"ab\":1", "NaN", "Infinity", "-Infinity", "inf", "-inf", "+inf", "nan", "-NaN", "INF", "infinit", "/*", "*/", "/**/", "//", "// c\n", "/", "/* x */", "[1,]", "{\"a\":1,}", ",]", ",}",
};

void mutate(std::string& s, const std::vector<std::string>& corpus, size_t max_len) {
    const int steps = 1 + static_cast<int>(below(4));
    for (int k = 0; k < steps; ++k) {
        switch (below(11)) {
            case 0: if (!s.empty()) s[below(s.size())] ^= static_cast<char>(1u << below(8)); break;
            case 1: if (!s.empty()) s[below(s.size())] = static_cast<char>(rnd()); break;
            case 2: s.insert(below(s.size() + 1), kTokens[below(sizeof kTokens / sizeof *kTokens)]); break;
            case 3: if (!s.empty()) { size_t a = below(s.size()), n = 1 + below(std::min<size_t>(16, s.size() - a)); s.erase(a, n); } break;
            case 4: if (!s.empty()) { size_t a = below(s.size()), n = 1 + below(std::min<size_t>(32, s.size() - a)); s.insert(below(s.size() + 1), s.substr(a, n)); } break;
            case 5: s.insert(below(s.size() + 1), std::string(1 + below(70), ' ')); break;  // shifts 64-byte block boundaries
            case 6: if (!corpus.empty()) { const std::string& o = corpus[below(corpus.size())]; if (!o.empty()) { size_t a = below(o.size()), n = 1 + below(std::min<size_t>(64, o.size() - a)); s.insert(below(s.size() + 1), o.substr(a, n)); } } break;
            case 7: if (!s.empty()) s.resize(below(s.size())); break;
            case 8: {  // a run of one structural byte
                static const char run[] = "\"\\{}[],:0 ";
                s.insert(below(s.size() + 1), std::string(1 + below(130), run[below(sizeof run - 1)]));
                break;
            }
            case 9: if (!s.empty()) {  // overwrite a digit run with another number
                size_t a = below(s.size());
                while (a < s.size() && (s[a] < '0' || s[a] > '9')) ++a;
                if (a < s.size()) { size_t b = a; while (b < s.size() && s[b] >= '0' && s[b] <= '9') ++b; std::string n; for (size_t i = 0, c = 1 + below(22); i < c; ++i) n += static_cast<char>('0' + below(10)); if (rnd() & 1) n.insert(1 + below(n.size()), "."); if (rnd() & 1) n += (rnd() & 1 ? "e" : "E") + std::to_string(static_cast<int>(below(700)) - 350); s.replace(a, b - a, n); }
            } break;
            case 10: if (s.size() >= 2) std::swap(s[below(s.size())], s[below(s.size())]); break;
        }
    }
    if (s.size() > max_len) s.resize(max_len);
}
}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> corpus;
    size_t iterations = 200000, max_len = 4096;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-n" && i + 1 < argc) iterations = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "-seed" && i + 1 < argc) g_state ^= std::strtoull(argv[++i], nullptr, 10) * 0xD1B54A32D192ED03ULL, rnd();
        else if (a == "-max_len" && i + 1 < argc) max_len = std::strtoull(argv[++i], nullptr, 10);
        else if (std::filesystem::is_directory(a)) {
            for (const auto& e : std::filesystem::directory_iterator(a)) {
                if (!e.is_regular_file()) continue;
                std::ifstream f(e.path(), std::ios::binary);
                std::string c((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                if (c.size() <= max_len) corpus.push_back(std::move(c));
            }
        }
    }
    if (corpus.empty()) corpus.push_back("{\"a\":[1,2.5,\"x\"],\"b\":null}");
    for (const auto& c : corpus) LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t*>(c.data()), c.size());
    for (size_t it = 0; it < iterations; ++it) {
        std::string s = corpus[below(corpus.size())];
        mutate(s, corpus, max_len);
        LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t*>(s.data()), s.size());
        if (it % 50000 == 49999) { std::fprintf(stderr, "  %zu / %zu\n", it + 1, iterations); }
    }
    std::printf("standalone_fuzz: %zu seeds + %zu mutated inputs, no mismatch\n", corpus.size(), iterations);
    return 0;
}
