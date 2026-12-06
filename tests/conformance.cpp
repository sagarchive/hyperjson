/**
 * tests/conformance.cpp — runs JSONTestSuite (nst/JSONTestSuite, test_parsing/) through
 * hyperjson::validate(): y_* must be accepted, n_* rejected; i_* are reported only.
 * Build/run: make conformance   (after `make fetch-real`, which also fetches the suite)
 */
#include "hyperjson/hyperjson.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "third_party/jsontestsuite";
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(dir)) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    hyperjson::Parser parser;
    int fails = 0, y = 0, n = 0, i_acc = 0, i_rej = 0;
    for (const auto& path : files) {
        const std::string name = path.filename().string();
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        hyperjson::PaddedBuffer buf(ss.str());
        const hyperjson::Error e = hyperjson::validate(parser, buf);
        const bool ok = (e == hyperjson::Error::Ok);
        if (name[0] == 'y') { ++y; if (!ok) { ++fails; std::printf("FAIL (rejected valid)   %-50s %s\n", name.c_str(), hyperjson::error_name(e)); } }
        else if (name[0] == 'n') { ++n; if (ok) { ++fails; std::printf("FAIL (accepted invalid) %s\n", name.c_str()); } }
        else (ok ? i_acc : i_rej)++;
    }
    std::printf("\nJSONTestSuite: %d y_ + %d n_ files, %d failures; i_ files: %d accepted, %d rejected\n", y, n, fails, i_acc, i_rej);
    return fails ? 1 : 0;
}
