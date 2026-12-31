"""Run from build/m17 inside a private Sway session. One fresh process per sample."""
import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess
import time

fixtures = ("ui.png", "code.png", "mountains.jpg", "noise.png", "mixed.png")
settings = [-1, 0, 11, 21, 31, 41, 51, 61, 71, 81, 91]
metrics = ("wall_ns", "cpu_ns", "bytes", "rss_kib", "delivery_ns")


def host_cpu():
    with open("/proc/stat") as stat:
        ticks = list(map(int, stat.readline().split()[1:9]))
    return sum(ticks), ticks[3]


def sample(path, setting, fixture, reference, output):
    command = ["out/tests/png-benchmark", path, str(setting), fixture, reference, output]
    while True:
        total, idle = host_cpu()
        values = list(map(int, subprocess.check_output(command, text=True, timeout=60).split(",")))
        end, unused = host_cpu()
        fraction = (unused - idle) / (end - total)
        if fraction >= .80:
            return [*values, round(fraction, 4)]
        print("Contended", fixture, setting, round(fraction, 3), time.strftime("%T"), flush=True)
        time.sleep(5)


def sweep(path, finalist):
    order = settings if finalist is None else [finalist, -1]
    name = f"{path}-{'sweep' if finalist is None else 'repeat'}"
    with open(name + ".csv", "x") as raw:
        writer = csv.writer(raw)
        writer.writerow(["fixture", "round", "setting", *metrics, "idle_fraction"])
        for fixture in fixtures:
            reference = Path(fixture + ".default.png")
            if not reference.exists():
                sample("save", -1, fixture, fixture, reference)
            for round_number in range(-2, 10):
                offset = (round_number + 2) % len(order)
                for setting in order[offset:] + order[:offset]:
                    output = Path(f"{fixture}.{path}.{setting}.png")
                    result = sample(path, setting, fixture, reference, output)
                    writer.writerow([fixture, round_number, setting, *result])
                    raw.flush()
                print(name, fixture, round_number, time.strftime("%T"), flush=True)


def summarize(filename):
    groups = {}
    with open(filename) as raw:
        for row in csv.DictReader(raw):
            if int(row["round"]) >= 0:
                key = row["fixture"], int(row["setting"])
                groups.setdefault(key, []).append([int(row[m]) for m in metrics])
    results = {}
    for key, rows in groups.items():
        if len(rows) != 10:
            raise ValueError(f"Incomplete samples for {key}")
        results[key] = list(map(median, zip(*rows)))
    qualified = []
    for setting in sorted({key[1] for key in groups}):
        ratios = [[value / default for value, default in zip(results[f, setting], results[f, -1])]
                  for f in fixtures]
        wall, cpu, size, rss, _ = zip(*ratios)
        limit = 1.25 if filename.startswith("copy") else 1.10
        passed = (median(wall) <= .8 and median(cpu) <= .8 and max(wall + cpu) <= 1.05
                  and max(size) <= limit and max(rss) <= 1.05)
        print(setting, *(round(n, 4) for n in (median(wall), median(cpu), max(wall), max(cpu),
                                                max(size), max(rss))), passed)
        if passed:
            qualified.append((median(wall), sum(results[f, setting][2] for f in fixtures), setting))
    if qualified:
        fastest = min(qualified)[0]
        print("Preferred", min((size, setting) for wall, size, setting in qualified
                               if wall <= fastest * 1.03)[1])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("path", choices=["copy", "save"])
    parser.add_argument("--finalist", type=int, choices=settings[1:])
    parser.add_argument("--summary", action="store_true")
    args = parser.parse_args()
    if not args.summary:
        sweep(args.path, args.finalist)
    summarize(f"{args.path}-{'sweep' if args.finalist is None else 'repeat'}.csv")
