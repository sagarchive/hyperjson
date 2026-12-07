# hyperjson

JSON in C++20 at the speed of memory bandwidth. Parse, validate, query, edit and write JSON, or read it straight into structs, from a handful of headers with no dependencies.

**[Live demo with animations](https://sagarchive.github.io/hyperjson/)**

On the benchmark machine (Apple M5) it extracts a field from a 40 MB document at 67 GB/s on all cores and 15.6 GB/s on one, where simdjson and yyjson reach 3 to 4 GB/s. The full table, including the places where yyjson is still faster, is [further down](#where-it-stands-against-simdjson-yyjson-and-sonic-rs).

## The problem

A JSON parser looks at every byte of its input, and a naive one handles one byte at a time: is this a quote, a bracket, a backslash, a digit? Each answer costs a few cycles, so a conventional parser tops out around 1 GB/s per core. Most real jobs do not need most of what a parser produces. Reading one field from a log line, counting records in a feed, or checking that a payload is well formed does not require building a tree of objects first, yet most libraries build one anyway.

## What SIMD does about it

SIMD (single instruction, multiple data) means one CPU instruction works on 16, 32 or 64 bytes at once. hyperjson uses it to turn the question "where is the structure of this text?" into arithmetic on bit masks, 64 bytes per step:

```
text      {"a":"hi","n":12}
quotes    .1.1.1..1.1.1....     one SIMD compare finds every '"'
inside    .11..111..11.....     prefix XOR of the quote bits: 1 while inside a string
```

Everything that is not inside a string and is one of `{ } [ ] : ,` is structure; everything inside a string can be ignored without looking at it. A few more mask tricks handle backslash escapes (a carry trick on runs of backslashes), UTF-8 validation (a lookup table applied to 16 bytes at a time), and skipping whole subtrees that cannot match a query. The result is that most bytes are never inspected one at a time. The technique comes from the simdjson papers (Langdale and Lemire, 2019); hyperjson's twist is what it does with the masks.

## What hyperjson does with it

- **Answers without building anything.** `query_path` and field extraction run directly on the masks, in one pass, with no tree, tape or index. That is where the largest speedups come from (3.6× on one core, 15.7× across cores).
- **Fused parsing.** The full-document parser runs the JSON grammar as a state machine on the bit masks, with validation included, instead of first writing an index and then reading it back.
- **Several cores on one document.** Each thread scans its chunk under both possible answers to "does this chunk start inside a string?", and a prefix XOR over the chunks picks the right one afterwards.
- **A tree when you need one.** Compact 8-byte-per-word tape, lazy decoding of escaped strings, JSON Pointer, mutation, RFC 6902 / 7396 patching, and in-place text editing that leaves untouched bytes alone.
- **Fast numbers and output.** Eisel-Lemire float parsing, exact 64-bit integers, shortest round-trip doubles on output (Dragonbox).
- **Verified, not just fast.** Conformance suites, differential fuzzing against three other parsers, z3 proofs of the bit tricks, and sanitizer runs (see [How it is checked](#how-it-is-checked)).

Instruction sets: ARM64 NEON, x86-64 AVX-512, AVX2 and SSE4.2, and a portable scalar fallback. The kernel is chosen at compile time from the compiler flags, so build x86 code with the instruction set you want (`-mavx2 -mpclmul`, or `-march=native`).

## Quick start

The library is the headers in `include/hyperjson/`. Add `include/` to your include path, or use CMake (`find_package(hyperjson)` after `install`, or `add_subdirectory`) and link `hyperjson::hyperjson`. It needs a C++20 compiler.

```cpp
#include <hyperjson/hyperjson_dom.hpp>
#include <iostream>

int main() {
    hyperjson::Document doc;
    if (doc.parse(R"({"user":{"name":"ann"},"tags":["a","b"]})") != hyperjson::Error::Ok) return 1;
    std::cout << doc.root()["user"]["name"].as_string() << "\n";   // ann
    std::cout << doc.root()["tags"].size() << "\n";                 // 2
}
```

```bash
c++ -std=c++20 -O3 -march=native -Ihyperjson/include app.cpp -o app
```

| You want to | Use | Header |
| --- | --- | --- |
| Check that text is valid JSON | `validate(text)`, `explain(text)` for the position of the first error | `hyperjson.hpp` |
| Pull a few values out of big input, fastest | `query_path`, `fused_for_each_field` (+ `_parallel` for all cores) | `hyperjson.hpp`, `hyperjson_parallel.hpp` |
| Visit every value without a tree | `parse_sax` with a visitor | `hyperjson.hpp` |
| Read, navigate, serialize | `Document` | `hyperjson_dom.hpp` |
| Build or patch a document | `MutDoc`, `apply_patch`, `merge_patch` | `hyperjson_mut.hpp` |
| Change a value in text and keep every other byte | `Editor` | `hyperjson_edit.hpp` |
| Process NDJSON or chunked input | `parse_ndjson_parallel`, `PushParser` | `hyperjson_stream.hpp` |
| Read into your own structs | `HYPERJSON_FIELDS`, `from_json`, `to_json` | `hyperjson_serde.hpp` |
| Use it from C or Python | `hyperjson_c.h`, `bindings/python/hyperjson.py` | |

## Where it stands against simdjson, yyjson and sonic-rs

The tree-building, serializing and struct-mapping comparisons with yyjson are measured as paired samples with bootstrap confidence intervals by `make bench-paired`; the full table, with every losing workload, is in [docs/performance/PERFORMANCE_REPORT.md](docs/performance/PERFORMANCE_REPORT.md), the analysis behind it in [BOTTLENECK_REPORT.md](docs/performance/BOTTLENECK_REPORT.md), and the statistical method in [BENCHMARK_METHODOLOGY.md](docs/performance/BENCHMARK_METHODOLOGY.md).

All numbers: Apple M5 (NEON), Apple clang, `-O3 -march=native`, best of 15 samples of about 20 ms. Higher is better. Every library must produce the same count and sum as yyjson on the walk and extract rows, or the row prints `MISMATCH`.

**Ahead**

| Workload | simdjson 3.10.1 | yyjson 0.10.0 | sonic-rs 0.5 ¹ | hyperjson | vs best other |
| --- | --- | --- | --- | --- | --- |
| Extract every `retweet_count`, twitter ×64 (40 MB), all cores | 4.31 GB/s | 3.06 GB/s | n/a | **67.75 GB/s** | 15.7× |
| Same, one core | 4.31 GB/s | 3.06 GB/s | n/a | **15.63 GB/s** | 3.6× |
| Extract, twitter.json (631 KB), one core | 4.90 GB/s | 4.26 GB/s | 2.53 GB/s | **17.62 GB/s** | 3.6× |
| Query `statuses[*].retweet_count`, twitter.json | 6.94 GB/s | 5.10 GB/s | 3.19 GB/s | **12.16 GB/s** | 1.75× |
| Walk every value, twitter.json | 4.39 GB/s | 4.41 GB/s | 2.39 GB/s | **6.93 GB/s** | 1.57× |
| Walk every value, citm_catalog.json | 4.56 GB/s | 4.74 GB/s | 2.84 GB/s | **7.58 GB/s** | 1.60× |
| Walk every value, canada.json (doubles) | 1.26 GB/s | 1.84 GB/s | 1.08 GB/s | **2.58 GB/s** | 1.40× |
| One small message, parse and walk, 110 B | 106 ns | 127 ns | n/a | **68 ns** | 1.56× |
| Same, 1 KB | 1262 ns | 1318 ns | n/a | **840 ns** | 1.50× |
| Same, 4 KB | 5215 ns | 5059 ns | n/a | **3423 ns** | 1.48× |
| NDJSON, 1.2M documents, one thread | 4.86 GB/s | 2.35 GB/s | n/a | **5.59 GB/s** | 1.15× |
| NDJSON, same, 10 cores | 4.86 GB/s ² | 2.35 GB/s | n/a | **23.09 GB/s** | 4.7× |
| Read, 4 pointer edits, write (twitter.json), trusted input | n/a | 2.20 GB/s | n/a | **5.23 GB/s** | 2.4× |
| Peak memory beyond the input, twitter.json (SAX / tree) | 1.64 MB (DOM), 0.94 (On-Demand) | 1.11 MB | n/a | **0.68 / 0.91 MB** | 1.2× |
| Build a tree, gsoc-2018.json (long strings with escapes) | 5.55 GB/s | 5.19 GB/s | n/a | **7.69 GB/s** (8.40 in place) | 1.39× |
| Build a tree, github_events.json | 4.98 | 5.29 | n/a | **6.06** (6.59 in place) | 1.15× |
| Build a tree, update-center.json | 4.13 | 4.46 | n/a | **4.68** (4.98 in place) | 1.05× |
| Build a tree, strings_escape_heavy.json | 0.59 | 0.32 | n/a | **1.10** | 1.86× |
| Serialize, strings_escape_heavy.json | 0.49 | 0.38 | n/a | **0.55** | 1.45× |
| Serialize a tree, gsoc-2018.json | 1.06 | 6.90 | n/a | **13.99** | 2.03× |
| Serialize a tree, update-center.json | 1.66 | 7.57 | n/a | **9.82** | 1.30× |
| Serialize a tree, twitter.json | 2.15 | 9.65 | n/a | **11.95** | 1.24× |
| Serialize a tree, github_events.json | 1.94 | 10.30 | n/a | **12.06** | 1.17× |
| Serialize a tree, tiny_objects.json | 0.88 | 2.92 | n/a | **3.24** | 1.11× |
| Pretty-print, gsoc-2018.json | n/a | 6.51 | n/a | **11.49** | 1.76× |
| Serialize, numbers copied as written ⁴, mesh.json | n/a | 3.19 | n/a | **3.96** | 1.24× |
| Same, marine_ik.json | n/a | 3.36 | n/a | **4.19** | 1.25× |

**Level**

| Workload | yyjson | simdjson | hyperjson |
| --- | --- | --- | --- |
| Build a tree, twitter.json | 5.21 GB/s | 4.67 | 5.16 (copy) / 5.44 (in place) |
| Build a tree, canada.json | 2.25 | 1.76 | 2.19 / 2.26 |
| Build a tree, citm_catalog.json | 5.39 | 5.24 | 5.53 / 5.86 |
| Build a tree, mesh.json | 1.98 | 1.78 | 1.94 / 1.99 |
| Serialize a tree, citm_catalog.json | 17.74 | 4.48 | 17.78 (paired: 1.03×) |
| Read, 4 edits, write, twitter.json, input validated | 2.20 | n/a | 2.06 |
| Walk, doubles with 17 digits and an exponent | about 1.0× | | about 1.0× |
| Serialize, numbers copied as written ⁴, canada.json | 4.67 to 5.28 | n/a | 3.95 to 4.99 |
| Serialize, numbers copied as written ⁴, records.json | 5.16 | n/a | 5.40 |

**Behind**

The ratios in this table are paired medians from `make bench-paired` (20 launches, launch-aware 95% intervals all below 1.0); the GB/s are from the same `bench_dom` run as the tables above.

| Workload | yyjson | hyperjson | Ratio |
| --- | --- | --- | --- |
| Build a tree, tiny_objects.json (`{"a":0}` repeated) | 2.47 GB/s | 1.78 / 1.73 | 0.74× |
| Build a tree, records.json (short strings and numbers) | 2.89 | 2.42 / 2.52 | 0.86× |
| Serialize, records.json | 4.36 | 3.38 | 0.78× |
| Serialize, mesh.json (shortest doubles) | 2.23 | 1.99 | 0.92× |
| Serialize, canada.json (shortest doubles) | 1.67 | 1.59 | 0.95× |
| Struct mapping, 10 MB of user records ³ | 2.29 GB/s (read + hand-written copy) | 2.17 GB/s | 0.93× |
| Pretty-print, tiny_objects / records / mesh / citm_catalog | 2.20 / 3.43 / 2.02 / 9.77 | 1.10 / 2.13 / 1.51 / 7.37 | 0.50× to 0.75× (best of 15, not paired) |
| Scalar build (no SIMD, `-DHYPERJSON_FORCE_SCALAR`), building a tree | 1.9 to 5.0 GB/s | 1.0 to 2.2 GB/s | 0.37× to 0.60× (1.90× on strings_escape_heavy) |
| Scalar build, serializing records / canada / mesh | 3.83 / 1.53 / 2.12 | 2.96 / 1.29 / 1.73 | 0.76× to 0.84× (the other seven files: 1.04× to 1.59×) |
| Push parser, any chunk size | n/a | 0.9 to 1.1 GB/s | a capability, not a speed |

Why the losses are where they are: hyperjson finds structure with SIMD bit masks, which makes each byte cheaper than in yyjson but each token (key, number, bracket) somewhat dearer. Documents whose strings average more than about 7 to 10 bytes come out ahead; documents made of tiny tokens (records, tiny_objects) do not, and there the tree builder's per-token work is the whole remaining gap. Writing doubles inside objects costs hyperjson more than in arrays while yyjson's cost does not change; three suspected causes were measured and ruled out, and the cause is still open. Recent changes, each measured before and after: short decimals parse by Clinger's fast path (records +7.6%), the writer keeps open containers in a local array (tiny_objects and citm_catalog serialization turned from losses into wins), and the portable build scans strings eight bytes at a time (serializing gsoc-2018 there went from 0.62× to 1.43×). Where the input text may be kept as written, `WriteOptions::original_numbers` copies each number's text instead, which is level with or ahead of yyjson's raw-number mode.

¹ sonic-rs is run by `bench/rust/` (`make rs-bench`) on the same inputs; those cells come from an earlier run, and it was not run on the 40 MB input or on the later tree, edit, stream and small-message benchmarks.
² `iterate_many` is simdjson's own NDJSON reader (it runs stage 1 on one helper thread); the yyjson row is a single-threaded loop. Neither was given a multi-core splitter, since neither ships one.
³ `from_json` reads straight from the parser's events in one pass, with no tree. Flat structs (members that are bools, numbers, strings or optionals of them) and vectors of them use a reader specialized at compile time; a hand-written visitor on the same parser reaches 2.9 GB/s here, so the remaining gap is in the generic code. A recursive-descent reader that skips stage 1 was also built and measured at 1.45 GB/s, slower than going through the SIMD parser.
⁴ `WriteOptions::original_numbers`: each parsed number is written as its input text (round-trip equal, not the shortest form). The yyjson column uses its equivalent, `YYJSON_READ_NUMBER_AS_RAW`.

**Ceiling.** A plain SIMD read of 256 MB runs at 76.5 GB/s on one core and 134 GB/s on ten. The all-core extract reaches half of the second figure.

**What is not measured here.** The AVX2, AVX-512 and SSE4.2 kernels were developed on an ARM machine. GitHub Actions runs every suite on real hardware and all of it passes: Linux x86-64 (GCC 13 and Clang 18, with ASan and UBSan), Linux ARM64, the SSE4.2, AVX2 and AVX-512 tiers with real instructions, Windows with MSVC (x64 SSE, x64 AVX2, ARM64) and clang-cl through CMake and CTest, big-endian s390x under QEMU, the fuzzers and the z3 proofs. No x86 throughput number appears in this file: shared CI runners are too noisy to benchmark on. One timing run on GitHub's Linux runners (x86-64 EPYC and arm64 Neoverse-N2, gcc 13, not paired) does show hyperjson further behind there than on the M5, most of all on writes (gsoc-2018 about 0.5× on x86, against 2.05× on the M5); see [BOTTLENECK_REPORT.md](docs/performance/BOTTLENECK_REPORT.md) §3.0.1.

Reproduce: `make fetch-real && make bench-all` (needs a C compiler and `python3`; `make rs-bench` needs cargo).

## What it does

| Area | Header | Notes |
| --- | --- | --- |
| Validation, SAX, path queries, key extraction, cursor, multi-core extraction | `hyperjson.hpp`, `hyperjson_parallel.hpp` | Exact RFC 8259. Typed numbers (`on_int64`, `on_uint64`, `on_double`), escape flags, decoded strings on request, error offset/line/column, configurable depth, inputs over 4 GiB |
| Tree | `hyperjson_dom.hpp` | Tape of 8-byte words, lazy ranges, JSON Pointer, optional hash index for big objects, 64-bit integers kept exact |
| Writer | `hyperjson_write.hpp` | Shortest round-trip doubles (Dragonbox), pretty printing, escape options, a streaming `Writer`, tree serialization |
| Mutable tree and patching | `hyperjson_mut.hpp` | `MutDoc`, RFC 6902 JSON Patch, RFC 7396 Merge Patch, structural equality |
| Text editing | `hyperjson_edit.hpp` | `Editor` changes values at JSON Pointers by splicing the original text, so untouched bytes stay byte for byte |
| Streams | `hyperjson_stream.hpp` | Many documents in one buffer, multi-core NDJSON, a push parser fed in arbitrary chunks |
| Lenient input | `Options` | Comments, trailing commas, NaN and Infinity, invalid UTF-8 in strings; off by default and free when off |
| Struct mapping | `hyperjson_serde.hpp` | `HYPERJSON_FIELDS(T, a, b)`; `from_json`, `to_json` |
| C interface | `hyperjson_c.h`, `src/hyperjson_c.cpp` | Shared library; the Python binding uses it |
| Python | `bindings/python/hyperjson.py` | ctypes over the C library: `parse`, `loads`, `edit`, `validate` |

Not available: WebAssembly (no wasm toolchain was available to test one), `STOP_WHEN_DONE`-style partial parsing, runtime CPU dispatch.

## Examples

```cpp
#include <hyperjson/hyperjson_dom.hpp>
#include <hyperjson/hyperjson_serde.hpp>

hyperjson::Document doc;
if (doc.parse(text) == hyperjson::Error::Ok) {
    int64_t n = doc.root()["statuses"][0]["retweet_count"].as_int64();
    std::string out = doc.root().to_string();                      // or write_to(writer)
}

hyperjson::ErrorInfo e = hyperjson::explain(text);                  // e.offset, e.line, e.column, e.message

// One pass, no tree: every value of a key at any depth
hyperjson::PaddedBuffer buf(text);
hyperjson::Parser parser;
uint64_t sum = 0;
parser.fused_for_each_field(buf, "retweet_count", [&](const char* v) {
    uint64_t x = 0; hyperjson::detail::parse_u64_fast(v, x); sum += x;
});

// Change a value in the text, leave every other byte alone
hyperjson::Editor ed;
ed.open(text);
ed.replace("/user/name", "\"new\"");
std::string patched; ed.apply(patched);

// Structs
struct User { int64_t id; std::string name; std::optional<std::string> email; };
HYPERJSON_FIELDS(User, id, name, email)
User u;
hyperjson::from_json(R"({"id":1,"name":"ann","extra":[1,2]})", u);   // unknown members are skipped
std::string s = hyperjson::to_json(u);
```

`hyperjson::parse_sax(string_view, visitor)` reads a string_view in place when the bytes after it are certainly mapped (it ends with `}` or `]` and has 64 bytes left in its page) and copies otherwise; `PaddedBuffer` avoids the question. The C and Python interfaces are documented in `hyperjson_c.h` and `bindings/python/hyperjson.py`.

## How it is checked

| Check | Result |
| --- | --- |
| Unit tests: core 26, writer 5, tree 8, mutable tree and patch 6, editor 5, streams 5, struct mapping 6, C interface | All pass on NEON, scalar, SSE4.2 (Rosetta), and AVX2 and AVX-512 under SIMDe (`make test test-portable test-sse test-simde-avx2 test-simde-avx512`) |
| Same suites under ASan + UBSan (`make test-asan`) | Clean. It found a buffer overrun in `Writer::real` early on; fixed |
| [JSONTestSuite](https://github.com/nst/JSONTestSuite) (`make conformance`) | 95/95 valid accepted, 188/188 invalid rejected; the 35 implementation-defined files are 6 accepted, 29 rejected |
| JSON Patch: json-patch-tests suites and RFC 7396 appendix vectors | 108 + 15 cases pass, including all-or-nothing behaviour on failure |
| Tree and edit cross-checks | Every corpus file through three routes (tree, mutable tree, import) writes identical text; 5078 random edits compared with the mutable tree; tree structure compared with yyjson on every corpus file |
| Differential fuzzing against yyjson, libFuzzer + ASan + UBSan | 215M+ inputs on the core parser, no disagreement. Compared: accept/reject, the SAX stream, typed numbers, escapes and decoded text, error positions, extraction hits, path queries, parallel against serial |
| Standalone mutation fuzzers (`make fuzz-standalone`, `make fuzz-oracle`) | Last run 100,000 mutated inputs on each of the differential, lenient-flag and API harnesses (plus 29,741 seeds), and the four-parser oracle, no mismatch |
| Four-parser oracle: hyperjson, yyjson, simdjson, serde_json | Agree on validity of every input except the documented differences below |
| Float parsing against `strtod`, bit for bit | 9.7M inputs, 0 differences |
| Shortest-double writer against `std::to_chars` | 63M doubles, 0 differences |
| Dragonbox writer against the earlier Schubfach writer, byte for byte | 120M random doubles plus every power of two, every exponent with 4,010 significands, all subnormals below 2^24 and 8M integers and short decimals; identical on arm64 and x86-64 |
| Machine-checked proofs (z3, `make prove`) | Quoted-string mask, escape carry, prefix XOR, the full stage 1 block transfer function, digit counting, three itoa reciprocals: PROVED for all 64-bit inputs |
| Exhaustive enumeration (`make exhaustive`) | All 10^8 eight-digit strings, every integer below 10^8 and around each power of ten, and 66M UTF-8 sequence placements |
| ThreadSanitizer on the thread pool | No races |
| Line coverage by the unit suites on the NEON build (`make coverage`) | 91.5% of lines, 79% of branches across the seven headers; fuzzers, other SIMD tiers and the lenient flags are not counted |

Bugs found by these checks and fixed: lone `\u` surrogates accepted; whitespace padding read past an allocation; a stale job handed to a late thread-pool worker; a `\\` before `uD801` taken for a surrogate escape; `digit_count(0)` underflow (z3); the writer overrun (ASan).

**Documented differences.** `-0` reads as a double `-0.0` (yyjson reads integer 0). `1e999` and a leading byte order mark are accepted or rejected differently by some oracle parsers. In lenient mode a NUL byte inside a comment ends the comment in yyjson; hyperjson does not match this and the fuzzer skips that case.

## How it works

Per 64-byte block, stage 1 computes bit masks of structural characters, quotes and escapes. The tricks:

- **Inside a string** is the prefix XOR of unescaped quotes; escapes come from an exact carry trick on backslash runs (Langdale and Lemire, 2019). Both are proved in `proofs/prove.py`.
- **Depth** at a position is the depth at block start plus the opening brackets before it minus the closing ones, counting only brackets outside strings.
- **Nothing inside an unmatched container can match a path**, so `query_path` skips such subtrees a word at a time (the idea behind JSONSki).
- **A token's grammar role depends only on the previous token and the enclosing container kind**, so `parse_sax` runs the RFC 8259 automaton directly on each block's bits without writing an index. The automaton is direct-threaded and stage 1 runs one block ahead of it, so SIMD and scalar work overlap. The same automaton, with a many-documents flag, serves NDJSON and the push parser.
- **Across cores**, the only state crossing a chunk boundary is "inside a string or not". Each chunk scans under both answers and a prefix XOR of the chunks' quote parities picks the right one. NDJSON splits at newlines instead.
- **Numbers** use Eisel-Lemire. Eight digits at a time are converted with SWAR arithmetic; the common `int.frac` form reads its fraction left-aligned in one 16-byte window so the exponent is a constant. UTF-8 is validated by Keiser-Lemire on every SIMD tier.
- **The writer** prints doubles with Dragonbox (one 64x128-bit multiplication on the main path; it reuses the parser's power-of-five table, a reuse `tools/gen_dtoa_table.py` proves for every exponent) and builds the digits eight at a time in a register, integers from a two-digit table, and finds characters to escape with SIMD compares.
- **Zero copy**: a `string_view` ending with `}` or `]`, with at least 64 more bytes in its 4096-byte page, is parsed in place; anything else is copied first. The check is off under sanitizers or `HYPERJSON_NO_OVERREAD`.
- **The tree**: a tape of 8-byte words. Strings without escapes point into the input; strings with escapes stay as they are and are decoded on first read (under a lock, published with one release store, so reading from several threads is safe). Every tape word is paid for by at least one input byte, so for inputs up to 32 MB the tape is allocated at its worst-case size and no store checks capacity; only the part that is written is ever touched. The visitor callbacks of the builder must be inlined into the parsing loop: a single non-inlined `on_string` cost 40% of the speed on escape-heavy documents.

Papers: Langdale and Lemire, *Parsing Gigabytes of JSON per Second* (VLDB Journal 2019); Keiser and Lemire, *Validating UTF-8 in Less Than One Instruction per Byte* (SPE 2021); Lemire, *Number Parsing at a Gigabyte per Second* (SPE 2021); Li et al., *Mison* (VLDB 2017); Jiang and Zhao, *JSONSki* (ASPLOS 2022); Jeon, *Dragonbox: A New Floating-Point Binary-to-Decimal Conversion Algorithm* (2020).

## Validation scope

| Entry point | Checks |
| --- | --- |
| `validate()`, `parse_sax()`, `Document::parse()`, `from_json()` | The whole document against RFC 8259 (grammar, numbers, escapes, surrogates, control characters, UTF-8, nesting depth) |
| `query_path()` | Strings, UTF-8, bracket balance; not the full grammar |
| `scan()` + `Cursor` | Strings and UTF-8 at scan time; grammar along the path the cursor visits |
| `fused_for_each_field*()` | Strings and UTF-8 |
| `Editor::open(json, false)` | Strings and UTF-8, then the grammar along each edited path; use it for text you produced yourself |

Keys in `query_path` and the extractions compare as raw bytes (escapes are not decoded).

## Build and test

```bash
make fetch-real            # simdjson, yyjson, SIMDe, test suites and corpora, pinned versions
make test                  # all suites on the native tier
make test-portable test-sse test-simde-avx2 test-simde-avx512 test-asan
make lib test-python       # C interface as a shared library, Python tests
make conformance exhaustive prove
make fuzz-standalone fuzz-oracle      # fuzz-oracle needs cargo
make coverage CXX=/opt/homebrew/opt/llvm/bin/clang++
make bench-all
make bench-paired          # the paired hyperjson/yyjson comparison behind the tables (about 25 min)
```

Every binary is written to `build/`.

With CMake: `-DHYPERJSON_BUILD_TESTS=ON -DHYPERJSON_MARCH="-march=native"` builds and registers the suites; `install` provides `find_package(hyperjson)` and `hyperjson.pc`. Skeletons for vcpkg and Conan are in `packaging/`; those two have not been run. The CMake build runs in CI on Windows (MSVC and clang-cl).

## Repository layout

| Path | Contents |
| --- | --- |
| `include/hyperjson/` | The library. `hyperjson.hpp` is the core (ISA kernels, validation, SAX, queries, numbers, options); `hyperjson_parallel.hpp`, `_dom.hpp`, `_write.hpp`, `_mut.hpp`, `_edit.hpp`, `_stream.hpp` and `_serde.hpp` are the optional parts listed above; `hyperjson_c.h` is the C interface |
| `src/` | The C interface's implementation, built as a shared library by `make lib` |
| `bindings/python/` | Python binding over the C interface |
| `tests/` | Test suites, JSONTestSuite conformance, the C interface test; `tests/big.cpp` (documents over 4 GiB) needs about 5 GB of RAM |
| `fuzz/` | Fuzz targets, the standalone driver, the serde_json oracle (Rust) |
| `proofs/` | z3 proofs and exhaustive checks |
| `bench/` | Benchmarks, the generated corpora script, the sonic-rs comparison (`bench/rust/`) and raw results (`bench/results/`) |
| `tools/` | Benchmark statistics and metadata, the double-printing table generator |
| `docs/` | The project site (GitHub Pages) and the performance reports (`docs/performance/`) |
| `cmake/`, `packaging/`, `.github/workflows/` | CMake package files, vcpkg and Conan skeletons, CI |

## License

MIT, see [LICENSE](LICENSE).
