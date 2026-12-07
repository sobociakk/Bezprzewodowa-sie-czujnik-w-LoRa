"""Summarises collector.py logs for chapter 5 of the thesis.

For every sensor node in each log: frames received and expected, PDR with the 95% Wilson
interval, median RSSI and SNR, hop counts and frame intervals. If <log>_rx.csv exists next
to the log, it also counts frames heard directly, through the Repeater, both ways and only
through the Repeater, and the one-hop delay (time between the direct and the repeated copy
of the same packet).

Usage:
    python scripts/analyze.py data/logs/s1_ref.csv data/logs/s2_p3.csv
    python scripts/analyze.py --latex data/logs/s2_*.csv     # numbers with decimal commas, as in the thesis
"""

import argparse
import csv
import math
import os
import statistics
import sys
from collections import Counter, defaultdict
from datetime import datetime

SENSOR_TYPES = {"D", "ALARM", "OK", "HB", "BOOT"}
Z95 = 1.96


def wilson(k, n, z=Z95):
    """95% Wilson score interval for k successes out of n, as (low, high) in [0, 1]."""
    if n == 0:
        return float("nan"), float("nan")
    p = k / n
    centre = p + z * z / (2 * n)
    half = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n))
    denom = 1 + z * z / n
    return (centre - half) / denom, (centre + half) / denom


def parse_time(text):
    return datetime.fromisoformat(text).timestamp()


def number(text):
    try:
        return float(text)
    except (TypeError, ValueError):
        return None


def fmt(value, digits=1, comma=False):
    if value is None or (isinstance(value, float) and math.isnan(value)):
        return "--"
    text = f"{value:.{digits}f}"
    return text.replace(".", ",") if comma else text


def describe(values, comma=False, digits=1):
    if not values:
        return "--"
    return (f"med {fmt(statistics.median(values), digits, comma)}, "
            f"min {fmt(min(values), digits, comma)}, max {fmt(max(values), digits, comma)}, n {len(values)}")


def load_main(path):
    with open(path, encoding="utf-8") as file:
        return [row for row in csv.DictReader(file) if row.get("type") in SENSOR_TYPES and row.get("node")]


def node_summary(rows):
    """PDR per boot session, as the logger defines it: frames lost after the last received one are not counted."""
    sessions = defaultdict(dict)  # session -> seq -> row
    for row in rows:
        if row.get("duplicate") == "1":
            continue
        sessions[row["session"]].setdefault(int(row["seq"]), row)
    received = sum(len(seen) for seen in sessions.values())
    expected = sum(max(seen) - min(seen) + 1 for seen in sessions.values())

    accepted = [row for seen in sessions.values() for row in seen.values()]
    rssi = [v for v in (number(r.get("rssi_dbm")) for r in accepted) if v is not None]
    snr = [v for v in (number(r.get("snr_db")) for r in accepted) if v is not None]
    hops = Counter(r["hops"] for r in accepted)

    intervals = []  # between consecutive periodic frames of one session
    for seen in sessions.values():
        periodic = sorted((seq, parse_time(r["pc_time"])) for seq, r in seen.items() if r["type"] in ("D", "HB"))
        for (s0, t0), (s1, t1) in zip(periodic, periodic[1:]):
            if s1 - s0 == 1:
                intervals.append(t1 - t0)
    return {"sessions": len(sessions), "received": received, "expected": expected,
            "rssi": rssi, "snr": snr, "hops": hops, "intervals": intervals}


def copies_summary(rx_path, main_rows):
    """Uses payload_id to attach every raw copy to the sensor frame the gateway accepted."""
    owner = {r["payload_id"]: r["node"] for r in main_rows if r.get("payload_id")}
    copies = defaultdict(list)  # payload_id -> [(time, hops)]
    with open(rx_path, encoding="utf-8") as file:
        for row in csv.DictReader(file):
            if row["payload_id"] in owner and row["hops"] != "":
                copies[row["payload_id"]].append((parse_time(row["pc_time"]), int(row["hops"])))

    per_node = defaultdict(Counter)
    delays = defaultdict(list)
    for pid, heard in copies.items():
        node = owner[pid]
        direct = [t for t, h in heard if h == 0]
        repeated = [t for t, h in heard if h >= 1]
        counts = per_node[node]
        counts["frames"] += 1
        counts["direct"] += bool(direct)
        counts["repeated"] += bool(repeated)
        counts["both"] += bool(direct and repeated)
        counts["repeated_only"] += bool(repeated and not direct)
        if direct and repeated:
            delays[node].append(min(repeated) - min(direct))
    return per_node, delays


RX_HEADER_START = "pc_time,snr_db,rssi_dbm"


def is_copies_file(path):
    """The packet copies file is recognised by its columns, whatever its name."""
    with open(path, encoding="utf-8") as file:
        return file.readline().startswith(RX_HEADER_START)


def report(path, comma, rx_path=None):
    rows = load_main(path)
    if not rows:
        print(f"{path}: no sensor frames")
        return
    first, last = parse_time(rows[0]["pc_time"]), parse_time(rows[-1]["pc_time"])
    print(f"\n=== {path}  ({(last - first) / 60:.1f} min)")
    by_node = defaultdict(list)
    for row in rows:
        by_node[row["node"]].append(row)

    for node, node_rows in sorted(by_node.items()):
        s = node_summary(node_rows)
        low, high = wilson(s["received"], s["expected"])
        pdr = 100 * s["received"] / s["expected"] if s["expected"] else float("nan")
        print(f"{node}: received / expected {s['received']} / {s['expected']}, sessions {s['sessions']}")
        print(f"  PDR {fmt(pdr, 1, comma)}% (95% Wilson {fmt(100 * low, 1, comma)}-{fmt(100 * high, 1, comma)}%)")
        print(f"  RSSI [dBm]: {describe(s['rssi'], comma, 0)}")
        print(f"  SNR  [dB]:  {describe(s['snr'], comma, 2)}")
        print(f"  hops: {dict(s['hops'])}")
        if s["intervals"]:
            iv = s["intervals"]
            print(f"  frame interval [s]: mean {fmt(statistics.mean(iv), 2, comma)}, {describe(iv, comma, 1)}")

    rx_path = rx_path or os.path.splitext(path)[0] + "_rx.csv"
    if not os.path.exists(rx_path):
        print(f"  (no packet copies file {rx_path}: copies and one-hop delay not available; give it with --rx)")
        return
    print(f"  packet copies from {rx_path}")
    per_node, delays = copies_summary(rx_path, rows)
    print("  copies:  node  frames  direct  repeated  both  repeated_only")
    for node, c in sorted(per_node.items()):
        print(f"           {node:<5} {c['frames']:>6}  {c['direct']:>6}  {c['repeated']:>8}  {c['both']:>4}  {c['repeated_only']:>13}")
    for node, d in sorted(delays.items()):
        q = statistics.quantiles(d, n=20) if len(d) >= 20 else None
        spread = f", 5-95% {fmt(q[0], 2, comma)}-{fmt(q[-1], 2, comma)}" if q else ""
        print(f"  one-hop delay {node} [s]: {describe(d, comma, 2)}{spread}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("logs", nargs="+", help="logger CSV files; packet copies files given here are skipped")
    parser.add_argument("--rx", help="packet copies file for a single log (default: <log>_rx.csv)")
    parser.add_argument("--latex", action="store_true", help="decimal commas, as in the thesis")
    parser.add_argument("--output", help="also save the report to this text file (UTF-8, overwritten)")
    args = parser.parse_args()
    sys.stdout.reconfigure(errors="replace")
    logs = [path for path in args.logs if not is_copies_file(path)]
    if args.rx and len(logs) != 1:
        parser.error("--rx works with exactly one log")
    console = sys.stdout
    if args.output:
        os.makedirs(os.path.dirname(args.output) or ".", exist_ok=True)
        report_file = open(args.output, "w", encoding="utf-8")
        sys.stdout = Tee(console, report_file)
    try:
        for path in logs:
            report(path, args.latex, args.rx)
    finally:
        if args.output:
            sys.stdout = console
            report_file.close()
            print(f"\nReport saved to {args.output}")


class Tee:
    """Writes to the console and to the report file at the same time."""

    def __init__(self, *streams):
        self.streams = streams

    def write(self, text):
        for stream in self.streams:
            stream.write(text)

    def flush(self):
        for stream in self.streams:
            stream.flush()


if __name__ == "__main__":
    main()
