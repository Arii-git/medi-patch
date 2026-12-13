#!/usr/bin/env python3
"""Decode Medi Patch USB serial frames from a COM port, a Wokwi RFC2217 port or a file.

    python tools/decode_serial.py data/samples/serial_capture.bin
    python tools/decode_serial.py COM5                       # real patch (needs pyserial)
    python tools/decode_serial.py rfc2217://localhost:4000   # Wokwi simulator
    python tools/decode_serial.py COM5 --save capture.bin --seconds 30
    python tools/decode_serial.py captures/wokwi.bin --json captures/wokwi.json   # dashboard session
    python tools/decode_serial.py COM5 --ping                # also measure the round trip with a ping

Prints device info, status packets (v1 16-byte and v1.1 24-byte), sequence gaps, lead-off, tilt
and fall changes, PONG and OTA status replies, and a summary.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mp_protocol import (LSB_MV, PKT_ECG, PKT_INFO, PKT_OTA, PKT_PONG, PKT_STATUS,  # noqa: E402
                         ST_CFG_HR_ONBOARD, ST_EV_FALL, EcgPacket, OtaStatus, PongPacket, StatusPacket,
                         iter_frames, session_from_packets)

TILT_STEP = 15   # print a tilt line when the angle moves this many degrees


class Stats:
    def __init__(self):
        self.pkts = self.lost = self.samples = self.status = 0
        self.last_seq = None
        self.first_t_ms = self.last_t_ms = None
        self.packets = []     # decoded ECG packets, for --json
        self.info = {}        # last device info packet
        self.fs_hz = None     # from the last status packet
        self.lo = 0
        self.lo_packets = 0
        self.min = self.max = None
        self.fw = None        # (major, minor[, patch]) from the last status packet
        self.tilt_last = None
        self.tilts = []
        self.fall = False
        self.falls = 0
        self.hr_on = None
        self.pongs = self.ota = self.unknown = 0
        self.ping_sent = {}   # token -> host send time, for --ping
        self.pong_rx = {}     # token -> host receive time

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
        self.packets.append(p)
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
        if p.fall != self.fall:
            print(f"  seq {p.seq}: {'FALL detected (latched until acknowledged or 60 s)' if p.fall else 'fall cleared'}")
            self.falls += p.fall
            self.fall = p.fall
        if p.hr_onboard != self.hr_on:
            if self.hr_on is not None or p.hr_onboard:
                print(f"  seq {p.seq}: on-patch heart rate {'on' if p.hr_onboard else 'off'}")
            self.hr_on = p.hr_onboard
        tilt = p.tilt(self.fw_version())
        if tilt is not None:
            self.tilts.append(tilt)
            if self.tilt_last is None or abs(tilt - self.tilt_last) >= TILT_STEP:
                print(f"  seq {p.seq}: tilt {tilt} deg")
                self.tilt_last = tilt
        lo_v, hi_v = min(p.ecg), max(p.ecg)
        self.min = lo_v if self.min is None else min(self.min, lo_v)
        self.max = hi_v if self.max is None else max(self.max, hi_v)
        if verbose:
            print(f"  ecg seq={p.seq:5d} t={p.t_ms:8d}ms flags=0x{p.flags:02X} tilt={p.tilt_deg:3d} "
                  f"acc={p.accel_mg} first={p.ecg[0]} ({p.ecg[0] * LSB_MV:.1f} mV)")

    def fw_version(self):
        """Firmware version from the last status packet, else from the device info JSON, else None."""
        if self.fw:
            return self.fw
        try:
            return tuple(int(v) for v in str(self.info["fw"]).split(".")[:3])
        except (KeyError, ValueError):
            return None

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
        if self.tilts:
            print(f"  tilt {min(self.tilts)}-{max(self.tilts)} deg, fall events {self.falls}")
        elif self.pkts:
            print("  tilt not sent (firmware before 1.1 or IMU missing)")
        if self.pongs or self.ota or self.unknown:
            print(f"  PONG replies {self.pongs}, OTA status packets {self.ota}, unknown packets {self.unknown}")
        print("  PASS: packet loss < 1 %" if loss < 1 else "  CHECK: packet loss >= 1 %")


def handle(payload: bytes, st: Stats, verbose: bool):
    t = payload[0]
    if t == PKT_ECG:
        st.ecg(EcgPacket.decode(payload), verbose)
    elif t == PKT_STATUS:
        s = StatusPacket.decode(payload)
        st.status += 1
        st.fs_hz = s.fs_hz
        st.fw = s.fw
        line = (f"  status: batt {s.battery_mv} mV ({s.battery_pct} %), fs {s.fs_hz} Hz, up {s.uptime_s} s, "
                f"flags 0x{s.flags:02X}, dropped {s.dropped}, fw {s.fw_str}")
        if s.extended:
            hr = (f"{s.hr_bpm} bpm" if s.hr_bpm else "no beat") if s.cfg_flags & ST_CFG_HR_ONBOARD else "off"
            off = f"{s.autooff_min} min" if s.autooff_min else "never"
            line += (f", patch HR {hr}, reset {s.reset_name}, auto-off {off}"
                     + (", FALL latched" if s.events & ST_EV_FALL else ""))
        else:
            line += " (v1 16-byte status)"
        print(line)
    elif t == PKT_PONG:
        p = PongPacket.decode(payload)
        st.pongs += 1
        sent, got = st.ping_sent.get(p.token), st.pong_rx.get(p.token)
        rtt = f", round trip {(got - sent) * 1000:.0f} ms" if sent and got else ""
        print(f"  pong: token {p.token}, device time {p.device_ms} ms{rtt}"
              + (" (identify)" if p.token == 0 else ""))
    elif t == PKT_OTA:
        o = OtaStatus.decode(payload)
        st.ota += 1
        print(f"  OTA: {o.state_name}, {o.bytes_written} bytes written"
              + (f", error: {o.err_name}" if o.err else ""))
    elif t == PKT_INFO:
        try:
            st.info = json.loads(payload[1:].decode())
            print("  device info:", st.info)
        except ValueError:
            print("  device info (unparsed):", payload[1:])
    else:
        st.unknown += 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", help="file path, COMx, /dev/ttyACM0 or rfc2217://host:port")
    ap.add_argument("--seconds", type=float, default=10, help="capture time for live ports")
    ap.add_argument("--save", help="also save the raw bytes to this file")
    ap.add_argument("--json", help="also write a dashboard session JSON built from the ECG packets")
    ap.add_argument("-v", "--verbose", action="store_true", help="print every ECG packet")
    ap.add_argument("--ping", action="store_true", help="live ports: send a ping and report the PONG round trip")
    a = ap.parse_args()

    st = Stats()
    p = Path(a.source)
    if p.exists():
        data = p.read_bytes()
        start = datetime.fromtimestamp(p.stat().st_mtime, timezone.utc)
    else:
        try:
            import serial  # pyserial
        except ImportError:
            sys.exit("pyserial is needed for live ports: pip install -r tools/requirements.txt")
        port = serial.serial_for_url(a.source, baudrate=921600, timeout=0.2)
        start = datetime.now(timezone.utc)
        # Ask the patch to send info and start streaming (same as the dashboard).
        from mp_protocol import CTRL_SEND_INFO, CTRL_START, ctrl_ping, frame
        port.write(frame(bytes([CTRL_SEND_INFO])) + frame(bytes([CTRL_START])))
        if a.ping:
            token = int(time.time()) & 0x7FFFFFFF or 1
            st.ping_sent[token] = time.time()
            port.write(frame(ctrl_ping(token)))
        buf, end = bytearray(), time.time() + a.seconds
        while time.time() < end:
            chunk = port.read(4096)
            buf += chunk
            if a.ping and chunk and len(st.pong_rx) < len(st.ping_sent):
                # Note when each PONG arrives so the round trip is measured, not the capture length.
                for payload in iter_frames(bytes(buf)):
                    if payload[0] == PKT_PONG and len(payload) >= 9:
                        st.pong_rx.setdefault(PongPacket.decode(payload).token, time.time())
        port.close()
        data = bytes(buf)
    if a.save:
        Path(a.save).parent.mkdir(parents=True, exist_ok=True)
        Path(a.save).write_bytes(data)
    print(f"Read {len(data)} bytes from {a.source}")
    for payload in iter_frames(data):
        try:
            handle(payload, st, a.verbose)
        except (ValueError, struct.error) as e:   # XOR-valid but malformed frame: count it and go on
            st.unknown += 1
            print(f"  skipped malformed frame type 0x{payload[0]:02X} ({len(payload)} bytes): {e}")
    st.report()
    if a.json:
        write_session(st, a.source, start, a.json)


def write_session(st: Stats, source: str, start: datetime, out: str):
    if not st.packets:
        sys.exit("no ECG packets, no session written")
    fs = st.info.get("fs") or st.fs_hz or 250
    meta = {"id": f"{st.info.get('id', 'MP')}-{start:%Y%m%d-%H%M%S}", "source": f"USB serial ({source})",
            "start": start.strftime("%Y-%m-%dT%H:%M:%S.") + f"{start.microsecond // 1000:03d}Z",
            "device": st.info}
    s = session_from_packets(st.packets, fs, meta)
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text(json.dumps(s, separators=(",", ":")), encoding="utf-8", newline="\n")
    sm = s["summary"]
    hr = f"{sm['hrAvg']:.1f} bpm (range {sm['hrMin']:.0f}-{sm['hrMax']:.0f})" if sm["hrAvg"] else "n/a"
    print(f"\nSession {s['id']} -> {out}")
    print(f"  {sm['dur']:.1f} s, {sm['beats']} beats, HR {hr}, loss {sm['lossPct']:.2f} %, "
          f"missing {sm['missPct']:.2f} %")


if __name__ == "__main__":
    main()
