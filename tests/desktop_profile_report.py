"""Summarize M18 logs in build/m18. Ignore warmups and discarded attempts."""
import argparse
from pathlib import Path
from statistics import median, quantiles


def measurements(path):
    events = {}
    for line in path.read_text().splitlines():
        fields = line.split()
        if fields[0] == "spawn":
            events["spawn"] = [int(fields[1])]
        if fields[0] == "m18":
            events[fields[1]] = list(map(int, fields[2:]))
    def interval(start, end, clock=0):
        return (events[end][clock] - events[start][clock]) / 1000

    result = {
        "startup": interval("spawn", "discover"),
        "discovery": interval("discover", "discovered"),
        "helpers": interval("helpers", "helpersDone"),
        "before": interval("before", "parsedBefore"),
        "after": interval("after", "parsedAfter"),
        "parse": interval("parseBefore", "parsedBefore") + interval("parseAfter", "parsedAfter"),
        "grim": interval("grim", "grimExit"),
        "launch": interval("grim", "started"),
        "first": interval("grim", "first"),
        "pipe": interval("first", "last"),
        "drain": interval("grimExit", "buffered"),
        "decode": interval("decode", "decoded"),
        "freeze": interval("freeze", "frozen"),
        "acquire": interval("acquire", "delivered"),
        "grimCPU": interval("grim", "grimExit", 2),
        "appCPU": interval("acquire", "delivered", 1),
        "pipeCPU": interval("first", "buffered", 1),
        "bytes": events["buffered"][4],
        "rss": events["result"][3] / 1024,
    }
    ready = "ready" if "ready" in events else "delivered"
    result["total"] = interval("spawn", ready)
    result["latency"] = interval("acquire", ready)
    if ready == "ready":
        result.update({
            "overlay": interval("delivered", "ready"),
            "confirmation": interval("confirm", "result"),
            "verify": interval("verify", "parsedVerify"),
            "crop": interval("crop", "cropped"),
        })
    return result


def summarize(folder, target, mode):
    samples = [measurements(folder / f"{target}-{mode}-{n}.log") for n in range(10)]
    out = {key: median(s[key] for s in samples) for key in samples[0]}
    q1, _, q3 = quantiles([s["latency"] for s in samples], method="inclusive")
    out["iqr"] = q3 - q1
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("run", choices=["matrix", "variants", "repeat"])
    args = parser.parse_args()
    modes = {"matrix": ["png"], "variants": ["png", "zero", "ppm"], "repeat": ["zero", "png"]}
    for folder in sorted(Path(args.run).glob("*/*")):
        for target in ("screen", "area"):
            for mode in modes[args.run]:
                result = summarize(folder, target, mode)
                print(folder, target, mode, *(f"{key}={value:.2f}" for key, value in result.items()))
        if args.run == "matrix" and folder.name == "ui":
            cold = summarize(folder, "screen", "cold")
            print(folder, "cold", f"discovery={cold['discovery']:.2f}", f"helpers={cold['helpers']:.2f}")


if __name__ == "__main__":
    main()
