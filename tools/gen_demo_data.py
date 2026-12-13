#!/usr/bin/env python3
"""Generate the demo and sample data in data/samples/ (deterministic, fixed seed).

    python tools/gen_demo_data.py            # writes data/samples/*

Outputs
  session_*.json        dashboard sessions (Sessions -> Import JSON)
  session_rest_walk.csv same columns as the dashboard CSV export
  serial_capture.bin    USB serial byte stream: boot text + framed info/ECG/status/PONG (wire format v1.1),
                        with a fall at 12 s (impact, then lying still) and the on-patch heart rate enabled
  sd_log_sample.bin     microSD log: back-to-back raw ECG packets
"""
from __future__ import annotations

import json
import math
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mp_protocol import (ECG_F_FALL, ECG_F_HR_ON, ECG_F_IMU_VALID, FRONTEND_GAIN, LSB_MV,  # noqa: E402
                         ST_CFG_FALL_DET, ST_CFG_HR_ONBOARD, ST_EV_FALL, ST_F_ADS1115, ST_F_IMU_OK,
                         ST_F_STREAMING, ST_F_USB_POWER, TILT_UNKNOWN, EcgPacket, PongPacket, StatusPacket,
                         ecg_shape, frame, rng, session_from_packets, session_to_csv)

FS, N = 250, 10
OUT = Path(__file__).resolve().parent.parent / "data" / "samples"
FW = (1, 1, 0)
FW_STR = "1.1.0"
DEVICE = {"name": "MediPatch-SIM0", "id": "MP-SIM0", "fw": FW_STR, "hw": "Simulator", "adc": "ADS1115",
          "imu": "MPU6050"}
T0 = datetime(2026, 12, 1, 10, 0, 0, tzinfo=timezone.utc)


def tilt_from_accel(a):
    """Angle between body +Y (towards the head) and vertical, from gravity alone.
    The patch fuses the gyro too (complementary filter); for steady demo data this is close enough."""
    m = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2)
    if m < 300:
        return TILT_UNKNOWN
    return min(126, round(math.degrees(math.acos(max(-1.0, min(1.0, a[1] / m))))))


def synth_packets(duration_s, bpm_at, walk_at=lambda t: False, leadoff_at=lambda t: False,
                  drop_at=lambda k, t: False, seed=7):
    """Yield (EcgPacket, delivered) like the firmware would produce them."""
    r = rng(seed)
    noise = lambda: r.random() - .5  # noqa: E731
    phase, rr, beat, seq = 0.0, 60 / bpm_at(0), 0, 0
    for k in range(int(duration_s * FS / N)):
        t = k * N / FS
        walk, lo = walk_at(t), leadoff_at(t)
        if walk:
            imu = (round(120 * math.sin(2 * math.pi * 1.8 * t) + 40 * noise()),
                   round(980 + 260 * math.sin(2 * math.pi * 1.8 * t + 1) + 60 * noise()),
                   round(160 + 90 * math.sin(2 * math.pi * .9 * t)),
                   round(300 * math.sin(2 * math.pi * 1.8 * t)), round(150 * noise()),
                   round(220 * math.sin(2 * math.pi * .9 * t)))
        else:
            imu = (round(18 + 6 * noise()), round(985 + 6 * noise()), round(150 + 6 * noise()),
                   round(8 * noise()), round(8 * noise()), round(8 * noise()))
        ecg = []
        for i in range(N):
            ti = t + i / FS
            phase += 1 / (FS * rr)
            if phase >= 1:
                phase -= 1
                beat += 1
                rr = 60 / bpm_at(ti) * (1 + .04 * math.sin(beat * .45) + .03 * noise())
            mv = (ecg_shape(phase) + .15 * math.sin(2 * math.pi * .25 * ti)
                  + .05 * math.sin(2 * math.pi * 50 * ti) + .04 * noise())
            if walk:
                mv += .25 * math.sin(2 * math.pi * 1.8 * ti) + .24 * noise()
            out = 1650 + mv * FRONTEND_GAIN
            if lo:
                out = 3300 * (1 if r.random() < .5 else .98)
            ecg.append(max(0, min(26400, round(out / LSB_MV))))
        flags = ECG_F_IMU_VALID | (3 if lo else 0)
        pkt = EcgPacket(flags, seq, 1500 + round(t * 1000), imu[:3], imu[3:], ecg, tilt_from_accel(imu[:3]))
        seq += 1
        yield pkt, not drop_at(k, t)


def make_session(sid_time, subject, notes, source, packets, markers=()):
    delivered = [p for p, ok in packets if ok]
    s = session_from_packets(delivered, FS, {
        "id": "MP-" + sid_time.strftime("%Y%m%d-%H%M%S"), "subject": subject, "notes": notes,
        "start": sid_time.isoformat(timespec="milliseconds").replace("+00:00", "Z"),
        "source": source, "device": DEVICE})
    s["markers"] = [{"i": int(t * FS), "label": lab} for t, lab in markers]
    return s


def write_json(path, s):
    path.write_text(json.dumps(s, separators=(",", ":")), encoding="utf-8", newline="\n")


def main():
    OUT.mkdir(parents=True, exist_ok=True)

    rest_walk = make_session(
        T0, "DEMO-01",
        "Demo: 25 s rest, then walking. Lead-off 40-44 s, about 2 % packet loss while walking.",
        "Simulator (demo)",
        list(synth_packets(
            60, bpm_at=lambda t: 72 if t < 25 else 92, walk_at=lambda t: t >= 25,
            leadoff_at=lambda t: 40 <= t < 44, drop_at=lambda k, t: t >= 25 and k % 33 == 7, seed=11)),
        markers=[(25, "Start walking"), (40, "Electrode pulled")])
    write_json(OUT / "session_rest_walk.json", rest_walk)
    (OUT / "session_rest_walk.csv").write_text(session_to_csv(rest_walk) + "\n", encoding="utf-8", newline="\n")

    rest = make_session(T0 + timedelta(minutes=5), "DEMO-02", "Demo: seated rest, clean signal.",
                        "Simulator (normal)", list(synth_packets(30, lambda t: 68, seed=21)))
    write_json(OUT / "session_rest.json", rest)

    brady = make_session(T0 + timedelta(minutes=10), "DEMO-03", "Demo: bradycardia around 48 bpm.",
                         "Simulator (brady)", list(synth_packets(30, lambda t: 48, seed=31)))
    write_json(OUT / "session_brady.json", brady)

    exercise = make_session(T0 + timedelta(minutes=15), "DEMO-04", "Demo: post-exercise, ~118 bpm.",
                            "Simulator (exercise)", list(synth_packets(30, lambda t: 118, seed=41)))
    write_json(OUT / "session_exercise.json", exercise)

    # USB serial capture: what the dashboard / decode_serial.py read from the COM port.
    info = json.dumps({"id": "MP-SIM0", "name": "MediPatch-SIM0", "fw": FW_STR, "hw": "Simulator",
                       "adc": "ADS1115", "fs": FS, "n": N, "gain": FRONTEND_GAIN, "imu": "MPU6050",
                       "reset": "power-on", "ota": True, "hr_onboard": True, "autooff": 10},
                      separators=(",", ":")).encode()
    stream = bytearray(f"\r\nMedi Patch fw {FW_STR} | ADC ADS1115 | MediPatch-SIM0\r\n".encode())
    stream += frame(bytes([3]) + info)
    stream += frame(PongPacket(0, 1480).encode())          # answer to identify (0x06): token 0
    batt = 4080.0
    fall = False
    for p, ok in synth_packets(20, lambda t: 75, drop_at=lambda k, t: k in (120, 121, 300), seed=51):
        t = (p.t_ms - 1500) / 1000
        # A fall at 12 s: a 3 g impact, then lying on the back (gravity along +Z), still.
        # The patch latches the fall after 2 s of stillness and holds it until acknowledged (0x0B) or 60 s.
        if 12.0 <= t < 12.2:
            p.accel_mg, p.gyro_dps10 = (900, 1500, 2400), (1800, -600, 400)
        elif t >= 12.2:
            p.accel_mg, p.gyro_dps10 = (20 + p.accel_mg[0] % 7, 30 + p.accel_mg[2] % 7, 995), (3, -2, 1)
        p.tilt_deg = tilt_from_accel(p.accel_mg) if t < 12 or t >= 13 else min(88, 9 + round((t - 12) * 80))
        fall = fall or t >= 14.2
        p.flags |= ECG_F_HR_ON | (ECG_F_FALL if fall else 0)
        if ok:
            stream += frame(p.encode())
        if p.seq % 25 == 24:
            batt -= .4
            st = StatusPacket(round((batt - 3300) / 900 * 100), round(batt), 0,
                              ST_F_IMU_OK | ST_F_ADS1115 | ST_F_STREAMING | ST_F_USB_POWER, FS,
                              (p.seq + 1) // 25, 0, FW,
                              hr_bpm=75 if t >= 5 else 0, reset_reason=1,
                              cfg_flags=ST_CFG_HR_ONBOARD | ST_CFG_FALL_DET, autooff_min=10,
                              events=ST_EV_FALL if fall else 0)
            stream += frame(st.encode())
        if p.seq == 250:                                      # answer to a ping (0x0C) with token 0x1234
            stream += frame(PongPacket(0x1234, p.t_ms + 40).encode())
    (OUT / "serial_capture.bin").write_bytes(bytes(stream))

    # SD log: raw packets only, no framing.
    sd = b"".join(p.encode() for p, _ in synth_packets(20, lambda t: 80, seed=61))
    (OUT / "sd_log_sample.bin").write_bytes(sd)

    for f in sorted(OUT.iterdir()):
        print(f"{f.name:28s} {f.stat().st_size:>9,d} bytes")
    s = rest_walk["summary"]
    print(f"rest_walk: {s['beats']} beats, HR avg {s['hrAvg']:.0f} bpm, loss {s['lossPct']:.1f} %")
    print("PASS")


if __name__ == "__main__":
    main()
