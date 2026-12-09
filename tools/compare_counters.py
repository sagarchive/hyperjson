"""Compares two runs of bench/counters on the SAME machine: hyperjson built from a base ref and from the checked-out ref, with
yyjson measured in both as a control (it is identical code, so its change shows how much the machine drifted).

    python3 -I tools/compare_counters.py base.csv new.csv

Prints, per build / workload / operation: hyperjson's speed relative to yyjson in each run (time based, 1.0 = equal, higher is
faster), hyperjson's own speedup (base time / new time) and yyjson's drift; with hardware counters, also the IPC and the
instructions per byte of hyperjson in both. A speedup counts only when it is clearly above the yyjson drift.
"""
import csv
import sys
from collections import defaultdict


def load(path):
    d = defaultdict(dict)
    for r in csv.reader(open(path)):
        if len(r) == 8:
            d[(r[1], r[2], r[3])][r[4]] = float(r[5])
            d[(r[1], r[2], r[3])]["bytes"] = float(r[6])
    return d


base, new = load(sys.argv[1]), load(sys.argv[2])
print(f"{'build':6} {'workload':20} {'op':6} {'hj/yy base':>10} {'hj/yy new':>10} {'hj speedup':>10} {'yy drift':>9} | {'IPC base':>8} {'new':>6} {'ins/B base':>10} {'new':>6}")
for (b, wl, op) in sorted(base):
    if not op.endswith(("parse:dom", "write:hyperjson")) or (b, wl, op) not in new:
        continue
    yop = "parse:yyjson" if op.startswith("parse") else "write:yyjson"
    hb, hn, yb, yn = base[(b, wl, op)], new[(b, wl, op)], base[(b, wl, yop)], new[(b, wl, yop)]
    line = f"{b:6} {wl:20} {op.split(':')[0]:6} {yb['ns'] / hb['ns']:9.2f}x {yn['ns'] / hn['ns']:9.2f}x {hb['ns'] / hn['ns']:9.2f}x {yb['ns'] / yn['ns']:8.2f}x |"
    if "cycles" in hb and "cycles" in hn:
        line += f" {hb['instructions'] / hb['cycles']:8.2f} {hn['instructions'] / hn['cycles']:6.2f} {hb['instructions'] / hb['bytes']:10.2f} {hn['instructions'] / hn['bytes']:6.2f}"
    print(line)
