#!/usr/bin/env python3
"""Plot virtual_dispatch results: ns per shape vs N.

Usage:  python3 plot_dispatch.py results.csv   -> writes dispatch.png, prints a table
"""
import csv
import sys
from collections import defaultdict

import matplotlib.pyplot as plt

path = sys.argv[1] if len(sys.argv) > 1 else "results.csv"

# Google Benchmark CSV: name like "BM_HeapRandom/4096", cpu_time in time_unit (ns)
data = defaultdict(dict)
with open(path) as f:
    lines = f.read().splitlines()
start = next(i for i, line in enumerate(lines) if line.startswith("name,"))  # skip context header
for row in csv.DictReader(lines[start:]):
    if row.get("error_occurred") == "true" or "/" not in row["name"]:
        continue
    bench, n = row["name"].split("/")[:2]
    if not n.isdigit():          # skip _mean/_median rows if --benchmark_repetitions used
        continue
    scale = {"ns": 1, "us": 1e3, "ms": 1e6}[row["time_unit"]]
    n = int(n)
    if bench.startswith("BM_"):  # (str.removeprefix needs Python 3.9+)
        bench = bench[3:]
    data[bench][n] = float(row["cpu_time"]) * scale / n

# Fixed order = fixed colour per benchmark; markers as a second cue besides colour
series = [
    ("HeapRandom",   "#257de0", "o"),
    ("HeapSorted",   "#f47230", "s"),
    ("ContigRandom", "#00b894", "^"),
    ("ContigSorted", "#f2a600", "D"),
    ("DODVectors",   "#ee7fac", "v"),
]

fig, ax = plt.subplots(figsize=(9, 5.5))
for name, colour, marker in series:
    if name not in data:
        continue
    ns = sorted(data[name])
    ys = [data[name][n] for n in ns]
    ax.plot(ns, ys, color=colour, marker=marker, markersize=5, linewidth=2, label=name)
    ax.annotate(name, (ns[-1], ys[-1]), xytext=(8, 0), textcoords="offset points",
                va="center", fontsize=9, color="#191919")

try:
    ax.set_xscale("log", base=2)
except ValueError:                      # matplotlib < 3.3 spells it basex
    ax.set_xscale("log", basex=2)
ax.set_xlabel("N shapes (log scale)")
ax.set_ylabel("ns per shape")
ax.set_ylim(bottom=0)
ax.set_title("Virtual dispatch: cost per shape as the working set grows", loc="left")
ax.grid(True, color="#e6e6e6", linewidth=0.8)
for side in ("top", "right"):
    ax.spines[side].set_visible(False)
# no legend: every line is named at its right-hand end
fig.tight_layout()
fig.savefig("dispatch.png", dpi=150, bbox_inches="tight")
print("wrote dispatch.png\n")

# Table view at a few sizes
names = [s[0] for s in series if s[0] in data]
sizes = [n for n in (64, 1024, 65536, 1 << 20, 1 << 21) if all(n in data[b] for b in names)]
print(f"{'N':>9} " + " ".join(f"{b:>13}" for b in names))
for n in sizes:
    print(f"{n:>9} " + " ".join(f"{data[b][n]:13.2f}" for b in names))
