# hyperjson vs yyjson: performance report

Companion to [BOTTLENECK_REPORT.md](BOTTLENECK_REPORT.md) (environment, fixtures, profiling
evidence and the ranked bottlenecks). All numbers are measured on Apple M5 / macOS 27.2.1 /
Apple clang 21 against yyjson 0.10.0, both built `-O3 -march=native`.

## 1. Executive results

**hyperjson does not beat yyjson on every comparable workload.** The acceptance target
(at least 1.05× with a 95% CI above 1.0 on every workload) is not met.

SIMD build, 21 comparable workloads: **11 wins, 10 losses** (wins and losses decided by the
paired 95% CI; the four smallest losses, citm build 0.997×, mesh build 0.966×, canada write
0.951×, tiny_objects write 0.942×, are within the build-to-build layout noise described in
§5.3, so their sign is not firmly established).

* Wins: build tree on gsoc-2018 (1.44×), github_events (1.17×), update-center (1.10×), twitter
  (1.01×), canada (1.01×), strings_escape_heavy (3.65×); serialize gsoc-2018 (1.99×),
  update-center (1.38×), twitter (1.22×), github_events (1.20×), strings_escape_heavy (1.46×).
* Losses: build tree on records (0.77×) and tiny_objects (0.76×); serialize records (0.77×),
  mesh (0.92×), citm (0.92×), tiny_objects (0.94×), canada (0.95×); struct mapping (0.90×);
  build tree on citm (0.997×) and mesh (0.97×).

Biggest improvements during this work (paired, same harness):

| Change | Workload | Before | After |
| --- | --- | ---: | ---: |
| escape table + fixed copies (`83aa6c2`) | serialize strings_escape_heavy, SIMD | 0.711× | 1.463× |
| same | same, scalar build | 0.829× | 1.171× |
| SWAR stage 1 + ASCII UTF-8 fast path (`9c779b5`) | build tree citm, scalar build | 0.185× | 0.386× |
| same | build tree twitter, scalar build | 0.191× | 0.368× |
| same | struct mapping, scalar build | 0.345× | 0.541× |

Earlier in the same session, before this baseline: Dragonbox double printing, SIMD digit
conversion, one-switch writer dispatch, compile-time serde field tables and the flat-struct
reader (commits `042e69a` to `8fb0bb7`); those are already inside the baseline numbers.

Remaining bottlenecks (evidence in BOTTLENECK_REPORT.md §3–4): on token-dense input the parser's
event loop alone runs at yyjson's whole-tree speed, so tree building there cannot pass yyjson
without an architectural change to the event loop; double formatting inside objects pays a
latency chain on the output position; the struct reader's last 20 ns per record has no
identified cause without hardware counters; the portable tier is still a bitmask design (now
0.37–0.58× of yyjson, from 0.18–0.41×).

Honest overall assessment: hyperjson leads yyjson clearly on string-heavy and escape-heavy
documents in both directions and on every query/extraction workload (bench_real, not repeated
here); it trails on number-dense and token-dense documents by 5–25% and on the portable build
by about 2×.

## 2. Reproducible baseline

* Hardware, OS, compiler, flags, fixture hashes: BOTTLENECK_REPORT.md §1.
* Revisions: baseline hyperjson `8fb0bb7`; final measured code `83aa6c2`; yyjson 0.10.0.
* Raw results: `bench/results/baseline-8fb0bb7.csv` (before), `bench/results/escape-table.csv`
  (after, measured on the code committed as `83aa6c2`), intermediate runs alongside, rejected
  experiments in `bench/results/experiments/`. Each `.md`/`.json` is derived from its `.csv` by
  `tools/paired_stats.py`.

## 3. Performance investigation

See BOTTLENECK_REPORT.md: stage-by-stage decomposition of tree building (§3.1), per-primitive
write costs (§3.2), struct mapping ablations (§3.3), the scalar tier (§3.4), the ranking (§4)
and the intervention map (§5).

## 4. Implemented optimizations

### 4.1 Portable tier: SWAR stage 1 and ASCII fast path (`9c779b5`, kept)

* `hyperjson.hpp`: `IsaScalar::{eq, eq_or20, classify, cmask, cany}`, new `ClsTable256`;
  `validate_utf8_until`.
* Problem: masks for each 64-byte block were built with byte loops (two nibble-table loads per
  byte, then a 64-iteration loop per mask), and UTF-8 was validated in a separate byte-by-byte
  pass (scalar validate-only ran 0.77–1.0 GB/s, measured).
* Change: one load per byte from a combined 256-entry class table, eight class bytes per word;
  masks eight bytes at a time with an exact zero-byte test and a multiply-gather of the flag
  bits; the UTF-8 pass skips eight ASCII bytes at a time. No intrinsics; loads via `load_le64`.
* Result (paired, scalar build): every tree-building workload improved, 1.3–2.1× (table in §5).
  SIMD build unchanged within noise.
* Correctness: all 7 suites on native, portable, SSE4.2 (Rosetta), ASan+UBSan, and scalar with
  big-endian-style portable loads under ASan+UBSan.

### 4.2 Escaping: fixed-size copies and an escape table (`83aa6c2`, kept)

* `hyperjson_write.hpp`: `escape_body`, new `EscapeShort` table.
* Problem: between dense escapes each clean run was copied with a variable-length `memcpy`
  (a library call for short lengths) and each escape chosen by a `switch` with an unpredictable
  target.
* Change: fixed 16-byte copy when 16 input bytes remain (in bounds: the output holds 6 bytes per
  input byte, so at least 96 bytes of room remain there), and a 128-entry table for the
  two-byte escapes.
* Result: serialize strings_escape_heavy 0.711 → 1.463× (SIMD), 0.829 → 1.171× (scalar).
  gsoc-2018 and twitter writes moved −3% and −2%, inside the layout-noise band (§5.3).
* Correctness: all suites on four configurations; standalone fuzzers, 100,000 mutated inputs
  each (differential, lenient flags, API), no mismatch.

### 4.3 Rejected: tape builder on a local copy with the automaton inlined

* Problem addressed: the builder's state is loaded and stored through a reference on every
  event (BOTTLENECK_REPORT.md §3.1 item 5).
* Result: +5% on canada and mesh builds, but gsoc-2018 1.44 → 1.35×, update-center 1.10 → 1.00×,
  twitter 1.02 → 0.96× (`bench/results/experiments/run-local.*`). Reverted.

### 4.4 Rejected: taking adjacent events by position

* Problem addressed: each event is found with `ctz` and cleared with `ev &= ev - 1`, a
  two-operation dependency per event on ARM.
* Change tried: when the next event must sit right after the last one (compact JSON: `:` after
  a key, the value after `:`, the key after `,`), take it with a mask computed from the position.
* Result (best of 40, same machine): tiny_objects tree 1.82 → 1.60 GB/s, records 2.24 → 2.14,
  twitter 5.36 → 4.4, citm 5.60 → 4.94. Reverted.

## 5. Final benchmark comparison

Ratio = hyperjson throughput / yyjson throughput, median of 93 per-pair ratios (3 launches ×
31 pairs, alternating order); 95% CI by paired bootstrap. "Before" is the baseline run, "after"
the final run; yyjson's column is from the final run.

### 5.1 SIMD build (NEON)

| Workload | yyjson GB/s | hyperjson before | hyperjson after | Ratio after | 95% CI | Status |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| Build tree, canada | 2.23 | 2.25 (1.005x) | 2.25 | 1.007x | [1.005, 1.008] | win |
| Build tree, citm_catalog | 5.53 | 5.48 (0.992x) | 5.51 | 0.997x | [0.994, 0.999] | lose |
| Build tree, github_events | 5.29 | 6.13 (1.170x) | 6.17 | 1.166x | [1.164, 1.168] | win |
| Build tree, gsoc-2018 | 5.32 | 7.68 (1.444x) | 7.67 | 1.440x | [1.431, 1.453] | win |
| Build tree, mesh | 1.98 | 1.91 (0.988x) | 1.91 | 0.966x | [0.965, 0.969] | lose |
| Build tree, records | 2.87 | 2.21 (0.779x) | 2.21 | 0.770x | [0.767, 0.773] | lose |
| Build tree, strings_escape_heavy | 0.31 | 1.14 (3.656x) | 1.13 | 3.646x | [3.630, 3.657] | win |
| Build tree, tiny_objects | 2.29 | 1.79 (0.744x) | 1.73 | 0.755x | [0.750, 0.760] | lose |
| Build tree, twitter | 5.17 | 5.26 (1.016x) | 5.25 | 1.014x | [1.013, 1.017] | win |
| Build tree, update-center | 4.41 | 4.78 (1.103x) | 4.85 | 1.098x | [1.095, 1.101] | win |
| Struct mapping, user_records_10MB | 2.49 | 2.21 (0.898x) | 2.21 | 0.895x | [0.886, 0.903] | lose |
| Serialize, canada | 1.65 | 1.57 (0.950x) | 1.56 | 0.951x | [0.950, 0.953] | lose |
| Serialize, citm_catalog | 18.11 | 16.78 (0.919x) | 16.66 | 0.921x | [0.918, 0.923] | lose |
| Serialize, github_events | 10.19 | 12.19 (1.203x) | 12.18 | 1.195x | [1.194, 1.198] | win |
| Serialize, gsoc-2018 | 6.88 | 14.16 (2.046x) | 13.71 | 1.993x | [1.984, 2.007] | win |
| Serialize, mesh | 2.19 | 2.03 (0.908x) | 2.02 | 0.924x | [0.922, 0.926] | lose |
| Serialize, records | 4.35 | 3.35 (0.774x) | 3.36 | 0.773x | [0.771, 0.775] | lose |
| Serialize, strings_escape_heavy | 0.37 | 0.26 (0.711x) | 0.54 | 1.463x | [1.460, 1.468] | win |
| Serialize, tiny_objects | 2.81 | 2.72 (0.895x) | 2.69 | 0.942x | [0.938, 0.949] | lose |
| Serialize, twitter | 9.53 | 11.64 (1.252x) | 11.62 | 1.218x | [1.215, 1.221] | win |
| Serialize, update-center | 7.43 | 10.26 (1.380x) | 10.24 | 1.378x | [1.374, 1.386] | win |

### 5.2 Scalar build (`-DHYPERJSON_FORCE_SCALAR`) against yyjson's normal build

yyjson has no SIMD code, so its normal build is the scalar peer; this is a like-for-like
comparison of portable code.

| Workload | yyjson GB/s | hyperjson before | hyperjson after | Ratio after | 95% CI | Status |
| --- | ---: | ---: | ---: | ---: | --- | --- |
| Build tree, canada | 2.21 | 0.86 (0.383x) | 1.20 | 0.543x | [0.541, 0.544] | lose |
| Build tree, citm_catalog | 5.49 | 1.02 (0.185x) | 2.12 | 0.386x | [0.385, 0.386] | lose |
| Build tree, github_events | 5.29 | 1.02 (0.196x) | 2.22 | 0.420x | [0.419, 0.420] | lose |
| Build tree, gsoc-2018 | 5.32 | 1.08 (0.203x) | 2.40 | 0.451x | [0.449, 0.454] | lose |
| Build tree, mesh | 1.94 | 0.80 (0.413x) | 1.11 | 0.576x | [0.573, 0.579] | lose |
| Build tree, records | 2.88 | 0.87 (0.296x) | 1.38 | 0.478x | [0.475, 0.480] | lose |
| Build tree, strings_escape_heavy | 0.31 | 0.46 (1.486x) | 0.59 | 1.896x | [1.887, 1.911] | win |
| Build tree, tiny_objects | 2.42 | 0.76 (0.314x) | 1.14 | 0.469x | [0.467, 0.471] | lose |
| Build tree, twitter | 5.16 | 0.97 (0.191x) | 1.89 | 0.368x | [0.367, 0.369] | lose |
| Build tree, update-center | 4.40 | 1.07 (0.246x) | 2.11 | 0.479x | [0.478, 0.480] | lose |
| Struct mapping, user_records_10MB | 2.54 | 0.84 (0.345x) | 1.38 | 0.541x | [0.535, 0.548] | lose |
| Serialize, canada | 1.65 | 1.37 (0.834x) | 1.38 | 0.833x | [0.832, 0.835] | lose |
| Serialize, citm_catalog | 18.14 | 16.79 (0.920x) | 16.64 | 0.917x | [0.915, 0.919] | lose |
| Serialize, github_events | 10.22 | 10.17 (1.000x) | 10.12 | 0.992x | [0.989, 0.995] | lose |
| Serialize, gsoc-2018 | 6.90 | 4.33 (0.631x) | 4.21 | 0.612x | [0.610, 0.614] | lose |
| Serialize, mesh | 2.22 | 1.78 (0.810x) | 1.79 | 0.807x | [0.805, 0.810] | lose |
| Serialize, records | 4.33 | 3.31 (0.762x) | 3.30 | 0.763x | [0.761, 0.764] | lose |
| Serialize, strings_escape_heavy | 0.37 | 0.30 (0.828x) | 0.43 | 1.171x | [1.163, 1.178] | win |
| Serialize, tiny_objects | 3.01 | 2.73 (0.950x) | 2.71 | 0.897x | [0.892, 0.900] | lose |
| Serialize, twitter | 9.46 | 10.17 (1.081x) | 10.14 | 1.070x | [1.069, 1.076] | win |
| Serialize, update-center | 7.50 | 8.47 (1.137x) | 8.46 | 1.130x | [1.126, 1.135] | win |

### 5.3 Measurement caveat: build-to-build layout noise

The CIs cover sampling noise within one build. Between two builds of the same source with an
unrelated change elsewhere, rows whose code did not change moved by up to 5% (SIMD mesh build
1.020 → 0.966× when only the writer changed). Differences under about 5% between builds are
therefore not attributable from a single paired run, even when their CIs do not overlap.

### 5.4 Streaming

The push parser has no yyjson counterpart and was not part of this work; it remains a separate
capability (previously measured 0.9–1.1 GB/s across chunk sizes by `bench_stream`; not
re-verified here).

Geometric means are in the `.md` files under `bench/results/` as a supplementary figure only.

## 6. Correctness and regression report

Executed for each kept change (this session):

* `make test`: 7 suites (core, writer, tree, mutable tree, editor, streaming, serde), including
  the 300,000-document tree-vs-direct struct-mapping oracles, every corpus file compared
  structurally with yyjson, JSONTestSuite, the JSON Patch suites, push-parser chunk-boundary
  tests, and doubles compared with `std::to_chars` and round-tripped.
* `make test-portable` (scalar tier), `make test-sse` (x86 SSE4.2 under Rosetta),
  `make test-asan` (ASan + UBSan), and the scalar tier with portable (big-endian-style) loads
  under ASan + UBSan.
* `make fuzz-standalone`: differential, lenient-flag and API fuzzers, 100,000 mutated inputs
  each, no mismatch.
* GitHub Actions (on the earlier commits of this session): Linux x86-64 GCC/Clang, Linux ARM64,
  real SSE4.2/AVX2/AVX-512 tiers, Windows MSVC and clang-cl, s390x big-endian, fuzzers, proofs:
  all passing; macOS runners never started (runner availability).

No outstanding test failures.

## 7. Reproduction

```sh
git clone https://github.com/sagarchive/hyperjson && cd hyperjson
make fetch-real                       # yyjson 0.10.0, simdjson, corpora, JSONTestSuite
make test                             # correctness, native SIMD tier
make test-portable test-asan          # scalar tier; sanitizers
make bench-paired                     # paired SIMD + scalar runs -> bench/results/paired.{csv,md,json}
python3 -I tools/paired_stats.py bench/results/paired.csv bench/results/paired   # re-derive the report
./bench_paired data out.csv simd 1 31 # one launch of the SIMD build
make bench-all                        # the older single-shot benchmarks (walk, query, extract, streaming)
```

yyjson is built by the Makefile (`yyjson.o: $(CC) -O3 -march=native`).

## 8. Remaining opportunities, ranked

1. **Event-loop cost on token-dense input** (records, tiny_objects tree building, 0.76–0.77×).
   Evidence: an empty visitor already runs at yyjson's whole-tree speed. Taking adjacent events
   by position (the obvious fix) was tried and made every file 10–18% slower (§4.4), so the
   binding constraint is not the event-to-event dependency; it should be identified with
   hardware counters (Linux x86 CI with `perf stat`) before another attempt.
2. **Portable tier** (0.37–0.58×): a byte-driven automaton instead of bitmask emulation.
   Largest remaining ratio gap; a rewrite of the scalar path.
3. **Double formatting in context** (records, mesh, canada serialize, 0.77–0.95×): shorten the
   dependency chain to the output length.
4. **Tape builder state** (dense tree building): a narrower register-residency change than the
   rejected one, plus lazy child counts (~5% on tiny_objects).
5. **Struct mapping** (0.90×): needs hardware counters (Linux x86 CI) to find the remaining
   20 ns per record.
