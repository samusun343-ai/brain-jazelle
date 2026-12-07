#!/usr/bin/env python3
"""Merge JzSweep v1 + v2.1 + v2.2 summary op lines into one delivery map.

Parses lines of the form:
  op=0xNN name=XXX class=CCC entry=E status=S hits=H exit=0x...
Cross-checks overlapping ops across runs for (name, class, entry) agreement.
"""
import re
import sys
from collections import OrderedDict

LINE = re.compile(
    r"^op=0x([0-9A-F]{2}) name=(\S+) class=(\S+) entry=(\S+) status=(\S+) hits=(\S+) exit=(\S+)\s*$"
)

RUNS = [
    ("v1", "results/jzsweep-realdevice-2026-12-07/jzsw_summary.txt"),
    ("v2.1", "results/jzsweep-v21-realdevice-2026-12-07/jzsw_summary.txt"),
    ("v2.2", "results/jzsweep-v22-realdevice-2026-12-08/jzsw_summary.txt"),
]


def parse(path):
    out = {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
            m = LINE.match(raw.rstrip("\n"))
            if m:
                op = int(m.group(1), 16)
                out[op] = {
                    "name": m.group(2),
                    "class": m.group(3),
                    "entry": m.group(4),
                    "status": m.group(5),
                    "hits": m.group(6),
                    "exit": m.group(7),
                }
    return out


def main():
    merged = {}  # op -> (record, [runs])
    conflicts = []
    for run_name, path in RUNS:
        recs = parse(path)
        print(f"{run_name}: {len(recs)} op lines, range "
              f"0x{min(recs):02X}-0x{max(recs):02X}")
        for op, rec in recs.items():
            if op in merged:
                prev, runs = merged[op]
                key = ("name", "class", "entry")
                if any(prev[k] != rec[k] for k in key):
                    conflicts.append((op, run_name, prev, rec))
                runs.append(run_name)
                merged[op] = (prev, runs)
            else:
                merged[op] = (rec, [run_name])

    print(f"\nunique ops measured: {len(merged)}")
    missing = [op for op in range(256) if op not in merged]
    print("missing ops:", ", ".join(f"0x{op:02X}" for op in missing) or "none")

    from collections import Counter
    classes = Counter(rec["class"] for rec, _ in merged.values())
    print("class tally:", dict(classes))

    print(f"\nconflicts (name/class/entry mismatch across runs): {len(conflicts)}")
    for op, run_name, prev, rec in conflicts:
        print(f"  op=0x{op:02X} {run_name}: {prev} vs {rec}")

    # Emit merged table as TSV for the report
    with open("hidden_files/sweep_merged.tsv", "w", encoding="utf-8") as f:
        f.write("op\tname\tclass\tentry\tstatus\thits\texit\truns\n")
        for op in range(256):
            if op in merged:
                rec, runs = merged[op]
                f.write(f"0x{op:02X}\t{rec['name']}\t{rec['class']}\t{rec['entry']}"
                        f"\t{rec['status']}\t{rec['hits']}\t{rec['exit']}\t{','.join(runs)}\n")
            else:
                f.write(f"0x{op:02X}\t-\tUNMEASURED\t-\t-\t-\t-\t-\n")
    print("\nwrote hidden_files/sweep_merged.tsv")


if __name__ == "__main__":
    sys.exit(main())
