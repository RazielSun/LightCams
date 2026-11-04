#!/usr/bin/env python3
"""Compare nested LightCams bench values. Exit 0 clean, 1 strict regression, 2 setup."""
import json
import socket
import sys
from pathlib import Path

THRESHOLD = 0.20


def fail(message):
    print(f"ERROR: {message}", file=sys.stderr)
    raise SystemExit(2)


def read(path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        fail(f"cannot read {path}: {error}")


def values(path):
    data = read(path)
    nested = data.get("values")
    if not isinstance(nested, dict):
        fail(f"{path} has no object values field")
    return {key: value for key, value in nested.items() if isinstance(value, (int, float)) and not isinstance(value, bool)}


def judged(name):
    return "cycles" in name or "bytes" in name or "growth" in name or "capacity" in name


def main():
    if len(sys.argv) < 3:
        fail("usage: lc_perf_compare.py <project-dir> <plugin-dir> [--baseline FILE] [--update] [--strict]")
    project, plugin = Path(sys.argv[1]), Path(sys.argv[2])
    baseline = plugin / "Fixtures" / "perf" / f"baseline-{socket.gethostname().lower()}.json"
    update = strict = False
    rest = sys.argv[3:]
    index = 0
    while index < len(rest):
        if rest[index] == "--baseline" and index + 1 < len(rest):
            baseline = Path(rest[index + 1]); index += 2; continue
        if rest[index] == "--update": update = True
        elif rest[index] == "--strict": strict = True
        else: fail(f"unknown argument '{rest[index]}'")
        index += 1
    files = sorted((project / "Saved" / "LightCams" / "perf").glob("*.json"))
    if not files: fail("no benchmark results; run Tools/lc_test.sh LightCams.Perf first")
    current = {path.stem: values(path) for path in files}
    ceilings = read(plugin / "Fixtures" / "perf" / "ceilings.json")
    over = 0
    for key, limit in sorted(ceilings.items()):
        bench, _, value = key.partition(".")
        actual = current.get(bench, {}).get(value)
        if actual is not None and actual > limit:
            print(f"{key}: {actual:.6g} OVER CEILING {limit:.6g}"); over += 1
    if update:
        baseline.parent.mkdir(parents=True, exist_ok=True)
        baseline.write_text(json.dumps(current, indent=1, sort_keys=True) + "\n", encoding="utf-8")
        print(f"baseline written: {baseline}")
        return 0
    if not baseline.is_file(): fail(f"no baseline {baseline}; write one deliberately with --update")
    reference = read(baseline)
    worse = 0
    for bench in sorted(set(reference) | set(current)):
        for key in sorted(set(reference.get(bench, {})) | set(current.get(bench, {}))):
            old, new = reference.get(bench, {}).get(key), current.get(bench, {}).get(key)
            if old is None or new is None: print(f"{bench}.{key}: new/gone"); continue
            change = (new - old) / old if old else (0 if new == 0 else 1)
            flag = ""
            if judged(key) and change > THRESHOLD: flag = " WORSE"; worse += 1
            print(f"{bench}.{key}: {old:.6g} -> {new:.6g} ({change:+.1%}){flag}")
    print(f"summary: {worse} worse, {over} over ceiling")
    return 1 if strict and (worse or over) else 0


raise SystemExit(main())
