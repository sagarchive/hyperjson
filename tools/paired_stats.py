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
  These flat-bootstrap fields (ci95, verdict) are kept exactly as before, so old CSVs give the
  same numbers. They treat every pair as independent, which they are not: pairs from one
  process launch share its code placement, page layout and core assignment. So, in addition:
  - launch-aware 95% CI: two-stage (cluster) bootstrap. Launches are resampled with
    replacement, then pairs within each chosen launch; the statistic is the median of the
    pooled pair ratios (4,000 resamples, fixed seed). This is the CI the "verdict_launch" and
    the markdown table use. It needs many launches: with 3 it is coarse.
  - per-launch medians, their spread, and meets_target: median >= 1.05 and launch-aware CI
    entirely above 1.0
  - builds labelled "layout-*" are the same source built with different code placements
    (make bench-layout); a second table reports how far their medians spread. Neither CI covers
    that spread: it is variation between builds, not sampling noise within one.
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
        keys = [k for k, v in ps.items() if "hyperjson" in v and "yyjson" in v]
        complete = [ps[k] for k in keys]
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
        # launch-aware: resample launches, then pairs within each launch
        by_launch = defaultdict(list)
        for k, r in zip(keys, ratios):
            by_launch[k[0]].append(r)
        groups = [by_launch[l] for l in sorted(by_launch, key=lambda x: (len(x), x))]
        crng = random.Random(20261207)
        cboots = []
        for _ in range(4000):
            pool = []
            for _ in range(len(groups)):
                g = groups[crng.randrange(len(groups))]
                pool.extend(crng.choices(g, k=len(g)))
            cboots.append(statistics.median(pool))
        clo, chi = percentile(cboots, 0.025), percentile(cboots, 0.975)
        launch_meds = [statistics.median(g) for g in groups]
        verdict_launch = "win" if clo > 1.0 else "lose" if chi < 1.0 else "indistinguishable"
        results.append({
            "build": build, "workload": workload, "pairs": n, "bytes": nbytes,
            "hyperjson_gbps_median": round(statistics.median(hj), 3),
            "yyjson_gbps_median": round(statistics.median(yy), 3),
            "ratio_median": round(med, 4), "ci95": [round(lo, 4), round(hi, 4)],
            "ratio_iqr": [round(percentile(ratios, 0.25), 4), round(percentile(ratios, 0.75), 4)],
            "outliers_3mad": outliers, "verdict": verdict,
            "launches": len(groups), "launch_medians": [round(x, 4) for x in launch_meds],
            "launch_median_range": [round(min(launch_meds), 4), round(max(launch_meds), 4)],
            "ci95_launch": [round(clo, 4), round(chi, 4)], "verdict_launch": verdict_launch,
            "meets_target": med >= 1.05 and clo > 1.0,
        })

    with open(prefix + ".json", "w") as f:
        json.dump(results, f, indent=1)
    lines = ["| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |",
             "| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |"]
    for r in results:
        lines.append(f"| {r['build']} | {r['workload']} | {r['yyjson_gbps_median']:.2f} | {r['hyperjson_gbps_median']:.2f} | "
                     f"{r['ratio_median']:.3f}x | [{r['ci95_launch'][0]:.3f}, {r['ci95_launch'][1]:.3f}] | "
                     f"{r['launch_median_range'][0]:.3f}..{r['launch_median_range'][1]:.3f} | "
                     f"[{r['ci95'][0]:.3f}, {r['ci95'][1]:.3f}] | {r['outliers_3mad']} | {r['launches']} x {r['pairs'] // max(1, r['launches'])} | "
                     f"{r['verdict_launch']} | {'yes' if r['meets_target'] else 'no'} |")
    by_build = defaultdict(list)
    for r in results:
        by_build[r["build"]].append(r["ratio_median"])
    lines.append("")
    for b, rs in by_build.items():
        geo = math.exp(sum(math.log(x) for x in rs) / len(rs))
        lines.append(f"Geometric mean of ratios, {b} (supplementary only): {geo:.3f}x over {len(rs)} workloads")
    layout = defaultdict(dict)  # workload -> {build: ratio}
    for r in results:
        if r["build"].startswith("layout-"):
            layout[r["workload"]][r["build"]] = r
    if layout:
        lines += ["", "Build-to-build (code layout) spread: the same source, built with different code placements.",
                  "", "| Workload | Builds | Median ratio, lowest build | Highest build | Spread (max/min - 1) | SD of build medians | Mean launch-aware CI half-width |",
                  "| --- | ---: | ---: | ---: | ---: | ---: | ---: |"]
        for w, bs in sorted(layout.items()):
            meds = [b["ratio_median"] for b in bs.values()]
            half = statistics.mean((b["ci95_launch"][1] - b["ci95_launch"][0]) / 2 for b in bs.values())
            sd = statistics.stdev(meds) if len(meds) > 1 else 0.0
            lines.append(f"| {w} | {len(meds)} | {min(meds):.3f}x | {max(meds):.3f}x | {max(meds) / min(meds) - 1:.1%} | {sd:.4f} | {half:.4f} |")
    with open(prefix + ".md", "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
