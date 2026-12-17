# Benchmarks

How hyperjson is compared with yyjson 0.10.0, what the numbers mean, and what they do not cover.

## Method

`bench/paired.cpp` runs 21 workloads. Both libraries do the same work, allocation included:

| Workload | hyperjson | yyjson |
| --- | --- | --- |
| Build a tree (10 files) | `Document::parse(text)`: copies the input, builds the tape | `yyjson_read(text, len, 0)` and `yyjson_doc_free` |
| Serialize a tree (10 files) | `Value::write(&len)` on a built tree, result freed | `yyjson_write(doc, 0, &len)`, result freed |
| Struct mapping | `from_json` into `std::vector<User>` | `yyjson_read` and a hand-written copy into the same structs |

Before anything is timed, the results are checked to agree: both trees must be equal, both
writers' output must read back to the same value, and the two struct readers must produce
identical values for every field of all 50,000 records.

- A **timing** repeats an operation until it lasts about 10 ms and reports ns per operation.
- A **pair** is one hyperjson timing and one yyjson timing of the same workload, taken back to
  back, alternating which goes first.
- A **launch** is one process running every workload with 31 pairs each. `make bench-paired`
  runs 20 launches of the SIMD build and the no-SIMD build (`-DHYPERJSON_FORCE_SCALAR`).
- The reported ratio is the **median of the pair ratios** (yyjson time / hyperjson time; above
  1.0, hyperjson is faster). The 95% confidence interval comes from a two-stage bootstrap:
  launches are resampled, then pairs within each chosen launch, because pairs from one launch
  share code placement, heap layout and core assignment. `tools/paired_stats.py` computes it.

Builds use `-O3 -march=native`; yyjson is built the same way once and serves as the peer for
both. The compiler, flags, git revision, machine and a hash of every input file are written
next to each run (`tools/bench_meta.py`).

## Results

Apple silicon, Apple Clang, SIMD build unless stated. Above 1.0 hyperjson is faster.

| Workload | hyperjson / yyjson | No-SIMD build |
| --- | ---: | ---: |
| Build a tree, canada | 1.20× | 1.21× |
| Build a tree, citm_catalog | 1.31× | 1.31× |
| Build a tree, github_events | 1.29× | 1.29× |
| Build a tree, gsoc-2018 | 1.81× | 1.67× |
| Build a tree, mesh | 1.11× | 1.09× |
| Build a tree, records | 1.15× | 1.20× |
| Build a tree, strings_escape_heavy | 3.64× | 1.40× |
| Build a tree, tiny_objects | 1.10× | 1.09× |
| Build a tree, twitter | 1.14× | 1.13× |
| Build a tree, update-center | 1.27× | 1.30× |
| Serialize a tree, canada | 1.31× | 1.15× |
| Serialize a tree, citm_catalog | 1.19× | 1.20× |
| Serialize a tree, github_events | 1.46× | 1.47× |
| Serialize a tree, gsoc-2018 | 2.71× | 1.90× |
| Serialize a tree, mesh | 1.49× | 1.36× |
| Serialize a tree, records | 1.34× | 1.33× |
| Serialize a tree, strings_escape_heavy | 7.25× | 8.10× |
| Serialize a tree, tiny_objects | 1.15× | 1.19× |
| Serialize a tree, twitter | 1.70× | 1.78× |
| Serialize a tree, update-center | 2.02× | 1.94× |
| Struct mapping, user_records | 1.55× | 1.61× |

Files are described in `bench/gen_corpora.py` (generated) and `make fetch-real` (real-world).

## Noise between builds

The confidence interval covers sampling noise, not code placement: changing unrelated code moves
hot loops relative to cache lines and shifts a workload's ratio by up to 6.7% between builds
(`citm_catalog` writing; most workloads vary by 1% to 5%). `make bench-layout` measures this across
eight builds with different code offsets and link orders. Every workload stays at or above 1.07×
of yyjson in the worst of the eight builds (`parse:mesh` 1.07×, `parse:tiny_objects` 1.07×,
`parse:twitter` 1.12×, `write:tiny_objects` 1.13×, `serde:user_records_10MB` 1.49×).

## Hardware counters

`bench/counters.cpp` reads cycles, instructions, branches, branch misses and cache misses per
operation, split by parse stage, next to yyjson. On macOS it needs root (`sudo build/bench_counters
data counters.csv simd`); on Linux it uses `perf_event_open`.

## Limitations

- One machine for the paired tables. x86-64 throughput is not reported: shared CI runners are
  too noisy for paired comparisons.
- macOS offers no core pinning and no way to fix the clock.
- Shapes outside the fixtures (very deep nesting, huge strings, NDJSON) are not in these tables.
- yyjson runs with default flags; hyperjson with defaults (UTF-8 validated, input copied).

## Reproducing

```sh
make fetch-real        # fixtures, yyjson, generated corpora
make bench-paired      # 20 launches x 31 pairs, SIMD and no-SIMD builds; writes build/paired.*
make bench-layout      # build-to-build spread
python3 -I tools/paired_stats.py build/paired.csv build/paired   # re-analyse raw samples
```
