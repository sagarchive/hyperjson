# hyperjson vs yyjson: performance report

Companion to [BOTTLENECK_REPORT.md](BOTTLENECK_REPORT.md) (environment, fixtures, profiling
evidence and the ranked bottlenecks) and [BENCHMARK_METHODOLOGY.md](BENCHMARK_METHODOLOGY.md)
(how the numbers are taken and what they do not cover). Paired numbers are measured on Apple
M5 / macOS 27.2.1 / Apple clang 21 against yyjson 0.10.0, both built `-O3 -march=native`.

## 0. Current status: `aed534f`, 20 launches

`make bench-paired` at `aed534f` (after §4.5, §4.6 and the portable escape scan), quiet M5,
20 launches × 31 pairs (`bench/results/head-aed534f.*`); three-library absolute numbers in
`bench/results/bench_dom-aed534f.txt`. The objective (≥ 1.05× everywhere) is still not met.

| Build | Meets 1.05× | Ahead, below 1.05× | Within layout noise | Behind |
| --- | ---: | ---: | ---: | ---: |
| SIMD (NEON) | 10 | 1 (write citm 1.034×) | 4 (parse twitter 1.000×, citm 0.996×, canada 0.981×, mesh 0.980×) | 6 |
| Scalar | 7 | 1 (write citm 1.042×) | 0 | 13 |

SIMD losses: parse tiny_objects 0.737×, write records 0.775×, parse records 0.861×, write mesh
0.917×, struct mapping 0.934×, write canada 0.953×. Since `af2238b`: parse records 0.756 →
0.861× (§4.5), write tiny_objects 0.945 → 1.116× and write citm 0.927 → 1.034× (§4.6), scalar
write gsoc-2018 0.615 → 1.433× (portable escape scan, `aed534f`). Not covered by the paired
suite and behind in `bench_dom`: pretty-printing tiny_objects (0.50×), records (0.62×), mesh and
citm_catalog (0.75×).

## 0.1 Status at `af2238b`, 20 launches (superseded by §0)

`make bench-paired` at `af2238b` (code identical to `b0b6155`; later commits changed only
benchmarks and documents): 20 launches × 31 pairs per workload and build, launch-aware CIs,
plus the layout spread of the same source built 8 ways (`bench/results/head-af2238b*.md`).
"Within layout noise" means the 8 placements of identical code disagree on whether hyperjson
is ahead.

**The objective is not met.** SIMD build, 21 comparable workloads: **9 meet the 1.05× target,
9 are losses, 3 are within layout noise** (parse mesh, parse twitter, parse canada). Scalar
build: 4 meet the target, 17 are losses.

SIMD build (NEON), sorted by ratio:

| Workload | yyjson GB/s | hyperjson GB/s | Ratio | 95% CI (launch-aware) | Layout range (8 builds) | Result |
| --- | ---: | ---: | ---: | --- | --- | --- |
| parse:records.json | 2.90 | 2.20 | 0.756× | [0.747, 0.762] | 0.746–0.771 | loss |
| parse:tiny_objects.json | 2.25 | 1.68 | 0.757× | [0.752, 0.764] | 0.720–0.753 | loss |
| write:records.json | 4.36 | 3.38 | 0.773× | [0.773, 0.774] | 0.775–0.782 | loss |
| serde:user_records_10MB | 2.46 | 2.24 | 0.908× | [0.899, 0.924] | 0.860–0.907 | loss |
| write:mesh.json | 2.21 | 2.02 | 0.920× | [0.918, 0.923] | 0.882–0.923 | loss |
| write:citm_catalog.json | 17.94 | 16.65 | 0.927× | [0.925, 0.929] | 0.919–0.929 | loss |
| write:tiny_objects.json | 2.82 | 2.69 | 0.945× | [0.941, 0.950] | 0.896–0.947 | loss |
| write:canada.json | 1.65 | 1.57 | 0.951× | [0.950, 0.954] | 0.943–0.956 | loss |
| parse:twitter.json | 5.25 | 5.16 | 0.988× | [0.981, 0.997] | 0.988–1.013 | within layout noise |
| parse:citm_catalog.json | 5.54 | 5.50 | 0.992× | [0.989, 0.996] | 0.987–0.997 | loss |
| parse:canada.json | 2.25 | 2.26 | 1.008× | [1.007, 1.010] | 0.996–1.010 | within layout noise |
| parse:mesh.json | 1.85 | 1.92 | 1.034× | [1.014, 1.042] | 0.987–1.040 | within layout noise |
| parse:update-center.json | 4.40 | 4.71 | 1.077× | [1.067, 1.085] | 1.057–1.094 | meets 1.05× |
| parse:github_events.json | 5.30 | 6.10 | 1.153× | [1.149, 1.157] | 1.137–1.162 | meets 1.05× |
| write:github_events.json | 10.17 | 12.27 | 1.206× | [1.203, 1.211] | 1.190–1.207 | meets 1.05× |
| write:twitter.json | 9.55 | 11.71 | 1.224× | [1.221, 1.228] | 1.226–1.272 | meets 1.05× |
| write:update-center.json | 7.40 | 10.23 | 1.380× | [1.377, 1.387] | 1.355–1.386 | meets 1.05× |
| parse:gsoc-2018.json | 5.37 | 7.72 | 1.438× | [1.432, 1.444] | 1.406–1.452 | meets 1.05× |
| write:strings_escape_heavy.json | 0.37 | 0.54 | 1.451× | [1.447, 1.453] | 1.443–1.464 | meets 1.05× |
| write:gsoc-2018.json | 6.93 | 14.23 | 2.056× | [2.050, 2.062] | 1.978–2.066 | meets 1.05× |
| parse:strings_escape_heavy.json | 0.31 | 1.12 | 3.571× | [3.563, 3.578] | 3.478–3.573 | meets 1.05× |

Scalar build (`-DHYPERJSON_FORCE_SCALAR`) against yyjson's normal build (yyjson has no SIMD
code; layout spread not measured for this build):


| Workload | yyjson GB/s | hyperjson GB/s | Ratio | 95% CI (launch-aware) | Layout range (8 builds) | Result |
| --- | ---: | ---: | ---: | --- | --- | --- |
| parse:twitter.json | 5.18 | 1.91 | 0.368× | [0.367, 0.369] | not measured | loss |
| parse:citm_catalog.json | 5.55 | 2.12 | 0.383× | [0.382, 0.383] | not measured | loss |
| parse:github_events.json | 5.30 | 2.22 | 0.419× | [0.418, 0.420] | not measured | loss |
| parse:gsoc-2018.json | 5.35 | 2.42 | 0.453× | [0.451, 0.454] | not measured | loss |
| parse:update-center.json | 4.43 | 2.11 | 0.476× | [0.474, 0.477] | not measured | loss |
| parse:tiny_objects.json | 2.36 | 1.14 | 0.480× | [0.477, 0.482] | not measured | loss |
| parse:records.json | 2.87 | 1.39 | 0.481× | [0.478, 0.484] | not measured | loss |
| serde:user_records_10MB | 2.52 | 1.38 | 0.544× | [0.541, 0.549] | not measured | loss |
| parse:canada.json | 2.24 | 1.22 | 0.546× | [0.545, 0.547] | not measured | loss |
| parse:mesh.json | 1.93 | 1.12 | 0.579× | [0.575, 0.586] | not measured | loss |
| write:gsoc-2018.json | 6.89 | 4.24 | 0.615× | [0.614, 0.616] | not measured | loss |
| write:records.json | 4.35 | 3.31 | 0.761× | [0.760, 0.762] | not measured | loss |
| write:mesh.json | 2.23 | 1.79 | 0.805× | [0.803, 0.808] | not measured | loss |
| write:canada.json | 1.65 | 1.38 | 0.838× | [0.835, 0.842] | not measured | loss |
| write:tiny_objects.json | 2.99 | 2.70 | 0.895× | [0.891, 0.899] | not measured | loss |
| write:citm_catalog.json | 18.01 | 16.56 | 0.919× | [0.918, 0.920] | not measured | loss |
| write:github_events.json | 10.31 | 10.15 | 0.986× | [0.983, 0.989] | not measured | loss |
| write:twitter.json | 9.27 | 10.15 | 1.095× | [1.092, 1.097] | not measured | meets 1.05× |
| write:update-center.json | 7.46 | 8.39 | 1.122× | [1.116, 1.128] | not measured | meets 1.05× |
| write:strings_escape_heavy.json | 0.37 | 0.44 | 1.171× | [1.165, 1.182] | not measured | meets 1.05× |
| parse:strings_escape_heavy.json | 0.31 | 0.59 | 1.903× | [1.895, 1.910] | not measured | meets 1.05× |

Changes from the earlier 3-launch report: with 20 launches, parse mesh moved from 0.966× to
1.034× and parse twitter from 1.014× to 0.988×; the layout experiment shows both are within
code-placement noise (§0 table, last two columns). No other verdict changed.

**Other platforms (one CI run each, time only, not paired; BOTTLENECK_REPORT.md §3.0.1):** on
Linux with gcc 13 hyperjson loses more widely. On x86-64 (EPYC 7763, AVX2) writes of gsoc-2018,
records and tiny_objects run at 0.50–0.51× of yyjson, where the M5 shows 2.06×, 0.77× and 0.95×;
on Neoverse-N2 most parses lose (0.57–0.96×). The writer's page faults on glibc are the leading
measured explanation for the write losses. These results are as much a part of the status as
the M5 table: the objective covers every supported architecture.

**Root causes, by the counters (Neoverse-N2, BOTTLENECK_REPORT.md §3.0):** dense parsing executes
more instructions per event than yyjson (validation alone equals yyjson's whole build; the DOM
adds 65%); writing executes fewer instructions but stalls longer; the struct reader executes 20%
more instructions than a hand-written visitor; the scalar tier executes 2.5–3× yyjson's
instructions.

## 1. Executive results (3-launch report at `b0b6155`, kept for the record)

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
| escape table + fixed copies (`b0b6155`) | serialize strings_escape_heavy, SIMD | 0.711× | 1.463× |
| same | same, scalar build | 0.829× | 1.171× |
| SWAR stage 1 + ASCII UTF-8 fast path (`1af9354`) | build tree citm, scalar build | 0.185× | 0.386× |
| same | build tree twitter, scalar build | 0.191× | 0.368× |
| same | struct mapping, scalar build | 0.345× | 0.541× |

Earlier in the same session, before this baseline: Dragonbox double printing, SIMD digit
conversion, one-switch writer dispatch, compile-time serde field tables and the flat-struct
reader (commits `bf671cc` to `b78cabc`); those are already inside the baseline numbers.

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
* Revisions: baseline hyperjson `b78cabc`; final measured code `b0b6155`; yyjson 0.10.0.
* Raw results: `bench/results/baseline-b78cabc.csv` (before), `bench/results/escape-table.csv`
  (after, measured on the code committed as `b0b6155`), intermediate runs alongside, rejected
  experiments in `bench/results/experiments/`. Each `.md`/`.json` is derived from its `.csv` by
  `tools/paired_stats.py`.

## 3. Performance investigation

See BOTTLENECK_REPORT.md: stage-by-stage decomposition of tree building (§3.1), per-primitive
write costs (§3.2), struct mapping ablations (§3.3), the scalar tier (§3.4), the ranking (§4)
and the intervention map (§5).

## 4. Implemented optimizations

### 4.1 Portable tier: SWAR stage 1 and ASCII fast path (`1af9354`, kept)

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

### 4.2 Escaping: fixed-size copies and an escape table (`b0b6155`, kept)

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

### 4.5 Short decimals by Clinger's fast path (`f6b211d`, kept)

**Bottleneck (measured).** Per-element timing on the M5 (arrays of 100,000 elements, minimum of
200 runs, tree build): a short decimal such as `123.45` costs hyperjson 12.9 ns against
yyjson's 6.9 ns, the largest per-element gap of any JSON value; SAX alone already costs
13.7 ns, so the cost is in number parsing, not in the tape. Integers of 3-6 digits, strings
and small objects were at or below yyjson. Every decimal went through Eisel-Lemire (a 128-bit
multiply and normalization), even when the number is exact in a double.

**Implementation.** A token with 1-7 integer digits, 1-7 fraction digits and no exponent has at
most 14 significant digits, so its digits form one integer m < 2^53. m and 10^f (f <= 7) are
exact doubles, and IEEE 754 rounds the single division m / 10^f correctly (Clinger, 1990): the
same correctly rounded value as Eisel-Lemire, for one division. On NEON the test sits inside the
fixed-window path after the fraction length is known, so long numbers pay one compare; numbers
with 4-7 integer digits get their own test before the general path. A first version tested
every number up front and cost canada about 4% (about ten extra instructions per 17-digit
number); it was restructured before commit. Builds whose doubles use extended-precision
intermediates (`FLT_EVAL_METHOD != 0`) keep the old paths.

**Correctness.** Test 18 compares 1,000,000 random short decimals and their 8-digit neighbours
with `strtod`, bit for bit, through `parse_double_fast` and `parse_number`; a deliberately wrong
fast path fails the suite. All suites pass on NEON, scalar, SSE4.2 (Rosetta) and ASan+UBSan;
the three standalone fuzzers ran 29,741 seeds + 100,000 mutations each with no mismatch.

**Measurement.** The machine carried an unrelated load (load average about 9) during these
runs, so the before/after comparison interleaves launches of the old and new binaries
(`bench/results/experiments/clinger-ab.*`, 8 launches × 31 pairs each):

| Workload | Before (vs yyjson) | After | Change |
| --- | ---: | ---: | ---: |
| parse records, SIMD | 0.748× | 0.804× | **+7.6%** |
| parse records, scalar | 0.463× | 0.471× | +1.8% |
| parse canada, SIMD | 0.964× | 0.950× | −1.4% (within noise) |
| parse marine_ik, SIMD (not in the paired suite; minimum of 6 interleaved launches) | 0.94× | 1.10× | about +17% |
| every other workload, both builds | | | within ±5% (the writer rows, whose code did not change, moved by up to ±5%: that is the noise band of this run) |

Instruction counts on Neoverse-N2 (`counters` workflow, deterministic unlike its cycle counts,
which differed by 30-65% on every file between the two CI runs): records −4.0% per parse
(about 60 fewer per short double), canada +1.2% (the added compare), other files −0.9% to
+0.8%.

**Regression check.** No workload outside the noise band; canada's −1.4% and +1.2% instructions
are the cost on long numbers. records remains a loss (0.80×): its other gap is per-token
overhead (BOTTLENECK_REPORT.md §3.0).

### 4.6 Writer container frames in a local array (`a6fbede`, kept)

**Bottleneck (measured).** Per-element write cost on the M5 (quiet machine, minimum of 120
runs): `[1,2]` 5.29 ns against yyjson's 3.20 ns, the largest per-element write gap. Every
non-empty container pushed and popped a `std::vector` (allocated on every write) and, when
closed, reloaded its parent's end word from the tape to learn whether the parent is an
object: a load that the next element's handling waits on.

**Implementation.** Frames for the first 64 levels live in a local array (deeper levels spill to
the heap) and store `end << 1 | is_object`, so closing a container reads no tape word.

**Correctness.** New dom test 11 writes documents 1-300 levels deep whose levels alternate
objects and arrays with a sibling after each child (compact output must equal the input;
pretty output must read back to it); a mutation that loses the object bit past level 64 fails
the suite. All tiers pass (native, scalar, SSE4.2, ASan+UBSan, conformance, C, Python,
exhaustive); standalone fuzzers 29,741 seeds + 100,000 mutations each, no mismatch.

**Measurement** (`bench/results/experiments/writer-frames-ab.*`, old and new interleaved, 10
launches, load average about 2):

| Workload | Before (vs yyjson) | After | Change |
| --- | ---: | ---: | ---: |
| write tiny_objects, SIMD | 0.963× | 1.116× | +15.9% (now a win) |
| write citm_catalog, SIMD | 0.926× | 1.035× | +11.8% (now ahead, below 1.05×) |
| write tiny_objects, scalar | 0.893× | 1.065× | +19.2% |
| write citm_catalog, scalar | 0.925× | 1.045× | +13.0% |
| every other workload, both builds | | | within ±2.5% |

### 4.7 Pretty output: indents as 16-byte stores (`eccebbd`, kept)

**Bottleneck (measured).** `bench_dom` at `aed534f` showed pretty-printing behind yyjson on
tiny_objects (0.50×), records (0.62×), mesh and citm_catalog (0.75×); the paired suite only
covers compact output, so this had not been seen. Every line of pretty output called `memset`
for an indent of a few bytes, one or two calls per element.

**Implementation.** The indent is written as 16-byte stores of spaces; the last store may pass it
by up to 15 bytes, inside the 64 bytes of slack that the `ensure()` before every newline keeps.

**Correctness.** Output is byte-identical to the previous writer on all 40 corpus files at
indents 1, 2, 4 and 8 (362 MB, through `write(&len)` and `to_string`); all tiers pass.

**Measurement** (`bench/results/experiments/pretty-indent-ab.*`, hyperjson indent 4 against
`YYJSON_WRITE_PRETTY`, 6 interleaved launches, minimum of 100 runs each; not paired):

| Pretty write | Before (vs yyjson) | After |
| --- | ---: | ---: |
| citm_catalog | 0.748× | 1.178× |
| update-center | 0.912× | 1.391× |
| github_events | 0.921× | 1.262× |
| twitter | 1.046× | 1.536× |
| canada | 1.008× | 1.125× |
| gsoc-2018 | 1.757× | 1.970× |
| tiny_objects | 0.518× | 0.756× |
| records | 0.614× | 0.733× |
| mesh | 0.749× | 0.888× |

### 4.8 Doubles with up to 8 decimals skip the shortest-digit search (kept)

**Bottleneck (measured).** Writing records.json ran at 0.77× yyjson. Splitting the file by field
put the whole gap on its one double per record (`"score":0.37`): without it the rest wrote at
0.97×; with a constant `0.5` in its place hyperjson still paid about 9 ns per double against
yyjson's 5 ns, although a plain array of the same doubles costs both about 9 ns. Inside an
object the double's latency is not hidden by the surrounding writes, and about 6.7 ns of it is
the Dragonbox search (measured by replacing it with a fixed digit source).

**Implementation.** Before the search, `write_double` tries r = round(v * 10^8). If
v * 10^8 < 2^50, at most one number with 8 decimals rounds to v, because the rounding interval
of v is narrower than 10^-8. So if r / 10^8 == v (one correctly rounded division of exact
operands; guarded by `FLT_EVAL_METHOD == 0` like the parser's Clinger path), r's digits with
the trailing zeros removed are the shortest representation, the same digits Dragonbox returns.
Other values fall through to Dragonbox. The function is now forced inline: without that, mesh,
whose doubles fail the check, lost 2-3%.

**Rejected alongside.** Copying a string's quotes from the input in the same 16-byte copy as
its text gave records +3% but cost github_events and update-center 3-4% (strings of 15-16
bytes moved to the 32-byte path; limiting it to 14 bytes still cost 3%).

**Correctness.** 35.9M values that take the new path match Dragonbox digit for digit; tests/write.cpp
test 2 adds 9M cases (short decimals, their neighbours either side, the 2^50 edge) checked
against `std::to_chars` and for round trip; all tiers pass.

**Measurement** (`bench/results/experiments/double-8dec-ab.*`, old `6797a95` and new binaries,
10 launches interleaved, paired against yyjson):

| Write | Before | After | Change |
| --- | ---: | ---: | ---: |
| records | 0.773× | 0.884× | +14.3% |
| tiny_objects | 1.052× | 1.106× | +5.1% |
| canada | 0.955× | 1.002× | +4.9% |
| mesh | 0.889× | 0.931× | +4.7% |
| citm_catalog | 1.039× | 1.016× | -2.2% |
| github_events | 1.244× | 1.223× | -1.7% |
| gsoc-2018 | 2.053× | 2.032× | -1.0% |

Parse rows, whose code did not change, moved by up to 1.9% between the two binaries; read the
three small write losses against that layout noise. The scalar build gains the same: records
+14.9%, canada +3.0%, mesh +2.6%.

### 4.9 Pretty output sized once, no per-element room checks (kept)

**Bottleneck (measured).** Compact output sizes its buffer once (6 bytes per input byte) and
writes with no checks; pretty output took the checked path, which computes a worst case and
tests the room before every element. Writing the same tree pretty-printed into a buffer known
to be large enough, with the unchecked writer, moved tiny_objects from 0.76× to 1.09× of
yyjson and records from 0.82× to 0.96×.

**Implementation.** The tape builder keeps the deepest stack position it reaches (one compare
per container opened) and the Document stores it. Pretty output adds to the compact text at
most one newline, its indent (that many levels at most) and the space after a key per tape
word, so `6 * input + words * (2 + indent * depth) + 64` bounds it. When that bound is at most
32 bytes per input byte (indent up to 64, inputs up to 32 MB), the buffer is sized once and
the unchecked writer runs; deep or wide-indent documents keep the checked path.

**Correctness.** Output is byte-identical to the previous writer on all 40 corpus files at
indents 1, 2, 4, 8 and 64, through `write`, `write_to` and `to_string`, for the root and a
nested value (3.4 GB), built with ASan and UBSan; all tiers pass.

**Measurement** (`bench/results/experiments/pretty-unchecked-ab.*`, before and after binaries,
6 interleaved launches, minimum of 60 runs each, hyperjson indent 4 against
`YYJSON_WRITE_PRETTY`; the paired suite ran alongside to check parsing):

| Pretty write | Before (vs yyjson) | After |
| --- | ---: | ---: |
| tiny_objects | 0.742× | 1.111× |
| records | 0.813× | 0.944× |
| mesh | 0.893× | 0.961× |
| canada | 1.160× | 1.327× |
| citm_catalog | 1.239× | 1.466× |
| github_events | 1.236× | 1.429× |
| update-center | 1.380× | 1.671× |
| twitter | 1.519× | 1.801× |
| gsoc-2018 | 1.954× | 2.109× |

Parse ratios in the paired run moved between -1.3% (tiny_objects) and +3.0% (records); compact
writes, whose code did not change, moved up to +5%. Both are within the layout noise of §5.3.

### 4.10 Portable build: events found byte by byte instead of through 64-bit class masks (kept)

**Bottleneck (measured).** In the portable build (`-DHYPERJSON_FORCE_SCALAR`) the grammar check
alone took 2.2-2.4× as long as yyjson's whole parse (twitter.json 291 µs against 123 µs; the
tape added only 5-15%). Stage 1 classifies every byte of every 64-byte block into several
masks: 64 table loads, then 3-5 SWAR mask builds of eight words each and a prefix XOR, about
6-8 word operations per input byte, string bytes included. yyjson walks the text once and
skips string bytes several at a time. A separate whole-input UTF-8 pass added 84-126 µs more
(30-60% of yyjson's parse), most of it on pure ASCII.

**Implementation.** Without SIMD, `sax_run` reads the input directly; the automaton is
unchanged. The next event is the next byte that is not whitespace (indentation skipped eight
spaces per step); the automaton checks that byte, so nothing is classified twice. A string's
end is found by scanning eight bytes per load for a quote, a backslash or a control byte;
each such byte of a word is handled in order, an escape is checked with `valid_escape_at`.
A number's end is the first of `, } ] space \n \r \t` (the bytes `ends_number` accepts),
found eight bytes at a time. UTF-8 is checked only inside strings that contain a byte
>= 0x80 (outside strings such a byte is already a syntax error), by a validator that uses the
closing quote as its bound (`validate_utf8_string`).

**Correctness.** Every byte handed to the automaton is one Stage1 reports, and the errors are
the same, checked by a differential run: the 29,741-file fuzz corpus, all corpus files and 3
million mutated documents (quotes, backslashes, control bytes, invalid and valid multi-byte
UTF-8, whitespace inserted, deleted or replaced), each under four option sets (default,
`allow_invalid_unicode`, `allow_trailing_commas` + `allow_nan_inf`, no UTF-8 check), through
`Document::parse`, `parse_sax` and `parse_sax_many`: error code and tree hash identical to the
NEON build on all 12,119,036 results, the portable side built with ASan and UBSan. The first
run found one difference, a control byte right after a backslash (`UnescapedControlChar` in
Stage1, `InvalidSyntax` here), fixed and added to tests/core.cpp. All tiers pass.

**Rejected alongside.** Branch-free escape masks per word (Stage1's carry arithmetic on eight
bits): escape-heavy text +12%, but gsoc-2018 -11%; real data has few escapes.

**Measurement** (`bench/results/experiments/scalar-bytewise-ab.*`, portable binaries before
and after, 10 launches interleaved, paired against yyjson's normal build; the NEON build was
run alongside, 5 launches, and did not change: every row within ±0.7%):

| Portable build, build a tree | Before | After | Change |
| --- | ---: | ---: | ---: |
| gsoc-2018 | 0.453× | 1.103× | +143% |
| citm_catalog | 0.383× | 0.789× | +106% |
| github_events | 0.421× | 0.663× | +58% |
| twitter | 0.374× | 0.578× | +55% |
| update-center | 0.483× | 0.647× | +34% |
| tiny_objects | 0.485× | 0.593× | +22% |
| canada | 0.539× | 0.657× | +22% |
| records | 0.522× | 0.547× | +5% |
| mesh | 0.602× | 0.618× | +3% |
| strings_escape_heavy | 1.921× | 1.181× | -39% |
| struct mapping (serde) | 0.590× | 0.679× | +15% |

Escape-heavy text (a backslash every three bytes) loses because each escape is now a branch
rather than a bit in a mask; it stays ahead of yyjson. The portable build is still behind on
the other files: what remains is per token (records, tiny_objects, mesh, canada: number
parsing and the tape) and, on twitter, the UTF-8 check of its many non-ASCII strings.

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
build/bench_paired data out.csv simd 1 31 # one launch of the SIMD build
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
