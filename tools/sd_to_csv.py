#!/usr/bin/env python3
"""Convert a Medi Patch microSD log (/MP_<boot>_<n>.bin) to the dashboard CSV and JSON.

    python tools/sd_to_csv.py data/samples/sd_log_sample.bin
    python tools/sd_to_csv.py MP_3_1.bin --out session.csv --json session.json

The log holds back-to-back raw ECG packets (the same bytes as BLE notifications).
The JSON output can be imported in the dashboard (Sessions -> Import JSON).
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mp_protocol import ECG_HDR, PKT_ECG, EcgPacket, session_from_packets, session_to_csv  # noqa: E402


def read_packets(data: bytes):
    i = 0
    while i + ECG_HDR.size <= len(data):
        if data[i] != PKT_ECG:
            i += 1  # resync after a torn write
            continue
        n = data[i + 8]
        end = i + ECG_HDR.size + 2 * n
        if n == 0 or n > 40 or end > len(data):
            i += 1
            continue
        yield EcgPacket.decode(data[i:end])
        i = end


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--out", help="CSV path (default: <log>.csv)")
    ap.add_argument("--json", help="also write a dashboard session JSON")
    ap.add_argument("--fs", type=int, default=250)
    a = ap.parse_args()

    src = Path(a.log)
    pkts = list(read_packets(src.read_bytes()))
    if not pkts:
        sys.exit("no ECG packets found")
    s = session_from_packets(pkts, a.fs, {"id": "MP-SD-" + src.stem, "source": f"microSD ({src.name})"})
    out = Path(a.out) if a.out else src.with_suffix(".csv")
    out.write_text(session_to_csv(s) + "\n", encoding="utf-8", newline="\n")
    if a.json:
        Path(a.json).write_text(json.dumps(s, separators=(",", ":")), encoding="utf-8", newline="\n")
    sm = s["summary"]
    hr = f"{sm['hrAvg']:.0f} bpm" if sm["hrAvg"] else "n/a"
    print(f"{len(pkts)} packets, {sm['dur']:.1f} s, {sm['beats']} beats, HR {hr}, "
          f"lost {s['packets']['lost']} -> {out}")


if __name__ == "__main__":
    main()
