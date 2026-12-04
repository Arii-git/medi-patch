# Medi Patch

**Wearable single-lead ECG + motion patch: proof of concept.**
XIAO ESP32C3, AD8232 + ADS1115 ECG front end, MPU-6050 IMU, LiPo, microSD, streaming over BLE to a browser dashboard.

[![CI](https://github.com/Arii-git/medi-patch/actions/workflows/ci.yml/badge.svg)](https://github.com/Arii-git/medi-patch/actions/workflows/ci.yml)
[![Dashboard](https://img.shields.io/badge/live%20dashboard-GitHub%20Pages-d1203a)](https://Arii-git.github.io/medi-patch/)
![Status](https://img.shields.io/badge/status-POC-orange)
![License](https://img.shields.io/badge/license-MIT-blue)

> Research prototype. Not a medical device and not for diagnosis.

**Try it without hardware:** open the [live dashboard](https://Arii-git.github.io/medi-patch/) (built-in simulator), or load a recorded demo session:
[rest + walking](https://Arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_rest_walk.json) ·
[bradycardia](https://Arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_brady.json) ·
[post-exercise](https://Arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_exercise.json)

**New here?** The [user guide](docs/USER_GUIDE.md) explains every part in plain language: the dashboard controls, demo sessions, tools, firmware builds, a demo script and the roadmap.

---

## Overview

| | |
|---|---|
| ECG | Lead I, AD8232 (gain 1100) into ADS1115 at 250 SPS, 125 uV/LSB, lead-off detection |
| Motion | MPU-6050 accel + gyro at 25 Hz, posture and activity |
| Link | BLE 5 GATT (NimBLE), 25 packets/s of 10 samples; USB serial fallback with the same packets |
| Storage | raw packet logs on microSD |
| Power | 3.7 V 400 mAh LiPo, onboard charging, battery % in every status packet |
| Dashboard | single HTML file, Web Bluetooth / Web Serial, live strip at 25 mm/s, HR, IMU, sessions, review, CSV/JSON export |
| Simulation | Wokwi circuit + synthetic ECG; dashboard simulator with 6 scenarios |

## Repository layout

```
medi-patch/
├── firmware/              PlatformIO project (Arduino on ESP32-C3)
│   ├── include/           pins.h, config.h
│   ├── lib/protocol/      packet encoder/decoder + synthetic ECG (portable, unit tested)
│   ├── src/               ecg_adc, imu, battery, ble_link, serial_link, sd_logger, device_info, main
│   ├── test/              host unit tests (pio test -e native)
│   ├── diagram.json       Wokwi circuit
│   └── wokwi.toml         Wokwi config
├── dashboard/             index.html: the monitoring dashboard
├── tools/                 Python: demo data generator, serial decoder, SD log converter
├── data/samples/          demo sessions (JSON + CSV), serial capture, SD log
├── hardware/              BOM and pin map (Markdown + CSV)
├── docs/                  architecture, wiring, packet format, Wokwi, bring-up
└── .github/workflows/     CI (tests + builds) and GitHub Pages for the dashboard
```

## Quick start

### 1. Dashboard (no hardware)

```bash
cd medi-patch
python -m http.server 8000
# Chrome or Edge: http://localhost:8000/dashboard/
```

The simulator starts on its own. **Sessions > Import JSON** loads any file in `data/samples/`.
Web Bluetooth and Web Serial need Chrome or Edge on `http://localhost` or HTTPS (GitHub Pages works).

### 2. Simulation (Wokwi for VS Code)

```bash
cd firmware
pio run -e wokwi_text        # readable output; or -e wokwi for binary frames
# VS Code: F1 > Wokwi: Start Simulator
```

Details in [docs/WOKWI.md](docs/WOKWI.md).

### 3. Firmware on the patch

```bash
cd firmware
pio test -e native           # wire-format unit tests on the PC
pio run -e xiao -t upload    # ADS1115 build
pio device monitor           # binary frames; use xiao_debug for readable logs
```

| Environment | ECG ADC | BLE | Notes |
|---|---|---|---|
| `xiao` | ADS1115 | yes | default |
| `xiao_internal_adc` | ESP32-C3 ADC on D1 | yes | no ADS1115 needed |
| `xiao_debug` | ADS1115 | yes | readable text instead of frames |
| `wokwi` / `wokwi_text` | pot or generated ECG | no | simulator |
| `native` | | | host unit tests |

Then follow [docs/BRINGUP.md](docs/BRINGUP.md).

### 4. Tools

```bash
pip install -r tools/requirements.txt
python tools/gen_demo_data.py                                   # regenerate data/samples
python tools/decode_serial.py data/samples/serial_capture.bin   # or COM5 / rfc2217://localhost:4000
python tools/sd_to_csv.py data/samples/sd_log_sample.bin --json session.json
python tools/decode_serial.py data/samples/serial_capture.bin --json captures/serial.json   # -> dashboard session
node tools/dashboard_check.mjs        # headless dashboard check (needs: npm install --no-save playwright)
```

## Hardware

Wiring, breadboard layout and electrode placement: [docs/WIRING.md](docs/WIRING.md). Parts: [hardware/BOM.md](hardware/BOM.md).

| Signal | XIAO pin |
|---|---|
| I2C SDA / SCL | D4 / D5 |
| ADS1115 ALERT/RDY | D6 |
| AD8232 LO+ / LO- | D2 / D3 |
| AD8232 OUT | ADS1115 A0 (and D1) |
| Battery sense | A0 (2 x 220 kOhm) |
| SD CS / SCK / MISO / MOSI | D7 / D8 / D9 / D10 |

## Data format

One packet format for BLE, USB serial and SD logs: 42-byte ECG packets (10 samples + IMU) at 25 Hz and a 16-byte status packet at 1 Hz.
Full spec: [docs/PACKET_FORMAT.md](docs/PACKET_FORMAT.md). Demo files: [data/README.md](data/README.md).

## Roadmap

- [x] Dashboard with simulator, sessions and export
- [x] Firmware scaffold, wire format with unit tests, Wokwi circuit
- [ ] Bring-up on the breadboard (see checklist)
- [ ] ADS1115 custom chip for Wokwi
- [ ] Enclosure and flexible patch PCB (v1)

## License

MIT, see [LICENSE](LICENSE).

## Author

**Arihant Chordia**: [github.com/Arii-git](https://github.com/Arii-git)
