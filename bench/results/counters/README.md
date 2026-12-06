# Hardware counters from GitHub's Linux runners

Produced by the `counters` workflow (`.github/workflows/counters.yml`, `bench/counters.cpp`) at
commit `af2238b`, run 47674417484, 2026-12-06. Compiler: g++ 13, `-O3 -std=c++20 -g` plus the
ISA flags in each build label.

| Directory | Runner | PMU | Contents |
| --- | --- | --- | --- |
| `linux-arm64-neoverse-n2/` | `ubuntu-24.04-arm`, Neoverse-N2 | `armv8_pmuv3_0`: cycles, instructions, branches, branch misses, cache references and misses, L1D refills, front- and back-end stall cycles | counters per operation (`counters.csv`), `perf stat -d -d` and `perf record` symbol profiles of the losing workloads |
| `linux-x86_64-epyc-7763/` | `ubuntu-24.04`, AMD EPYC 7763 (VM) | none: the VM exposes only software events (`perf stat`: "The cycles event is not supported") | time per operation only, for native (AVX2), SSE4.2, AVX2 and scalar builds |

`counters.csv` rows: `platform,build,workload,op,metric,per_op,bytes,events`; `per_op` is the
median over 7 rounds of the metric divided by repetitions. `events` is the file's SAX event
count. Small negative values are counter noise around zero. The `perf record` and `perf stat`
files were collected with `HJ_ONLY` set; they still include the harness's setup work (every
file is parsed once for the event count and the correctness checks), so read their percentages
for the hot functions only.
