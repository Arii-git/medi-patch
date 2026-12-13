<div align="center">

# Medi Patch

A wearable single-lead ECG and motion patch built from dev boards, with a browser dashboard that needs no install.
XIAO ESP32-C3, AD8232 front end into an ADS1x15 ADC, MPU-6050 IMU, 400 mAh LiPo, BLE 5 and USB serial.

[![CI](https://github.com/Arii-git/medi-patch/actions/workflows/ci.yml/badge.svg)](https://github.com/Arii-git/medi-patch/actions/workflows/ci.yml)
[![Dashboard](https://img.shields.io/badge/live%20dashboard-GitHub%20Pages-d1203a)](https://arii-git.github.io/medi-patch/)
![Board](https://img.shields.io/badge/board-Seeed%20XIAO%20ESP32--C3-E7352C?logo=espressif&logoColor=white)
![Firmware](https://img.shields.io/badge/firmware-1.1.0%20(Arduino%20%2B%20FreeRTOS)-00979D?logo=arduino&logoColor=white)
![Wire format](https://img.shields.io/badge/wire%20format-v1.1-6A1B9A)
![Python](https://img.shields.io/badge/tools-Python%203.12-3776AB?logo=python&logoColor=white)
![Licence](https://img.shields.io/badge/licence-MIT-2E7D32)
![Status](https://img.shields.io/badge/status-research%20prototype-E67E22)

</div>

> **Research prototype. Not a medical device and not for diagnosis.** Never wear the electrodes while the patch is wired to a mains-powered computer without USB isolation.

Medi Patch records one ECG lead (Lead I) at 250 samples per second together with chest motion, and streams both to a dashboard in Chrome or Edge over Web Bluetooth or Web Serial. The patch itself works out tilt, detects falls and can count heart beats; the dashboard adds filtering, heart rate, breathing rate, posture alerts, rhythm flags for review, recording, a review view and a one-page report. Firmware, dashboard and Python tools share one packet format with host unit tests, so a recording from any source opens in every tool.

**Try it without hardware:** open the [live dashboard](https://arii-git.github.io/medi-patch/) and press **Simulate**, or load a recorded demo session:
[rest + walking](https://arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_rest_walk.json) ·
[bradycardia](https://arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_brady.json) ·
[post-exercise](https://arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_exercise.json)

## Why I built this

Holter monitors and clinical patch recorders are expensive and closed: the raw signal stays inside the vendor's software. I wanted a patch a student can build on a breadboard for under Rs 5,000, where every byte from the electrode to the screen is documented and testable, and where motion is recorded alongside the ECG so that artefacts, posture and falls can be read next to the heart rate instead of guessed at.

## Numbers at a glance

| Item | Value |
|---|---|
| ECG | Lead I (RA, LA, RL reference), AD8232 gain 1100, 250 SPS, 125 µV per count at the ADC input |
| ADC | ADS1115 (16-bit) or ADS1015 (12-bit, sold on many "ADS1115" boards), detected at boot from the ALERT/RDY pulse rate; same units for both |
| Motion | MPU-6050 at 25 Hz, ±8 g and ±500 °/s; tilt from a complementary filter on the patch |
| Link | 25 packets/s of 10 samples each; 42-byte ECG packet, 24-byte status packet at 1 Hz; BLE MTU 247 |
| Wire format | v1.1, reads and is read by v1 in both directions |
| On-patch detectors | fall (impact, then lying still), beat detector for heart rate (optional), tilt |
| Reliability | 5 s task watchdog with last restart reason, packet sequence numbers that keep counting through link drops, BLE auto-reconnect |
| Power | 3.7 V 400 mAh LiPo through a DW01A protection board and slide switch, onboard USB charging, auto power-off after 5, 10 or 30 min with no host (default 10) |
| Updates | firmware over the air, over BLE (160-byte chunks) or USB (240-byte chunks), into the spare OTA slot |
| Tests | 11 wire-format and 21 detector unit tests on the host (`pio test -e native`); headless dashboard check in CI |
| Parts budget | under Rs 5,000, all on dev boards |

## How it works

```mermaid
flowchart LR
    E["Electrodes<br/>RA, LA, RL"] --> A["AD8232<br/>gain 1100, LO+ / LO-"]
    A -->|"analog"| ADC["ADS1x15 A0<br/>250 SPS, ALERT/RDY"]
    IMU["MPU-6050<br/>accel + gyro"] -->|"I2C 0x68"| MCU
    ADC -->|"I2C 0x48"| MCU["XIAO ESP32-C3<br/>FreeRTOS firmware 1.1.0"]
    BAT["LiPo + protection board<br/>switch, divider on A0"] --> MCU
    MCU -->|"BLE GATT notify"| D["Dashboard<br/>dashboard/index.html"]
    MCU -->|"USB CDC frames A5 5A"| D
    MCU -->|"USB serial"| T["Python tools<br/>decode_serial.py"]
    D --> S["Sessions in IndexedDB<br/>CSV / JSON / PDF report"]
```

Sampling never waits on the radio. The ADC's ready pin interrupts the sample task, which reads 10 ECG samples and one IMU sample, runs the tilt, fall and beat detectors, and puts a packet in a 2-second queue. A separate link task sends each packet over BLE and USB, sends a status packet every second and handles control commands. If the queue overflows, the oldest packet is dropped and counted, and the sequence number tells the dashboard exactly where the gap is.

```mermaid
flowchart TD
    R(["ADS1x15 ALERT/RDY interrupt, 250 Hz"]) --> ST["Sample task<br/>10 ECG samples + 1 IMU read"]
    ST --> DET["Detectors<br/>tilt, fall, beats"]
    DET --> Q["Packet queue<br/>50 packets = 2 s, drop oldest"]
    Q --> LT["Link task"]
    LT --> BLE["BLE notify<br/>ECG, Status, Aux"]
    LT --> USB["USB serial frames"]
    C["Control writes<br/>start, stop, ping, settings, OTA"] --> LT
    W["Task watchdog, 5 s"] -.-> ST
    W -.-> LT
```

The dashboard is one HTML file. It parses the same packets in JavaScript, filters the ECG (0.5 to 40 Hz band-pass and a 50 Hz notch), finds R peaks for heart rate, estimates breathing from chest motion, and compares tilt with an "upright" reference the wearer sets once. Its built-in simulator builds real v1.1 packets and feeds them through the same parser, so the whole data path can be checked without a patch.

## Results so far

- The breadboard build passes bring-up stages 1 to 7 in [docs/BUILD.md](docs/BUILD.md): XIAO, ADC, IMU, AD8232 and battery, then the main firmware streaming to the dashboard over USB and BLE in Chrome.
- The ADC board bought as an ADS1115 turned out to carry an ADS1015 (ready pulses at about 2,400 per second at its default rate, readings in 2 mV steps). The firmware now detects the chip and sets 250 SPS for either part.
- The patch runs from its own battery over BLE, with the dashboard telling apart battery, USB charging, full and no battery.
- Still to do: an on-body ECG check with gel electrodes, real fall tests, and recorded sessions to replace the synthetic demo data.

## Quick start

On a new laptop with nothing installed, start with [docs/SETUP.md](docs/SETUP.md).

### Dashboard (no hardware)

```bash
git clone https://github.com/Arii-git/medi-patch.git
cd medi-patch
python -m http.server 8000
# Chrome or Edge: http://localhost:8000/dashboard/
```

Web Bluetooth and Web Serial need Chrome or Edge on `http://localhost` or HTTPS (GitHub Pages works). Brave blocks Web Bluetooth. Firefox and Safari can still use the simulator and review.

### Firmware

```bash
cd firmware
pio test -e native                 # wire-format and detector unit tests on the PC
pio run -e xiao -t upload          # ADS1115 / ADS1015 build
pio device monitor -b 921600       # binary frames; use -e xiao_debug for readable logs
```

| Environment | ECG ADC | BLE | Notes |
|---|---|---|---|
| `xiao` | ADS1115 or ADS1015 | yes | default |
| `xiao_internal_adc` | ESP32-C3 ADC on D1 | yes | no external ADC needed |
| `xiao_debug` | ADS1115 or ADS1015 | yes | readable text instead of frames |
| `wokwi` / `wokwi_text` | potentiometer or generated ECG | no | simulator, see [docs/WOKWI.md](docs/WOKWI.md) |
| `native` | | | host unit tests |

The first flash of 1.1.0 must go over USB. After that, **Update firmware** in the dashboard sends a new `firmware.bin` over BLE or USB.

### Hardware

Build the breadboard stage by stage with [docs/BUILD.md](docs/BUILD.md), then tick [docs/BRINGUP.md](docs/BRINGUP.md). Pin map and electrode placement: [docs/WIRING.md](docs/WIRING.md). Parts: [hardware/BOM.md](hardware/BOM.md).

| Signal | XIAO pin |
|---|---|
| I2C SDA / SCL (ADC, IMU) | D4 / D5 |
| ADC ALERT/RDY | D6 |
| AD8232 LO+ / LO- | D2 / D3 |
| AD8232 OUT | ADC A0 (and D1) |
| Battery sense | D0 / A0 (2 x 220 kΩ) |
| microSD CS / SCK / MISO / MOSI (deferred) | D7 / D8 / D9 / D10 |

### Python tools

```bash
pip install -r tools/requirements.txt
python tools/gen_demo_data.py                                   # rebuild data/samples
python tools/decode_serial.py data/samples/serial_capture.bin   # or a COM port, add --ping
python tools/decode_serial.py COM3 --seconds 30 --json captures/live.json   # live capture -> dashboard session
python tools/sd_to_csv.py data/samples/sd_log_sample.bin --json session.json
node tools/dashboard_check.mjs                                  # headless dashboard check (npm install --no-save playwright)
```

## Documentation

| Document | Contents |
|---|---|
| [docs/SETUP.md](docs/SETUP.md) | setting up a new Windows laptop from nothing: apps, extensions, drivers and commands |
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | plain-language guide to the dashboard, demo sessions, tools, firmware and a demo script |
| [docs/BUILD.md](docs/BUILD.md) | parts check, buy list, safety rules and the wire-by-wire build in stages |
| [docs/BRINGUP.md](docs/BRINGUP.md) | bring-up checklist for a finished board |
| [docs/WIRING.md](docs/WIRING.md) | pin map, power path, breadboard layout, electrode placement |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | firmware tasks, data path and design choices |
| [docs/PACKET_FORMAT.md](docs/PACKET_FORMAT.md) | wire format v1.1: packets, flags, control opcodes, OTA flow, compatibility with v1 |
| [docs/WOKWI.md](docs/WOKWI.md) | running the firmware in the Wokwi simulator |
| [dashboard/README.md](dashboard/README.md) | dashboard features and storage |
| [data/README.md](data/README.md) | demo files, session JSON and CSV columns |
| [CHANGELOG.md](CHANGELOG.md) | release notes |

## Repository layout

```
medi-patch/
├── firmware/                PlatformIO project (Arduino on ESP32-C3, FreeRTOS)
│   ├── include/             pins.h, config.h (version, rates, watchdog, auto power-off, IMU mounting)
│   ├── lib/protocol/        packet encoder/decoder and synthetic ECG (portable, unit tested)
│   ├── lib/detectors/       tilt filter, fall detector, beat detector (portable, unit tested)
│   ├── src/                 ecg_adc, imu, battery, ble_link, serial_link, ota, settings, sd_logger, device_info, main
│   ├── test/                host unit tests: test_packet, test_detectors
│   ├── diagram.json         Wokwi circuit
│   └── wokwi.toml           Wokwi config
├── dashboard/index.html     the monitoring dashboard (single file)
├── tools/                   Python protocol library, demo data generator, serial decoder, SD log converter, dashboard check
├── data/samples/            synthetic demo sessions (JSON, CSV), serial capture, SD log
├── hardware/                BOM and pin map (Markdown and CSV), bench_test/ standalone bring-up sketch
├── docs/                    setup, user guide, build, bring-up, wiring, architecture, packet format, Wokwi
└── .github/workflows/       CI (tests, builds, tools, dashboard) and GitHub Pages for the dashboard
```

## Roadmap

- [x] Dashboard with simulator, sessions and export
- [x] Wire format with unit tests, firmware for three ADC options, Wokwi circuit
- [x] Breadboard build and bring-up (stages 1 to 7), ADS1015 detection
- [x] v1.1: tilt, fall alert, heart rate on the patch, watchdog, auto power-off, firmware update over the air, new dashboard with profiles, review and report
- [ ] On-body ECG check with gel electrodes and recorded sessions
- [ ] Bench-measured battery life and current draw
- [ ] microSD logging on the patch (the current slot does not seat a card)
- [ ] ADS1x15 custom chip for Wokwi
- [ ] Perfboard, enclosure and a flexible patch PCB

## Citation

If you use this work, please cite it with [CITATION.cff](CITATION.cff). GitHub shows a "Cite this repository" button for it.

```bibtex
@software{medi_patch_2026,
  author  = {Chordia, Arihant},
  title   = {{Medi Patch}: A Low-Cost Wearable Single-Lead ECG and Motion Patch with an Open Wire Format and Browser Dashboard},
  year    = {2026},
  version = {1.1.0},
  url     = {https://github.com/Arii-git/medi-patch}
}
```

## Licence

Released under the [MIT licence](LICENSE). Third-party libraries (Adafruit ADS1X15, NimBLE-Arduino and the others pinned in `firmware/platformio.ini`) keep their own licences.

## Author

**Arihant Chordia**, [github.com/Arii-git](https://github.com/Arii-git)

Department of Electronics and Communication Engineering, SRM Institute of Science and Technology, Kattankulathur, Chennai, India.
