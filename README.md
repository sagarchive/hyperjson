# hyperjson

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-informational.svg)](#requirements)
[![Header-only](https://img.shields.io/badge/header--only-yes-informational.svg)](#installation)

A header-only C++20 JSON library built on SIMD. It validates, parses into a tree or into your own
structs, answers path queries without building anything, edits JSON text in place, writes JSON,
and reads NDJSON on all cores. Kernels for ARM64 NEON, x86-64 AVX-512, AVX2 and SSE4.2, with a
portable fallback.

[Documentation site](https://sagarchive.github.io/hyperjson/) ·
[Benchmarks](docs/benchmarks.md)

## Contents

- [Features](#features)
- [Requirements](#requirements)
- [Installation](#installation)
- [Quick start](#quick-start)
- [Usage](#usage)
- [Performance](#performance)
- [Correctness](#correctness)
- [Platform support](#platform-support)
- [Limitations](#limitations)
- [How it works](#how-it-works)
- [Building and testing](#building-and-testing)
- [Repository layout](#repository-layout)
- [License](#license)

## Features

| Area | Header | What you get |
| --- | --- | --- |
| Validation and SAX | `hyperjson.hpp` | Exact RFC 8259 validation; error offset, line and column; a SAX visitor with typed numbers (`int64`, `uint64`, `double`) and escape flags; configurable depth; inputs over 4 GiB |
| Queries and extraction | `hyperjson.hpp`, `hyperjson_parallel.hpp` | `query_path` and field extraction in one pass with no tree; multi-core extraction on a single document |
| Tree | `hyperjson_dom.hpp` | Compact tape of 8-byte words, lazy decoding of escaped strings, JSON Pointer, optional hash index for large objects, exact 64-bit integers |
| Writer | `hyperjson_write.hpp` | Shortest round-trip doubles (Dragonbox), compact and pretty output, escape options, a streaming `Writer` |
| Mutable tree and patching | `hyperjson_mut.hpp` | `MutDoc`, RFC 6902 JSON Patch, RFC 7396 Merge Patch, structural equality |
| Text editing | `hyperjson_edit.hpp` | `Editor` changes values at JSON Pointers by splicing the original text; untouched bytes are preserved |
| Streams | `hyperjson_stream.hpp` | Concatenated documents, multi-core NDJSON, a push parser fed in arbitrary chunks |
| Struct mapping | `hyperjson_serde.hpp` | `HYPERJSON_FIELDS(T, a, b)`, `from_json`, `to_json`; reads straight from the parser with no tree |
| Lenient input | `Options` | Comments, trailing commas, NaN and Infinity, invalid UTF-8 in strings; off by default and free when off |
| C and Python | `hyperjson_c.h`, `bindings/python/` | A C interface built as a shared library, and a ctypes binding over it |

## Requirements

- A C++20 compiler. CI builds with GCC 12 and 13, Clang 18, MSVC 2022 and clang-cl; development
  uses Apple Clang.
- No dependencies. The test suites and benchmarks download their own (`make fetch-real`).
- The SIMD kernel is chosen at compile time from the compiler flags. On x86-64, pass the
  instruction set you target (`-march=native`, or `-mavx2 -mpclmul`); without it the SSE4.2 or
  portable kernel is used. `-DHYPERJSON_FORCE_SCALAR` selects the portable kernel on any CPU.

## Installation

Header-only: add `include/` to your include path.

With CMake, as a subdirectory or as an installed package:

```cmake
add_subdirectory(hyperjson)          # or: find_package(hyperjson REQUIRED)
target_link_libraries(app PRIVATE hyperjson::hyperjson)
```

`cmake --install` also provides `hyperjson.pc` for pkg-config. Port skeletons for vcpkg and Conan
are in `packaging/`; they have not been published.

## Quick start

```cpp
#include <hyperjson/hyperjson_dom.hpp>
#include <iostream>

int main() {
    hyperjson::Document doc;
    if (doc.parse(R"({"user":{"name":"ann"},"tags":["a","b"]})") != hyperjson::Error::Ok) return 1;
    std::cout << doc.root()["user"]["name"].as_string() << '\n';   // ann
    std::cout << doc.root()["tags"].size() << '\n';                 // 2
}
```

```bash
c++ -std=c++20 -O3 -march=native -Ihyperjson/include app.cpp -o app
```

## Usage

| Task | API | Header |
| --- | --- | --- |
| Check that text is valid JSON | `validate(text)`; `explain(text)` for the first error's position | `hyperjson.hpp` |
| Pull a few values out of large input | `query_path`, `fused_for_each_field` (`_parallel` for all cores) | `hyperjson.hpp`, `hyperjson_parallel.hpp` |
| Visit every value without a tree | `parse_sax` with a visitor | `hyperjson.hpp` |
| Read, navigate and serialize | `Document`, `Value` | `hyperjson_dom.hpp` |
| Build or patch a document | `MutDoc`, `apply_patch`, `merge_patch` | `hyperjson_mut.hpp` |
| Change a value and keep every other byte | `Editor` | `hyperjson_edit.hpp` |
| Process NDJSON or chunked input | `parse_ndjson_parallel`, `PushParser` | `hyperjson_stream.hpp` |
| Read into your own structs | `HYPERJSON_FIELDS`, `from_json`, `to_json` | `hyperjson_serde.hpp` |

```cpp
#include <hyperjson/hyperjson_dom.hpp>
#include <hyperjson/hyperjson_edit.hpp>
#include <hyperjson/hyperjson_serde.hpp>

// Tree
hyperjson::Document doc;
if (doc.parse(text) == hyperjson::Error::Ok) {
    int64_t n = doc.root()["statuses"][0]["retweet_count"].as_int64();
    std::string compact = doc.root().to_string();
    hyperjson::WriteOptions pretty;
    pretty.indent = 2;
    std::string indented = doc.root().to_string(pretty);
}

// Where and why the text is invalid
hyperjson::ErrorInfo e = hyperjson::explain(text);   // e.offset, e.line, e.column, e.message

// One pass, no tree: every value of a key, at any depth
hyperjson::PaddedBuffer buf(text);
hyperjson::Parser parser;
uint64_t sum = 0;
parser.fused_for_each_field(buf, "retweet_count", [&](const char* v) {
    uint64_t x = 0;
    hyperjson::detail::parse_u64_fast(v, x);
    sum += x;
});

// Edit the text in place
hyperjson::Editor ed;
ed.open(text);
ed.replace("/user/name", "\"new\"");
std::string patched;
ed.apply(patched);

// Structs
struct User { int64_t id; std::string name; std::optional<std::string> email; };
HYPERJSON_FIELDS(User, id, name, email)

User u;
hyperjson::from_json(R"({"id":1,"name":"ann","extra":[1,2]})", u);   // unknown members are skipped
std::string s = hyperjson::to_json(u);
```

`parse_sax(std::string_view, visitor)` parses a `string_view` in place when the 64 bytes after it
are certainly readable, and copies it otherwise; a `PaddedBuffer` avoids the copy. The C and
Python interfaces are documented in `include/hyperjson/hyperjson_c.h` and
`bindings/python/hyperjson.py`.

## Performance

Measured on Apple silicon (NEON) with Apple Clang, `-O3 -march=native`, against simdjson 3.10.1 and
yyjson 0.10.0 built the same way. Throughput is GB/s of input; higher is better. The comparisons
with yyjson for tree building, serialization and struct mapping come from paired, interleaved
measurements with confidence intervals (`make bench-paired`). The method, every workload with
its ratio, and the limits of the comparison are in [docs/benchmarks.md](docs/benchmarks.md).

**Ahead**

| Workload | simdjson | yyjson | hyperjson | vs. best other |
| --- | ---: | ---: | ---: | ---: |
| Extract every `retweet_count`, 40 MB, all 10 cores | 4.31 | 3.06 | **67.75** | 15.7× |
| Same, one core | 4.31 | 3.06 | **15.63** | 3.6× |
| Path query `statuses[*].retweet_count`, twitter.json | 6.94 | 5.10 | **12.16** | 1.75× |
| Visit every value, twitter.json | 4.39 | 4.41 | **6.93** | 1.57× |
| Visit every value, canada.json | 1.26 | 1.84 | **2.58** | 1.40× |
| Parse and walk one 110-byte message | 106 ns | 121 ns | **65 ns** | 1.63× |
| NDJSON, 1.2M documents, 10 cores | 4.86 | 2.35 | **23.09** | 4.7× |
| Read, 4 pointer edits, write, twitter.json (trusted input) | n/a | 2.22 | **5.29** | 2.38× |
| Read, 4 pointer edits, write, twitter.json (validating `Editor` / `MutDoc + JSON Patch`) | n/a | 2.22 | **2.59 / 2.54** | 1.17× / 1.14× |
| Build a tree, strings_escape_heavy.json | 0.59 | 0.31 | **1.13** | 1.92× |
| Build a tree, gsoc-2018.json | 5.69 | 5.38 | **10.02** | 1.76× |
| Build a tree, citm_catalog.json | 5.44 | 5.49 | **7.61** | 1.39× |
| Build a tree, github_events.json | 5.01 | 5.29 | **7.05** | 1.33× |
| Build a tree, update-center.json | 4.14 | 4.41 | **5.97** | 1.35× |
| Build a tree, canada.json | 1.78 | 2.23 | **2.74** | 1.23× |
| Build a tree, twitter.json | 4.67 | 5.15 | **6.09** | 1.18× |
| Build a tree, records.json | 2.18 | 2.99 | **3.49** | 1.17× |
| Build a tree, tiny_objects.json (`{"a":0}` repeated) | 1.37 | 2.26 | **2.66** | 1.18× |
| Build a tree, mesh.json | 1.75 | 1.94 | **2.14** | 1.10× |
| Serialize a tree, strings_escape_heavy.json | 0.46 | 0.37 | **2.67** | 5.80× |
| Serialize a tree, gsoc-2018.json | 1.06 | 6.93 | **19.46** | 2.81× |
| Serialize a tree, update-center.json | 1.66 | 7.62 | **14.92** | 1.96× |
| Serialize a tree, twitter.json | 2.12 | 9.05 | **16.57** | 1.83× |
| Serialize a tree, mesh.json | 0.51 | 2.24 | **3.48** | 1.55× |
| Serialize a tree, github_events.json | 1.93 | 10.32 | **15.35** | 1.49× |
| Serialize a tree, records.json | 0.95 | 4.28 | **5.82** | 1.36× |
| Serialize a tree, canada.json | 0.53 | 1.67 | **2.17** | 1.30× |
| Serialize a tree, tiny_objects.json (`{"a":0}` repeated) | 0.88 | 2.87 | **3.57** | 1.24× |
| Serialize a tree, citm_catalog.json | 4.63 | 18.43 | **21.80** | 1.18× |
| Struct mapping, 10 MB of records (`from_json` against a yyjson read plus a hand-written copy; 1.61× in the portable build) | n/a | 2.02 | **3.10** | 1.55× |

All 21 paired workloads clear 1.08× against yyjson in both the SIMD build (1.10× to 7.25×,
geomean 1.58×) and the portable `-DHYPERJSON_FORCE_SCALAR` build (1.09× to 8.10×, geomean
1.48×), and stay at or above 1.07× across all eight code-layout builds of `make bench-layout`.

Pretty-printing (4-space indent, against yyjson's pretty writer in `bench_dom`, not paired)
is ahead on every fixture: strings_escape_heavy.json (7.1×), gsoc-2018.json (3.0×),
update-center.json (2.58×), twitter.json (2.29×), github_events.json (1.80×), citm_catalog.json (1.73×),
canada.json (1.71×), mesh.json (1.62×), records.json (1.58×), and tiny_objects.json (1.42×).

For tree building, hyperjson starts in a single-pass parser that scans strings in 8-byte SWAR words
with predicted bit-test exits, skips indentation via overlapping 8-byte checks from nesting depth,
and validates 3-byte UTF-8 runs 24 bytes at a time. When escape density is high (such as
`strings_escape_heavy.json`), SIMD builds hand the document to the staged SIMD parser; portable
builds and non-Apple NEON stay on the single-pass path.

x86-64 throughput is not reported: GitHub's runners are too noisy for paired measurements.

## Correctness

| Check | Result |
| --- | --- |
| Unit suites: core, writer, tree, mutable tree and patch, editor, streams, struct mapping, C interface | Pass on NEON, portable, SSE4.2, AVX2 and AVX-512, and under ASan and UBSan |
| [JSONTestSuite](https://github.com/nst/JSONTestSuite) | 95/95 valid inputs accepted, 188/188 invalid rejected; of 35 implementation-defined files, 6 accepted |
| JSON Patch test suites and RFC 7396 vectors | 108 + 15 cases pass, including all-or-nothing failure |
| Differential fuzzing against yyjson (libFuzzer, ASan, UBSan) | 215M+ inputs, no disagreement in accept/reject, SAX events, numbers, decoded strings or error positions |
| Four-parser oracle: hyperjson, yyjson, simdjson, serde_json | Agree on validity except the documented differences below |
| Number parsing against `strtod`, bit for bit | 9.7M inputs, plus 1M short decimals on every test run; no difference |
| Shortest doubles against `std::to_chars` | 63M doubles, no difference |
| z3 proofs (`make prove`) | Quoted-string mask, escape carry, prefix XOR, the stage 1 block function, digit counting and three integer reciprocals, for all 64-bit inputs |
| Exhaustive checks (`make exhaustive`) | All 10^8 eight-digit strings, every integer below 10^8, 66M UTF-8 sequence placements |
| ThreadSanitizer on the thread pool | No races |

Documented differences: `-0` reads as the double `-0.0` (yyjson reads integer 0); `1e999` and a
leading byte order mark are handled differently by some of the oracle parsers; in lenient mode a
NUL byte inside a comment ends the comment in yyjson but not in hyperjson.

## Platform support

GitHub Actions builds and runs every suite on Linux x86-64 (GCC 13 and Clang 18, with ASan and
UBSan), Linux arm64, the SSE4.2, AVX2 and AVX-512 tiers with real instructions (AVX-512 when the
runner's CPU has it), Windows through CMake and CTest (MSVC x64 SSE and AVX2, MSVC ARM64,
clang-cl), and big-endian s390x under QEMU, together with the fuzzers and the z3 proofs.
Development and all benchmarks are on macOS arm64.

## Limitations

- No runtime CPU dispatch: the kernel is fixed by the compile flags.
- No WebAssembly build has been tested.
- A full-document parse reads to the end of its input; there is no option to stop after the
  first complete value (yyjson's `YYJSON_READ_STOP_WHEN_DONE`). `parse_sax_many` reads
  concatenated documents.
- Validation scope differs by entry point:

| Entry point | What is validated |
| --- | --- |
| `validate()`, `parse_sax()`, `Document::parse()`, `from_json()` | The whole document against RFC 8259: grammar, numbers, escapes, surrogates, control characters, UTF-8, nesting depth |
| `query_path()` | Strings, UTF-8 and bracket balance, not the full grammar |
| `scan()` with `Cursor` | Strings and UTF-8 at scan time; grammar along the path the cursor visits |
| `fused_for_each_field*()` | Strings and UTF-8 |
| `Editor::open(json, false)` | Strings and UTF-8, then grammar along each edited path; for text you produced yourself |

Keys in `query_path` and the extraction functions compare as raw bytes (escapes are not decoded).

## How it works

Stage 1 turns each 64-byte block into bit masks with SIMD compares: quotes, backslashes,
structural characters, and the bytes inside strings (a prefix XOR of the unescaped quotes, after
Langdale and Lemire, 2019). The parser runs the RFC 8259 grammar as a direct-threaded automaton
over those bits, one block behind stage 1, without writing an index. Queries and field
extraction work on the masks directly and skip subtrees that cannot match. Across cores, each
chunk is scanned under both answers to "does it start inside a string?", and a prefix XOR over
the chunks picks the right one.

Numbers are parsed with Clinger's fast path for short decimals and Eisel-Lemire otherwise, eight
digits at a time with SWAR arithmetic. UTF-8 is validated with the Keiser-Lemire algorithm on
every SIMD tier. Doubles are written with Dragonbox, with the digits built in registers.

The tree is a tape of 8-byte words. Strings without escapes point into the input; strings with
escapes are decoded on first read, safely from several threads. For inputs up to 32 MB the tape
is allocated once at its worst-case size, so building it checks no capacity.

References: Langdale and Lemire, *Parsing Gigabytes of JSON per Second* (VLDB Journal, 2019);
Keiser and Lemire, *Validating UTF-8 in Less Than One Instruction per Byte* (SPE, 2021); Lemire,
*Number Parsing at a Gigabyte per Second* (SPE, 2021); Li et al., *Mison* (VLDB, 2017); Jiang and
Zhao, *JSONSki* (ASPLOS, 2022); Jeon, *Dragonbox* (2020).

## Building and testing

```bash
make fetch-real        # pinned simdjson, yyjson, SIMDe, test suites and corpora
make test              # all suites on the native kernel
make test-portable test-sse test-simde-avx2 test-simde-avx512 test-asan
make conformance exhaustive prove
make lib test-python   # C interface as a shared library, Python tests
make fuzz-standalone   # make fuzz-oracle additionally needs cargo
make bench-all         # throughput benchmarks
make bench-paired      # the paired comparison with yyjson behind the tables above
```

Build outputs go to `build/`. With CMake, `-DHYPERJSON_BUILD_TESTS=ON
-DHYPERJSON_MARCH="-march=native"` builds and registers the suites for CTest.

## Repository layout

| Path | Contents |
| --- | --- |
| `include/hyperjson/` | The library headers and the C interface header |
| `src/` | The C interface implementation |
| `bindings/python/` | Python binding |
| `tests/` | Test suites, JSONTestSuite conformance, the C interface test, z3 proofs and exhaustive checks |
| `fuzz/` | Fuzz targets, the standalone driver, the serde_json oracle (Rust) |
| `bench/` | Benchmarks, corpus generator and the sonic-rs comparison |
| `docs/` | Documentation site and benchmark method and results |
| `tools/` | Benchmark statistics and table generators |
| `cmake/`, `packaging/` | CMake package files, vcpkg and Conan skeletons |

## License

MIT. See [LICENSE](LICENSE).
