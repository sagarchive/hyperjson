# Benchmark methodology

How hyperjson is compared with yyjson 0.10.0, what the reported numbers mean, and what they do
not cover. Results live in `bench/results/`; every report there has a `.csv` (raw samples), a
`.json` and `.md` (statistics) and, from `af2238b` on, a `.meta.json` (what was measured).

## 1. What is timed

`bench/paired.cpp` runs 21 workloads per build:

| Workload | hyperjson | yyjson |
| --- | --- | --- |
| `parse:F` (10 files) | `Document::parse(text)`: copies the input, builds the tape | `yyjson_read(text, len, 0)` + `yyjson_doc_free` |
| `write:F` (10 files) | `Value::write(&len)` on a built tree, result freed | `yyjson_write(doc, 0, &len)`, result freed |
| `serde:user_records_10MB` | `from_json` into `std::vector<User>` | `yyjson_read` + a hand-written field copy into the same structs |

Both sides do the same work, allocation included. Before anything is timed, each workload's
results are checked to agree: the two trees must be equal (`yyjson_equals` on hyperjson's
output read back), both writers' output must read back to the same value, and the struct
readers must produce identical `User` values for **every field of all 50,000 records** (until
`af2238b` only the record count and three sampled fields were compared).

Builds: `simd` is `-O3 -march=native`; `scalar` is `-O3 -DHYPERJSON_FORCE_SCALAR` (no SIMD
code in hyperjson). yyjson is built once, `-O3 -march=native`; it has no SIMD paths, so the
same object is the peer for both builds. The compiler and every flag are recorded in
`<run>.meta.json`, together with the git revision (and any uncommitted files), the machine,
OS version, power source and the SHA-256 of every fixture.

## 2. Pairs, samples and launches

* One **timing** repeats an operation until it lasts about 10 ms and reports ns per operation.
* One **pair** is a hyperjson timing and a yyjson timing of the same workload taken back to
  back. Even-numbered pairs run hyperjson first, odd-numbered ones yyjson first, so a slow drift
  (heat, frequency) does not favour one side.
* One **launch** is one process running all workloads with 31 pairs each.
* `make bench-paired` runs **20 launches** (3 before `af2238b`) of each build, alternating the
  SIMD and scalar processes. On macOS the process asks for the user-interactive QoS class,
  which prefers performance cores; macOS offers no hard pinning.

The ratio of a pair is `yyjson ns / hyperjson ns` (above 1: hyperjson faster). The reported
ratio of a workload is the **median of its pair ratios**. Throughputs are medians of input
bytes / ns.

## 3. Confidence intervals

`tools/paired_stats.py` reports two 95% intervals for that median.

**Flat (historical).** Pairs are resampled with replacement, all pooled, 10,000 times; the
interval is the 2.5th to 97.5th percentile of the resampled medians. This is the interval
every report before `af2238b` used, and the script still computes it identically (same seed,
same code), so old CSVs reproduce their old reports exactly.

It treats every pair as independent. They are not: pairs from one launch share that process's
code placement in memory, its heap layout, the core the scheduler gave it and the machine's
state at that time. Launch medians differ by more than the pair-to-pair noise predicts, so the
flat interval is too narrow.

**Launch-aware (primary from `af2238b`).** A two-stage bootstrap: launches are resampled with
replacement, then pairs are resampled within each chosen launch; the statistic is the median
of the pooled pairs; 4,000 resamples, fixed seed. hyperjson/yyjson pairing is kept (a pair is
never split). This interval is what the verdict and the "meets 1.05×" column use. It needs
many launches to be meaningful, which is why the default went from 3 to 20.

Each workload also lists its per-launch medians (lowest and highest in the table, all of them
in the JSON) and the count of pair ratios more than 3 median absolute deviations from the
median. Outliers are counted, never removed.

**Verdict:** "win" if the launch-aware interval lies entirely above 1.0, "lose" if entirely
below, otherwise "indistinguishable". **Meets target:** median ≥ 1.05 and launch-aware interval
entirely above 1.0. The geometric mean over workloads is printed as a supplementary figure
only; no conclusion rests on it.

## 4. Code-layout noise (between builds)

Neither interval covers variation between **builds**. Changing unrelated code moves where hot
loops sit relative to cache lines and fetch blocks, and that alone moved unchanged workloads by
up to 5% between builds in earlier runs.

`make bench-layout` measures this directly: the unchanged SIMD source is built 8 times with
its code at different offsets (0, 16, 32 or 48 bytes of never-executed padding ahead of it,
which moves the hot functions by 0, 36, 52 or 68 bytes on arm64, times two link orders that
also move yyjson), and the launches interleave all eight builds. The report's second table
gives, per workload, the lowest and highest build median and their spread.

Measured at `af2238b` (8 builds × 5 launches × 31 pairs, `bench/results/head-af2238b-layout.md`):

| Workload | Lowest build | Highest build | Spread | SD of build medians | Mean launch-aware CI half-width |
| --- | ---: | ---: | ---: | ---: | ---: |
| write tiny_objects | 0.896× | 0.947× | 5.7% | 0.017 | 0.008 |
| serde user_records | 0.860× | 0.907× | 5.5% | 0.016 | 0.013 |
| parse mesh | 0.987× | 1.040× | 5.4% | 0.021 | 0.021 |
| parse tiny_objects | 0.720× | 0.753× | 4.6% | 0.012 | 0.009 |
| write mesh | 0.882× | 0.923× | 4.6% | 0.012 | 0.006 |
| write gsoc-2018 | 1.978× | 2.066× | 4.4% | 0.029 | 0.014 |
| parse twitter | 0.988× | 1.013× | 2.6% | 0.011 | 0.009 |
| parse canada | 0.996× | 1.010× | 1.4% | 0.004 | 0.003 |
| write records | 0.775× | 0.782× | 0.8% | 0.002 | 0.003 |

(all 21 workloads in the report). Code placement alone moves a workload's ratio by 0.8% to
5.7%, and on most workloads the spread of build medians is larger than the within-build CI.
Three verdicts change sign between placements of identical code: parse mesh, parse twitter and
parse canada are wins in some builds and losses in others. Those three are reported as
"within layout noise", whatever one build's CI says.

Consequences for claims:

* A before/after difference smaller than the layout spread of that workload is **not
  attributable to the change** from one build of each side, whatever its CI says.
* An optimization is accepted only when its gain exceeds the layout spread of the workloads it
  targets and no other workload falls by more than its own spread; for gains under about 5%,
  confirmation needs the change measured in more than one layout (`bench-layout` on both
  revisions) or on a second architecture.

## 5. Hardware counters

`bench/counters.cpp` reads cycles, instructions, branches, branch misses, L1D misses and
dispatch stalls per operation, in process, around each operation's timed loop, and splits the
parse into stages (validation, SAX with an empty visitor, one store per event, a back-patched
container stack, the full tape) next to yyjson's read, both writers, and three struct readers.

* **macOS:** Apple's kperf interface, which needs root: `sudo build/bench_counters data out.csv simd`.
  Without root it reports time only.
* **Linux:** `perf_event_open` (user-space events, multiplexing scaled). The `counters` GitHub
  workflow runs it on the x86-64 and arm64 runners, after first recording whether the runner
  exposes a PMU (`perf list`, `perf stat`), and adds `perf stat -d -d` and `perf record`
  profiles of the losing workloads. All files are uploaded as artifacts.

## 6. Limitations

* One machine for the paired tables: Apple M5 (section 1 of [BOTTLENECK_REPORT.md](BOTTLENECK_REPORT.md)). Results on
  x86 come from shared CI virtual machines, which are noisier and whose CPU model varies
  between runs; they are used for counter ratios within one run, not for paired verdicts.
* macOS offers no core pinning and no way to fix the clock; QoS and alternating order reduce
  but do not remove that noise.
* Fixtures are ten files plus one generated struct input. Shapes outside them (very deep
  nesting, huge strings, NDJSON) are not covered by these tables.
* yyjson is compared at its defaults (`flags = 0`); hyperjson at its defaults (UTF-8
  validated, input copied).

## 7. Reproducing

```sh
make fetch-real                       # fixtures, yyjson 0.10.0, generated corpora
make bench-paired                     # 20 launches x 31 pairs, SIMD and scalar (about 9 minutes on the M5)
make bench-layout                     # build-to-build spread, 8 builds x 5 launches (about 20 minutes)
make bench-counters && sudo build/bench_counters data counters.csv simd   # macOS counters
python3 -I tools/paired_stats.py bench/results/<run>.csv bench/results/<run>   # re-analyse
```
