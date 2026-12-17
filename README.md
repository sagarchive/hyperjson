# hyperjson

[![ci](https://github.com/sagarchive/hyperjson/actions/workflows/ci.yml/badge.svg)](https://github.com/sagarchive/hyperjson/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-informational.svg)](#requirements)
[![Header-only](https://img.shields.io/badge/header--only-yes-informational.svg)](#installation)

A header-only C++20 JSON library built on SIMD. It validates, parses into a tree or into your own
structs, answers path queries without building anything, edits JSON text in place, writes JSON,
and reads NDJSON on all cores. Kernels for ARM64 NEON, x86-64 AVX-512, AVX2 and SSE4.2, with a
portable fallback.

[Documentation site](https://sagarchive.github.io/hyperjson/) ·
[Benchmarks](docs/benchmarks.md) · [About](#about) · [Contributing](#contributing)

<p align="center">
  <img src="docs/img/speedup.svg" alt="hyperjson against yyjson 0.10.0 on every paired workload: faster on all 21, in the SIMD and the portable build" width="880">
</p>

<p align="center"><sub>Paired, interleaved timings on Apple silicon. Every bar is a measured median; the method, the raw ratios and the
limits are in <a href="docs/benchmarks.md">docs/benchmarks.md</a>.</sub></p>

## Contents

- [About](#about)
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
- [Contributing](#contributing)
- [License](#license)

## About

hyperjson is a JSON library for C++20 programs that read a lot of JSON and care how long that takes. It is one set of
headers with no dependencies, and it covers what such programs usually need in one place: a validating parser, a compact
tree, direct reading into your own structs, path queries that build nothing, in-place editing of JSON text, a writer, and NDJSON
on all cores.

**What it is for.** Services and tools that parse API payloads, logs, configuration or datasets, where parsing and
serializing sit on the hot path. The comparison peer throughout is [yyjson](https://github.com/ibireme/yyjson), a fast and
widely used C library for the same job, and simdjson for the workloads it supports.

**What it aims at.**

- **Speed on real files, not only on one shape.** Large documents and tiny ones, text-heavy and number-heavy, compact and
  indented. The benchmark suite has ten real and generated files, and every one is reported, including the ones where we are close.
- **Correctness first.** Strict RFC 8259 input, UTF-8 validated, exact 64-bit integers, shortest round-trip doubles. The parser is
  checked against yyjson, simdjson and serde_json by differential fuzzing, and the SIMD kernels carry z3 proofs.
- **Honest numbers.** Timings are paired and interleaved with yyjson, with confidence intervals and a measured allowance for
  code-layout noise. Wins, ties and losses are all listed.
- **Portable.** NEON, AVX-512, AVX2 and SSE4.2 kernels, plus a portable build with no intrinsics that is faster than yyjson on every paired workload too.

**Where it stands.** The charts below are from Apple silicon, the machine all development and paired benchmarks run on.
Measurements on Linux x86-64 and arm64 with hardware counters are in progress (`.github/workflows/counters.yml`); earlier
runs there showed a narrower lead and a few workloads behind yyjson, so do not read the charts as a claim about every CPU.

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

<p align="center"><img src="docs/img/parse.svg" alt="Throughput of building a tree, hyperjson against yyjson, ten files" width="880"></p>
<p align="center"><img src="docs/img/serialize.svg" alt="Throughput of serializing a tree, hyperjson against yyjson, ten files" width="880"></p>

The charts and tables below come from one run of `make bench-paired` (20 launches of 31 pairs).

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
| Build a tree, strings_escape_heavy.json | 0.53 | 0.23 | **0.83** | 1.56× |
| Build a tree, gsoc-2018.json | 5.08 | 3.75 | **6.88** | 1.35× |
| Build a tree, canada.json | 1.41 | 1.58 | **2.12** | 1.34× |
| Build a tree, update-center.json | 3.37 | 3.16 | **4.10** | 1.22× |
| Build a tree, records.json | 1.79 | 2.02 | **2.41** | 1.19× |
| Build a tree, github_events.json | 4.30 | 3.72 | **4.81** | 1.12× |
| Build a tree, tiny_objects.json (`{"a":0}` repeated) | 0.89 | 1.60 | **1.70** | 1.06× |
| Build a tree, twitter.json | 3.79 | 3.40 | **3.88** | 1.02× |
| Build a tree, mesh.json | 1.58 | 1.37 | **1.62** | 1.02× |
| Build a tree, citm_catalog.json | 4.81 | 3.74 | **4.87** | 1.01× |
| Serialize a tree, strings_escape_heavy.json | 0.34 | 0.28 | **1.98** | 5.82× |
| Serialize a tree, gsoc-2018.json | 0.95 | 4.76 | **10.55** | 2.22× |
| Serialize a tree, update-center.json | 1.47 | 5.26 | **10.61** | 2.02× |
| Serialize a tree, twitter.json | 1.51 | 6.32 | **10.75** | 1.70× |
| Serialize a tree, mesh.json | 0.36 | 1.46 | **2.27** | 1.56× |
| Serialize a tree, github_events.json | 1.43 | 7.21 | **10.34** | 1.43× |
| Serialize a tree, records.json | 0.69 | 2.91 | **3.92** | 1.35× |
| Serialize a tree, canada.json | 0.47 | 1.17 | **1.54** | 1.31× |
| Serialize a tree, tiny_objects.json (`{"a":0}` repeated) | 0.63 | 1.89 | **2.32** | 1.22× |
| Serialize a tree, citm_catalog.json | 3.34 | 12.34 | **14.34** | 1.16× |
| Struct mapping, 10 MB of records (`from_json` against a yyjson read plus a hand-written copy; 1.56× in the portable build) | n/a | 1.83 | **2.70** | 1.49× |

All 21 paired workloads clear 1.05× against yyjson in both the SIMD build (1.07× to 7.19×,
geomean 1.58×) and the portable `-DHYPERJSON_FORCE_SCALAR` build (1.09× to 6.52×, geomean
1.46×).

Pretty-printing (4-space indent, against yyjson's pretty writer; median of three runs of `bench_dom`, not paired)
is ahead on strings_escape_heavy.json (6.89×), update-center.json (3.01×), gsoc-2018.json (2.57×), twitter.json (2.25×), github_events.json (1.80×), canada.json (1.74×), citm_catalog.json (1.69×), records.json (1.58×), tiny_objects.json (1.52×) and mesh.json (1.51×).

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

## Contributing

Bug reports and pull requests are welcome.

- **Report a bug** with the smallest JSON that shows it, the compiler and platform, and whether the portable build
  (`-DHYPERJSON_FORCE_SCALAR`) behaves the same. A wrong result on any input is the most useful report.
- **Before a pull request**, run `make test test-portable test-asan` (and `make test-sse` on a Mac or an x86-64 machine); add a test
  for what you changed; keep the change to one subject.
- **For a performance change**, include the paired result: `make bench-paired` before and after, on the same machine, and say
  which workloads moved. A gain smaller than the layout allowance in [docs/benchmarks.md](docs/benchmarks.md) needs a counter or a profile to back it up.
- **Security issues**: do not post exploit details in a public issue; open one asking for a private way to report it.

## License

MIT. See [LICENSE](LICENSE).
