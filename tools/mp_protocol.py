"""Medi Patch wire format v1 and signal helpers shared by the host tools.

Mirrors firmware/lib/protocol (C++) and dashboard/index.html (JavaScript).
Spec: docs/PACKET_FORMAT.md
"""
from __future__ import annotations

import math
import random
import struct
from dataclasses import dataclass, field

PKT_ECG, PKT_STATUS, PKT_INFO = 0x01, 0x02, 0x03
ECG_MAX_N = 40                                  # samples per ECG packet, same limit as the firmware
ECG_HDR = struct.Struct("<BBHIBB3h3h")          # 22 bytes
STATUS = struct.Struct("<BBHbBHIHBB")           # 16 bytes
SYNC = b"\xA5\x5A"
LSB_MV = 0.125                                  # ADS1115 GAIN_ONE, mV per count
FRONTEND_GAIN = 1100


@dataclass
class EcgPacket:
    flags: int
    seq: int
    t_ms: int
    accel_mg: tuple
    gyro_dps10: tuple
    ecg: list = field(default_factory=list)

    def encode(self) -> bytes:
        if len(self.ecg) > ECG_MAX_N:
            raise ValueError(f"at most {ECG_MAX_N} samples per packet")
        head = ECG_HDR.pack(PKT_ECG, self.flags, self.seq & 0xFFFF, self.t_ms & 0xFFFFFFFF,
                            len(self.ecg), 0, *self.accel_mg, *self.gyro_dps10)
        return head + struct.pack(f"<{len(self.ecg)}h", *self.ecg)

    @classmethod
    def decode(cls, b: bytes) -> "EcgPacket":
        t, flags, seq, t_ms, n, _r, ax, ay, az, gx, gy, gz = ECG_HDR.unpack_from(b)
        if t != PKT_ECG or n > ECG_MAX_N or len(b) < ECG_HDR.size + 2 * n:
            raise ValueError("not an ECG packet")
        ecg = list(struct.unpack_from(f"<{n}h", b, ECG_HDR.size))
        return cls(flags, seq, t_ms, (ax, ay, az), (gx, gy, gz), ecg)


@dataclass
class StatusPacket:
    battery_pct: int
    battery_mv: int
    rssi_dbm: int
    flags: int
    fs_hz: int
    uptime_s: int
    dropped: int
    fw: tuple = (0, 1)

    def encode(self) -> bytes:
        return STATUS.pack(PKT_STATUS, self.battery_pct, self.battery_mv, self.rssi_dbm, self.flags,
                           self.fs_hz, self.uptime_s, self.dropped, *self.fw)

    @classmethod
    def decode(cls, b: bytes) -> "StatusPacket":
        t, pct, mv, rssi, fl, fs, up, drop, ma, mi = STATUS.unpack_from(b)
        if t != PKT_STATUS:
            raise ValueError("not a status packet")
        return cls(pct, mv, rssi, fl, fs, up, drop, (ma, mi))


def frame(payload: bytes) -> bytes:
    x = 0
    for c in payload:
        x ^= c
    return SYNC + bytes([len(payload)]) + payload + bytes([x])


def iter_frames(buf: bytes):
    """Yield payloads from a byte stream of A5 5A len payload xor frames.
    Text and corrupted frames are skipped, the same way the dashboard does."""
    i = 0
    while len(buf) - i >= 4:
        if buf[i] != 0xA5 or buf[i + 1] != 0x5A:
            i += 1
            continue
        n = buf[i + 2]
        if len(buf) - i < 4 + n:
            break
        p = buf[i + 3:i + 3 + n]
        x = 0
        for c in p:
            x ^= c
        if x == buf[i + 3 + n] and n:
            yield p
            i += 4 + n
        else:
            i += 2


# ---------------------------------------------------------------- synthetic ECG
def _gauss(p, c, a, w):
    d = p - c
    return a * math.exp(-(d * d) / (2 * w * w))


def ecg_shape(p: float) -> float:
    """One PQRST beat in mV, phase 0..1 (same as ecgShape() in the dashboard)."""
    return (_gauss(p, .18, .12, .025) + _gauss(p, .355, -.1, .01) + _gauss(p, .38, 1.15, .011)
            + _gauss(p, .405, -.28, .012) + _gauss(p, .64, .32, .045))


# ---------------------------------------------------------------- dashboard DSP
class _Biquad:
    def __init__(self, kind, f0, q, fs):
        w = 2 * math.pi * f0 / fs
        c, s = math.cos(w), math.sin(w)
        a = s / (2 * q)
        a0 = 1 + a
        if kind == "hp":
            b = ((1 + c) / 2, -(1 + c), (1 + c) / 2)
        elif kind == "lp":
            b = ((1 - c) / 2, 1 - c, (1 - c) / 2)
        else:
            b = (1, -2 * c, 1)
        self.b0, self.b1, self.b2 = (v / a0 for v in b)
        self.a1, self.a2 = -2 * c / a0, (1 - a) / a0
        self.init = False
        self.x1 = self.x2 = self.y1 = self.y2 = 0.0

    def __call__(self, x):
        if not self.init:
            self.init = True
            self.x1 = self.x2 = x
            if self.b0 + self.b1 + self.b2 > 0.5:
                self.y1 = self.y2 = x
        y = self.b0 * x + self.b1 * self.x1 + self.b2 * self.x2 - self.a1 * self.y1 - self.a2 * self.y2
        self.x2, self.x1, self.y2, self.y1 = self.x1, x, self.y1, y
        return y


class FilterChain:
    """0.5 Hz high-pass, 50 Hz notch, 40 Hz low-pass: the dashboard's review filter."""

    def __init__(self, fs):
        self.fs = fs
        self.reset()

    def reset(self):
        self.hp = _Biquad("hp", 0.5, 0.707, self.fs)
        self.n = _Biquad("notch", 50, 20, self.fs)
        self.lp = _Biquad("lp", 40, 0.707, self.fs)

    def __call__(self, x):
        return self.lp(self.n(self.hp(x)))


class BeatDetector:
    """Energy-envelope R-peak detector, a port of detector() in the dashboard."""

    def __init__(self, fs):
        self.fs = fs
        self.win = max(4, round(.15 * fs))
        self.ring = [0.0] * self.win
        self.k = 0
        self.sum = 0.0
        self.p1 = self.p2 = self.peak = 0.0
        self.last = -1e9
        self.above = False
        self.decay = 0.5 ** (1 / (2 * fs))

    def push(self, x, i):
        d = x - self.p2
        self.p2, self.p1 = self.p1, x
        e = d * d
        self.sum += e - self.ring[self.k]
        self.ring[self.k] = e
        self.k = (self.k + 1) % self.win
        m = self.sum / self.win
        self.peak = max(self.peak * self.decay, m)
        thr = .35 * self.peak
        if self.above and m < thr * .5:
            self.above = False
        if not self.above and self.peak > 1e-4 and m > thr and i - self.last > .27 * self.fs:
            self.above = True
            self.last = i
            return True
        return False


def process_session(s: dict):
    """Returns (filtered_mV list with None for gaps/lead-off, beat indices)."""
    fs, gain = s["fs"], s.get("gain", FRONTEND_GAIN)
    f, d = FilterChain(fs), BeatDetector(fs)
    out, beats, lo, li = [], [], 0, 0
    imu = s.get("imu", [])
    for i, r in enumerate(s["ecg"]):
        while li < len(imu) and imu[li][0] <= i:
            lo = imu[li][7] & 3
            li += 1
        if r is None or lo:
            out.append(None)
            if r is None:
                f.reset()
            continue
        y = f(r * LSB_MV / gain)
        out.append(y)
        if d.push(y, i):
            beats.append(i)
    return out, beats


def summarize(s: dict) -> dict:
    _, beats = process_session(s)
    fs = s["fs"]
    hrs = [60 / ((b - a) / fs) for a, b in zip(beats, beats[1:]) if .27 < (b - a) / fs < 2.2]
    miss = sum(1 for v in s["ecg"] if v is None)
    rx, lost = s["packets"]["rx"], s["packets"]["lost"]
    return {
        "dur": len(s["ecg"]) / fs,
        "beats": len(beats),
        "hrAvg": sum(hrs) / len(hrs) if hrs else None,
        "hrMin": min(hrs) if hrs else None,
        "hrMax": max(hrs) if hrs else None,
        "missPct": miss / len(s["ecg"]) * 100 if s["ecg"] else 0,
        "lossPct": lost / (rx + lost) * 100 if rx + lost else 0,
    }


def session_to_csv(s: dict) -> str:
    """Same header and columns as the dashboard's CSV export."""
    out, _ = process_session(s)
    import json
    lines = [
        f"# Medi Patch session {s['id']}", f"# subject: {s.get('subject', '')}", f"# start: {s['start']}",
        f"# fs_hz: {s['fs']}", f"# frontend_gain: {s['gain']}", f"# source: {s.get('source', '')}",
        f"# device: {json.dumps(s.get('device', {}), separators=(',', ':'))}",
        f"# packets_rx: {s['packets']['rx']}, packets_lost: {s['packets']['lost']}",
        f"# notes: {s.get('notes', '').replace(chr(10), ' ')}",
        "i,t_s,ecg_raw_counts,ad8232_out_mV,ecg_mV_filtered,missing,lead_off,ax_mg,ay_mg,az_mg,gx_dps,gy_dps,gz_dps,marker",
    ]
    marks = {m["i"]: m["label"] for m in s.get("markers", [])}
    imu, li, cur = s.get("imu", []), 0, [0] * 8
    for i, r in enumerate(s["ecg"]):
        while li < len(imu) and imu[li][0] <= i:
            cur = imu[li]
            li += 1
        f = out[i]
        lines.append(",".join(str(v) for v in [
            i, f"{i / s['fs']:.4f}", "" if r is None else r, "" if r is None else f"{r * LSB_MV:.3f}",
            "" if f is None else f"{f:.4f}", 1 if r is None else 0, 1 if cur[7] & 3 else 0,
            cur[1], cur[2], cur[3], f"{cur[4] / 10:.1f}", f"{cur[5] / 10:.1f}", f"{cur[6] / 10:.1f}",
            f'"{marks[i]}"' if i in marks else "",
        ]))
    return "\n".join(lines)


def session_from_packets(packets, fs=250, meta=None) -> dict:
    """Build a dashboard session dict from decoded ECG packets, filling seq gaps with None."""
    meta = meta or {}
    s = {"id": meta.get("id", "MP-IMPORT"), "v": 1, "subject": meta.get("subject", ""),
         "placement": meta.get("placement", "Lead I (RA–LA, RL ref)"), "notes": meta.get("notes", ""),
         "start": meta.get("start", "1970-01-01T00:00:00.000Z"), "fs": fs, "gain": FRONTEND_GAIN,
         "source": meta.get("source", "File"), "device": meta.get("device", {}),
         "packets": {"rx": 0, "lost": 0}, "markers": [], "ecg": [], "imu": []}
    last = None
    for p in packets:
        if last is not None:
            gap = (p.seq - ((last + 1) & 0xFFFF)) & 0xFFFF
            if 0 < gap < 2000:
                s["packets"]["lost"] += gap
                s["ecg"].extend([None] * (gap * len(p.ecg)))
        last = p.seq
        s["packets"]["rx"] += 1
        s["imu"].append([len(s["ecg"]), *p.accel_mg, *p.gyro_dps10, p.flags])
        s["ecg"].extend(p.ecg)
    s["summary"] = summarize(s)
    return s


def rng(seed=7):
    return random.Random(seed)
