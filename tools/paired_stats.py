"""Statistics for bench_paired's raw samples: medians, paired ratios, bootstrap confidence intervals.

    python3 -I tools/paired_stats.py bench/results/paired.csv bench/results/paired_report

Input CSV rows: build,launch,workload,lib,sample,ns_per_op,bytes. A pair is the hyperjson and
yyjson timings with the same (build, launch, workload, sample); they ran back to back.

Per (build, workload):
  - median throughput of each library (GB/s = bytes / ns)
  - ratio = hyperjson throughput / yyjson throughput, taken per pair (yy_ns / hj_ns); the
    reported ratio is the median of the pair ratios
  - 95% CI of that median: paired bootstrap (pairs resampled with replacement, 10,000 times,
    fixed seed so the report reproduces exactly), percentile interval
  - spread: interquartile range of the pair ratios; outliers: pair ratios more than 3 median
    absolute deviations from the median (counted and reported, never dropped)
  - verdict: "win" if the CI lies above 1.0, "lose" if it lies below, otherwise
    "indistinguishable"
Writes <prefix>.md and <prefix>.json. Standard library only.
"""
import csv
import json
import math
import random
import statistics
import sys
from collections import defaultdict


def percentile(xs, p):
    xs = sorted(xs)
    k = (len(xs) - 1) * p
    lo, hi = math.floor(k), math.ceil(k)
    return xs[lo] + (xs[hi] - xs[lo]) * (k - lo)


def main(path, prefix):
    pairs = defaultdict(dict)  # (build, workload) -> {(launch, sample): {lib: (ns, bytes)}}
    with open(path) as f:
        for row in csv.reader(f):
            if not row or row[0] == "build":
                continue
            build, launch, workload, lib, sample, ns, nbytes = row
            pairs[(build, workload)].setdefault((launch, sample), {})[lib] = (float(ns), int(nbytes))

    rng = random.Random(20261206)
    results = []
    for (build, workload), ps in sorted(pairs.items()):
        complete = [v for v in ps.values() if "hyperjson" in v and "yyjson" in v]
        if not complete:
            continue
        nbytes = complete[0]["hyperjson"][1]
        hj = [nbytes / v["hyperjson"][0] for v in complete]  # bytes per ns = GB/s
        yy = [nbytes / v["yyjson"][0] for v in complete]
        ratios = [v["yyjson"][0] / v["hyperjson"][0] for v in complete]
        med = statistics.median(ratios)
        boots = []
        n = len(ratios)
        for _ in range(10000):
            boots.append(statistics.median(ratios[rng.randrange(n)] for _ in range(n)))
        lo, hi = percentile(boots, 0.025), percentile(boots, 0.975)
        mad = statistics.median(abs(r - med) for r in ratios) or 1e-12
        outliers = sum(1 for r in ratios if abs(r - med) > 3 * mad)
        verdict = "win" if lo > 1.0 else "lose" if hi < 1.0 else "indistinguishable"
        results.append({
            "build": build, "workload": workload, "pairs": n, "bytes": nbytes,
            "hyperjson_gbps_median": round(statistics.median(hj), 3),
            "yyjson_gbps_median": round(statistics.median(yy), 3),
            "ratio_median": round(med, 4), "ci95": [round(lo, 4), round(hi, 4)],
            "ratio_iqr": [round(percentile(ratios, 0.25), 4), round(percentile(ratios, 0.75), 4)],
            "outliers_3mad": outliers, "verdict": verdict,
        })

    with open(prefix + ".json", "w") as f:
        json.dump(results, f, indent=1)
    lines = ["| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI | IQR | Outliers | Pairs | Verdict |",
             "| --- | --- | ---: | ---: | ---: | --- | --- | ---: | ---: | --- |"]
    for r in results:
        lines.append(f"| {r['build']} | {r['workload']} | {r['yyjson_gbps_median']:.2f} | {r['hyperjson_gbps_median']:.2f} | "
                     f"{r['ratio_median']:.3f}x | [{r['ci95'][0]:.3f}, {r['ci95'][1]:.3f}] | "
                     f"[{r['ratio_iqr'][0]:.3f}, {r['ratio_iqr'][1]:.3f}] | {r['outliers_3mad']} | {r['pairs']} | {r['verdict']} |")
    by_build = defaultdict(list)
    for r in results:
        by_build[r["build"]].append(r["ratio_median"])
    lines.append("")
    for b, rs in by_build.items():
        geo = math.exp(sum(math.log(x) for x in rs) / len(rs))
        lines.append(f"Geometric mean of ratios, {b} (supplementary only): {geo:.3f}x over {len(rs)} workloads")
    with open(prefix + ".md", "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
