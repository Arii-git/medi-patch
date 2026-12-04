#!/usr/bin/env python3
"""Decode Medi Patch USB serial frames from a COM port, a Wokwi RFC2217 port or a file.

    python tools/decode_serial.py data/samples/serial_capture.bin
    python tools/decode_serial.py COM5                       # real patch (needs pyserial)
    python tools/decode_serial.py rfc2217://localhost:4000   # Wokwi simulator
    python tools/decode_serial.py COM5 --save capture.bin --seconds 30

Prints device info, status packets, sequence gaps, lead-off changes and a summary.
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mp_protocol import (LSB_MV, PKT_ECG, PKT_INFO, PKT_STATUS, EcgPacket, StatusPacket,  # noqa: E402
                         iter_frames)


class Stats:
    def __init__(self):
        self.pkts = self.lost = self.samples = self.status = 0
        self.last_seq = None
        self.first_t_ms = self.last_t_ms = None
        self.lo = 0
        self.lo_packets = 0
        self.min = self.max = None

    def ecg(self, p: EcgPacket, verbose: bool):
        if self.last_seq is not None:
            gap = (p.seq - ((self.last_seq + 1) & 0xFFFF)) & 0xFFFF
            if 0 < gap < 2000:
                self.lost += gap
                print(f"  gap: {gap} packet(s) missing, seq {self.last_seq} -> {p.seq}")
        self.last_seq = p.seq
        if self.first_t_ms is None:
            self.first_t_ms = p.t_ms
        self.last_t_ms = p.t_ms
        self.pkts += 1
        self.samples += len(p.ecg)
        lo = p.flags & 3
        if lo:
            self.lo_packets += 1
        if lo != self.lo:
            print(f"  seq {p.seq}: {'LEAD-OFF' if lo else 'leads on'} (LO+={lo & 1} LO-={lo >> 1})")
            self.lo = lo
        if p.flags & 8:
            print(f"  seq {p.seq}: device buffer overflow flagged")
        lo_v, hi_v = min(p.ecg), max(p.ecg)
        self.min = lo_v if self.min is None else min(self.min, lo_v)
        self.max = hi_v if self.max is None else max(self.max, hi_v)
        if verbose:
            print(f"  ecg seq={p.seq:5d} t={p.t_ms:8d}ms flags=0x{p.flags:02X} acc={p.accel_mg} "
                  f"first={p.ecg[0]} ({p.ecg[0] * LSB_MV:.1f} mV)")

    def report(self):
        total = self.pkts + self.lost
        loss = 100 * self.lost / total if total else 0
        print("\nSummary")
        print(f"  ECG packets {self.pkts}, samples {self.samples}, lost packets {self.lost} ({loss:.2f} %)")
        print(f"  lead-off packets {self.lo_packets}, status packets {self.status}")
        span_s = ((self.last_t_ms - self.first_t_ms) & 0xFFFFFFFF) / 1000 if self.pkts > 1 else 0
        if span_s > 0:
            print(f"  device time {span_s:.1f} s: {(self.pkts - 1) / span_s:.1f} ECG pkt/s, "
                  f"{self.status / span_s:.2f} status/s")
        if self.min is not None:
            print(f"  AD8232 output range {self.min * LSB_MV:.0f}-{self.max * LSB_MV:.0f} mV")
        print("  PASS: packet loss < 1 %" if loss < 1 else "  CHECK: packet loss >= 1 %")


def handle(payload: bytes, st: Stats, verbose: bool):
    t = payload[0]
    if t == PKT_ECG:
        st.ecg(EcgPacket.decode(payload), verbose)
    elif t == PKT_STATUS:
        s = StatusPacket.decode(payload)
        st.status += 1
        print(f"  status: batt {s.battery_mv} mV ({s.battery_pct} %), fs {s.fs_hz} Hz, up {s.uptime_s} s, "
              f"flags 0x{s.flags:02X}, dropped {s.dropped}, fw {s.fw[0]}.{s.fw[1]}")
    elif t == PKT_INFO:
        try:
            print("  device info:", json.loads(payload[1:].decode()))
        except ValueError:
            print("  device info (unparsed):", payload[1:])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", help="file path, COMx, /dev/ttyACM0 or rfc2217://host:port")
    ap.add_argument("--seconds", type=float, default=10, help="capture time for live ports")
    ap.add_argument("--save", help="also save the raw bytes to this file")
    ap.add_argument("-v", "--verbose", action="store_true", help="print every ECG packet")
    a = ap.parse_args()

    st = Stats()
    p = Path(a.source)
    if p.exists():
        data = p.read_bytes()
    else:
        try:
            import serial  # pyserial
        except ImportError:
            sys.exit("pyserial is needed for live ports: pip install -r tools/requirements.txt")
        port = serial.serial_for_url(a.source, baudrate=921600, timeout=0.2)
        # Ask the patch to send info and start streaming (same as the dashboard).
        from mp_protocol import frame
        port.write(frame(bytes([8])) + frame(bytes([1])))
        buf, end = bytearray(), time.time() + a.seconds
        while time.time() < end:
            buf += port.read(4096)
        port.close()
        data = bytes(buf)
    if a.save:
        Path(a.save).parent.mkdir(parents=True, exist_ok=True)
        Path(a.save).write_bytes(data)
    print(f"Read {len(data)} bytes from {a.source}")
    for payload in iter_frames(data):
        handle(payload, st, a.verbose)
    st.report()


if __name__ == "__main__":
    main()
