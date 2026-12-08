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

Apple M5, Apple Clang, SIMD build unless stated. Above 1.0 hyperjson is faster.

| Workload | hyperjson / yyjson | No-SIMD build |
| --- | ---: | ---: |
| Build a tree, canada | 0.98× | 1.17× |
| Build a tree, citm_catalog | 1.00× | 0.91× |
| Build a tree, github_events | 1.14× | 0.82× |
| Build a tree, gsoc-2018 | 1.47× | 1.33× |
| Build a tree, mesh | 0.99× | 1.13× |
| Build a tree, records | 0.96× | 1.02× |
| Build a tree, strings_escape_heavy | 3.57× | 1.22× |
| Build a tree, tiny_objects | 0.89× | 0.90× |
| Build a tree, twitter | 1.02× | 0.67× |
| Build a tree, update-center | 1.14× | 0.96× |
| Serialize a tree, canada | 1.00× | 0.87× |
| Serialize a tree, citm_catalog | 1.04× | 1.00× |
| Serialize a tree, github_events | 1.24× | 1.15× |
| Serialize a tree, gsoc-2018 | 2.02× | 1.43× |
| Serialize a tree, mesh | 1.11× | 0.95× |
| Serialize a tree, records | 0.89× | 0.87× |
| Serialize a tree, strings_escape_heavy | 1.47× | 1.60× |
| Serialize a tree, tiny_objects | 1.12× | 1.05× |
| Serialize a tree, twitter | 1.28× | 1.26× |
| Serialize a tree, update-center | 1.34× | 1.25× |
| Struct mapping, user_records | 1.10× | 1.25× |

Files are described in `bench/gen_corpora.py` (generated) and `make fetch-real` (real-world).

## Noise between builds

The confidence interval covers sampling noise, not the effect of code placement: changing
unrelated code moves hot loops relative to cache lines and shifts a workload's ratio by up to
5.7% between builds. `make bench-layout` measures this by building the unchanged source with
code at different offsets and link orders. Ratios within about 5% of 1.0 (mesh, twitter,
canada, citm_catalog, records parsing) are therefore reported as level, whatever one build's interval
says, and an optimization counts only when its gain exceeds that spread for the workloads it
targets.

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
