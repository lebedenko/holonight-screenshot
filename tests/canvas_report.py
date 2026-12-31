"""Summarize complete M21 cohorts in build/m21. Times are milliseconds."""
from math import ceil
from pathlib import Path
from statistics import median

from canvas_probe import MODES

GESTURES = ("draw", "move", "resize")


def percentile(values):
    return sorted(values)[ceil(.95 * len(values)) - 1]


def cohort(layout, workload, mode):
    samples = {label: [] for gesture in GESTURES
               for label in (gesture, gesture + "-start", gesture + "-end")}
    rss = []
    for trial in range(12):
        log = Path(f"measure-{layout}-{workload}-{trial}-{mode}.log").read_text().splitlines()
        if "fallbacks 0" not in log:
            raise ValueError("Unexpected fallback")
        peak, = (int(line.split()[1]) for line in log if line.startswith("rss "))
        if trial >= 2:
            rss.append(peak / 1024)
        for line in log:
            if not line.startswith("frame "):
                continue
            _, label, elapsed, paint, area, fallback = line.split()
            if label in samples and trial >= 2:
                if fallback != "false":
                    raise ValueError(line)
                samples[label].append((int(elapsed) / 1e6, int(paint) / 1e6, int(area)))
    for label, rows in samples.items():
        if len(rows) != (50 if label == "draw" else 10):
            raise ValueError((label, len(rows)))
    return samples, rss


def pair(values):
    return f"{median(values):.2f}/{percentile(values):.2f}"


def report():
    for layout in (1, 2):
        for workload in ("empty", "layered"):
            print(f"\n### {'Single' if layout == 1 else 'Mixed'} · {workload}\n")
            print("| Mode | Gesture | Motion | Start | Finish | Paint | Pixels | ≤16.7 ms |")
            print("| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |")
            for mode in MODES:
                samples, rss = cohort(layout, workload, mode)
                for gesture in GESTURES:
                    motion, paint, area = zip(*samples[gesture])
                    start = [row[0] for row in samples[gesture + "-start"]]
                    finish = [row[0] for row in samples[gesture + "-end"]]
                    budget = sum(value <= 16.7 for value in motion)
                    print(f"| {mode} | {gesture} | {pair(motion)} | {pair(start)} | {pair(finish)} | "
                          f"{pair(paint)} | {median(area):,.0f}/{percentile(area):,} | {budget}/{len(motion)} |")
            print()
            for mode in MODES:
                samples, rss = cohort(layout, workload, mode)
                if mode == "provider":
                    base = {g: median(row[0] for row in samples[g]) for g in GESTURES}
                    memory = median(rss)
                changes = [100 * (median(row[0] for row in samples[g]) / base[g] - 1) for g in GESTURES]
                print(f"- {mode.capitalize()} peak RSS {pair(rss)} MiB ({median(rss)-memory:+.2f} MiB). "
                      f"Motion change {', '.join(f'{v:+.1f}%' for v in changes)}.")


if __name__ == "__main__":
    report()
