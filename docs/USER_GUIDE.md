# Medi Patch user guide

A plain-language guide to everything in this repository: what it is, what works today, how to use each part, and what comes next.

> Research prototype. Not a medical device and not for diagnosis.

## Contents

1. [What Medi Patch is](#1-what-medi-patch-is)
2. [Status: what works today](#2-status-what-works-today)
3. [Opening the dashboard](#3-opening-the-dashboard)
4. [Dashboard tour](#4-dashboard-tour)
5. [Demo sessions](#5-demo-sessions)
6. [Python tools](#6-python-tools)
7. [Firmware: build, flash, simulate](#7-firmware-build-flash-simulate)
8. [Demo script](#8-demo-script)
9. [Known limits and next steps](#9-known-limits-and-next-steps)

---

## 1. What Medi Patch is

Medi Patch is a wearable single-lead ECG and motion patch. A small board on the chest records the heart's electrical signal and the wearer's movement, and sends both to a web dashboard over Bluetooth Low Energy (BLE).

| Part | What it does |
|---|---|
| **Seeed XIAO ESP32C3** | the microcontroller: reads the sensors, sends data over BLE or USB, writes logs to microSD |
| **AD8232** | ECG front end: picks up the heart signal from three gel electrodes and amplifies it 1100 times |
| **ADS1115** | 16-bit ADC: turns the AD8232 output into numbers, 250 samples per second |
| **MPU-6050** | accelerometer and gyroscope: posture and activity |
| **microSD** | raw logs of everything the patch sends |
| **400 mAh LiPo** | battery, charged through the XIAO's USB-C port |
| **Dashboard** | one HTML file that runs in Chrome or Edge: live ECG, heart rate, motion, recording, review and export |

How the data flows:

```
electrodes -> AD8232 -> ADS1115 -> XIAO ESP32C3 -> BLE or USB serial -> dashboard (browser)
MPU-6050 ---------------------------^         \-> microSD log -> tools/sd_to_csv.py -> dashboard
```

All three paths (BLE, USB serial, microSD) carry the same packet format, so every tool reads every source. The format is in [PACKET_FORMAT.md](PACKET_FORMAT.md).

## 2. Status: what works today

| Area | State |
|---|---|
| Dashboard | done: simulator, live view, recording, sessions, review, CSV/JSON export and import, BLE and USB serial connect |
| Packet format | done: same in firmware (C++), dashboard (JavaScript) and tools (Python) |
| Unit tests | **6 of 6 pass** (`pio test -e native`) |
| Firmware builds | **all 5 ESP32 builds compile without warnings**: `xiao`, `xiao_internal_adc`, `xiao_debug`, `wokwi`, `wokwi_text`. Platform and library versions are pinned in `firmware/platformio.ini` |
| Demo data and tools | done: generator, serial decoder, SD log converter, all tested |
| CI | runs the tests, all builds and the tool checks on every push to `main` |
| Wokwi simulation | circuit and config ready, full run-through is the next phase |
| Real hardware | not wired yet |

Project phases: Phase 0 (setup check) and Phase 1 (firmware builds) are done. Phases 2 to 6 are in [section 9](#9-known-limits-and-next-steps).

## 3. Opening the dashboard

### On your PC

From the repository root (the folder with `README.md`):

```bash
python -m http.server 8000
```

Then open **http://localhost:8000/dashboard/** in **Chrome or Edge**. Leave the terminal running while you use the dashboard; press `Ctrl+C` to stop it.

Why a local server and not a double-click on `index.html`: Web Bluetooth, Web Serial and the demo-session links only work on `http://localhost` or HTTPS.

### Online (GitHub Pages)

**https://arii-git.github.io/medi-patch/** opens the dashboard. It goes live after the "Dashboard on GitHub Pages" workflow has run once:

1. On GitHub: **Settings > Pages > Build and deployment > Source = GitHub Actions** (one time).
2. **Actions > Dashboard on GitHub Pages > Run workflow**.
3. When the run is green, open the link. It redeploys on its own whenever `dashboard/` or `data/` changes on `main`.

### Browser support

| Browser | Simulator, review, import/export | BLE and USB serial |
|---|---|---|
| Chrome, Edge (desktop) | yes | yes |
| Firefox, Safari | yes | no |

## 4. Dashboard tour

### Top bar

| Control | What it does |
|---|---|
| **Connect patch** | Web Bluetooth. Pick `MediPatch-XXXX` from the list. Streaming starts as soon as it connects |
| **USB serial** | Web Serial fallback for a patch plugged in by USB-C. Pick its COM port. Same data as BLE |
| **Scenario list** | chooses what the simulator plays (table below) |
| **Simulate** | starts the simulator with the chosen scenario. It also starts on its own when the page opens |
| **Disconnect** | stops the current source (patch, serial or simulator) |

Simulator scenarios:

| Scenario | What you see |
|---|---|
| Normal sinus 72 bpm | clean resting ECG |
| Exercise 118 bpm | fast heart rate |
| Bradycardia 48 bpm | slow heart rate |
| Walking (motion artifact) | noisy baseline, motion panel shows activity |
| Weak link (8% packet loss) | gaps in the trace, loss % rises in the link tile |
| Electrode lead-off | red lead-off banner, signal shows as lost |

### Status tiles

| Tile | Meaning |
|---|---|
| **Heart rate** | beats per minute from R-peak detection; the heart blinks on each beat; below it the last RR interval |
| **Signal** | signal quality and the LO+ / LO- lead-off pins |
| **Battery** | battery % and voltage from the patch (status packet, once a second) |
| **Motion** | activity and posture from the MPU-6050 |
| **BLE link** | packets per second (25 is normal) and packet loss % |
| **Session** | recording timer, or "Not recording" |

### ECG strip

| Control | What it does |
|---|---|
| **Gain 5 / 10 / 20** | vertical scale in mm per mV (10 is the clinical standard) |
| **Speed 25 / 50** | sweep speed in mm per second (25 is the clinical standard) |
| **0.5 Hz high-pass** | removes slow baseline wander from breathing and movement |
| **50 Hz notch** | removes mains hum |
| **40 Hz low-pass** | removes muscle and high-frequency noise |
| **Freeze** | stops the sweep so you can look at a beat; press again to resume |

The line under the strip shows the current lead, speed, gain and sample rate. A red banner, "Electrode lead-off: check patch contact", appears when either lead-off pin is high.

### Recording panel

1. Fill in **Subject ID**, **Electrode placement** and **Notes** (optional).
2. Press **● Record** (or the **R** key). The session ID is assigned at this moment.
3. Press **Add marker** (or **M**) to label a moment, for example "start walking".
4. Press **Record** again (or **R**) to stop and save, or **Discard** to throw the recording away.

Sessions are saved in this browser (IndexedDB). They stay after a reload but do not move to another browser or PC: export them to keep them.

### Device panel

Fills in when a real patch is connected: name, device ID, firmware, hardware, ADC type, sample rate, front-end gain, IMU, microSD state, uptime, packets received, drops on the device and time of the last packet.

| Button | Sends |
|---|---|
| **Start stream / Stop stream** | start or stop ECG streaming |
| **SD log on** | start or stop logging to the microSD card (new file each time) |
| **Identify** | blinks the LED if fitted, otherwise writes a log line |

### Motion panel

Live accelerometer (mg), gyroscope (degrees per second) and the activity guess from the MPU-6050.

### Saved sessions

A list of every recording in this browser, with four buttons per row:

| Button | What it does |
|---|---|
| **Review** | opens the session in the review panel |
| **CSV** | downloads it as a spreadsheet (columns in [data/README.md](../data/README.md)) |
| **JSON** | downloads it as a session file that the dashboard can import again |
| **Delete** | removes it from this browser |

**Import JSON** at the top of the list loads a session file: one you exported, a demo from `data/samples/`, or one made by `tools/sd_to_csv.py --json`.

### Review panel

| Control | What it does |
|---|---|
| **Filtered / Raw** | shows the ECG with or without the three filters |
| **◀ 10 s / 10 s ▶** | steps through the recording in 10-second windows |
| Overview strip | the whole session; click it to jump. Markers and gaps (lost packets) are shown on it |
| **Export CSV / Export JSON** | download the session under review |
| **Copy CSV** | copies the CSV to the clipboard, ready to paste into Excel |

At the bottom of the page, **BLE packet format v1** opens a short copy of the packet layout.

## 5. Demo sessions

The `data/samples/` folder has synthetic sessions (no real patient data). Three ways to open one:

- **Link**: add `?session=` to the dashboard address.
  - Local: `http://localhost:8000/dashboard/?session=../data/samples/session_rest_walk.json`
  - Online: `https://arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_rest_walk.json`
- **Import**: Saved sessions > **Import JSON** > pick the file.
- **README**: the three links at the top of the README open the online versions.

| File | Content |
|---|---|
| `session_rest_walk.json` | 60 s: rest, walking from 25 s, lead-off at 40 to 44 s, about 2 % packet loss, 2 markers. The best all-round demo |
| `session_rest.json` | 30 s seated rest, 68 bpm |
| `session_brady.json` | 30 s around 48 bpm |
| `session_exercise.json` | 30 s around 118 bpm |
| `session_rest_walk.csv` | the 60 s session as CSV, for Excel or pandas |
| `serial_capture.bin` | 20 s of raw USB serial bytes, for `decode_serial.py` |
| `sd_log_sample.bin` | 20 s microSD log, for `sd_to_csv.py` |

## 6. Python tools

Install once (Python 3.10 or newer):

```bash
pip install -r tools/requirements.txt
```

| Tool | What it does | Example |
|---|---|---|
| `gen_demo_data.py` | rebuilds every file in `data/samples/` (same output every run) | `python tools/gen_demo_data.py` |
| `decode_serial.py` | reads patch packets from a file, a COM port or the Wokwi simulator and prints packet rate, sequence gaps, loss and a PASS/FAIL line | `python tools/decode_serial.py data/samples/serial_capture.bin` |
| `sd_to_csv.py` | converts a microSD log to CSV, and optionally to a session JSON for the dashboard | `python tools/sd_to_csv.py data/samples/sd_log_sample.bin --json session.json` |
| `mp_protocol.py` | the shared packet encoder/decoder the other tools use (not run on its own) | |
| `dashboard_check.mjs` | opens every demo session in a headless browser, fails on console errors and checks that the dashboard's beats, HR and loss match the Python summary | `node tools/dashboard_check.mjs` |

More options:

```bash
# live from the patch on COM5 for 30 s, saving the raw bytes
python tools/decode_serial.py COM5 --seconds 30 --save capture.bin
# live from the Wokwi simulator
python tools/decode_serial.py rfc2217://localhost:4000 --seconds 15
# print every ECG packet
python tools/decode_serial.py data/samples/serial_capture.bin -v
# turn a capture into a dashboard session (open it with ?session=../captures/wokwi.json)
python tools/decode_serial.py captures/wokwi.bin --json captures/wokwi.json
# check specific session files in the dashboard, using an installed Edge instead of a downloaded browser
node tools/dashboard_check.mjs captures/wokwi.json --channel msedge
# choose the CSV name and sample rate
python tools/sd_to_csv.py MP_3_1.bin --out MP_3_1.csv --fs 250
```

`dashboard_check.mjs` needs Node and the Playwright package, which we do not commit:
`npm install --no-save playwright`, then `npx playwright install chromium` (or pass `--channel msedge`).

## 7. Firmware: build, flash, simulate

Everything runs from the `firmware/` folder with PlatformIO (the VS Code extension, or `pio` in a terminal).

### Builds

| Build | ECG ADC | BLE | Use it for |
|---|---|---|---|
| `xiao` | ADS1115 | yes | the normal patch (default) |
| `xiao_internal_adc` | ESP32-C3 ADC on D1 | yes | a patch without the ADS1115 |
| `xiao_debug` | ADS1115 | yes | first power-up: readable text instead of packets |
| `wokwi` | generated ECG or potentiometer | no | simulator, binary packets |
| `wokwi_text` | generated ECG or potentiometer | no | simulator, one readable line per second |
| `native` | | | unit tests on the PC |

```bash
cd firmware
pio test -e native             # unit tests: expect 6/6 pass
pio run -e xiao                # build only
pio run -e xiao -t upload      # build and flash over USB-C
pio device monitor             # serial output (use xiao_debug to read it as text)
```

If the upload cannot find the board: hold **BOOT** on the XIAO, tap **RESET**, release **BOOT**, then upload again.

Wiring and pins: [WIRING.md](WIRING.md). First power-up checklist: [BRINGUP.md](BRINGUP.md).

### Wokwi simulation

The simulator has no AD8232, ADS1115 or Bluetooth, so the `wokwi` builds use a generated ECG (or a potentiometer), switches for lead-off, a simulated MPU-6050 and microSD, and send data over USB serial.

1. `cd firmware` and `pio run -e wokwi_text`.
2. In `firmware/wokwi.toml`, point the two paths at `wokwi_text` (the commented lines show how).
3. In VS Code: **F1 > Wokwi: Start Simulator** (the first run asks for a free licence key).
4. Expect one line per second like `t=5s seq=125 fs=250 lo=00 ecg=13342 ...`.
5. Try it: flip the LO+ / LO- switches (`lo=` changes), move the MPU-6050 sliders (`acc=` changes), flip the source switch and turn the ECG knob (`ecg=` follows).

For the packet build, set `wokwi.toml` back to `wokwi`, start the simulator, and in a second terminal run `python tools/decode_serial.py rfc2217://localhost:4000 --seconds 15`. Pass = 25 ECG packets per second, 1 status packet per second, no gaps, loss under 1 %.

Full details: [WOKWI.md](WOKWI.md).

## 8. Demo script

About 5 minutes, no hardware needed. Open the online dashboard (or the local one) in Chrome or Edge before you start.

1. **The idea (30 s).** "Medi Patch is a low-cost chest patch that records a single-lead ECG and motion and streams it to any laptop browser. No app to install." Show the parts table from section 1 or the BOM.
2. **Live view (1 min).** The simulator is running: point at the ECG strip at the clinical standard of 25 mm/s and 10 mm/mV, the heart-rate tile and the blinking heart. Switch the scenario to **Exercise** and then **Bradycardia**: heart rate follows within a few seconds.
3. **Real-world problems (1 min).** Switch to **Walking**: the baseline gets noisy and the motion panel shows activity. Turn the **0.5 Hz high-pass** off and on to show what the filter does. Switch to **Electrode lead-off**: the red banner appears. Switch to **Weak link**: gaps appear and the loss % rises.
4. **Recording (1 min).** Back to **Normal**. Type a subject ID, press **R**, press **M** to add a marker, wait 15 seconds, press **R** to stop. The session appears under Saved sessions.
5. **Review and export (1 min).** Open the demo `session_rest_walk.json` (link from the README). Step through with **10 s ▶**, point at the markers and the lead-off and gap sections on the overview, switch **Filtered / Raw**, press **Export CSV** and open it in Excel.
6. **Under the hood (30 s).** Show the GitHub repo: firmware that builds for 5 targets, unit tests, CI badge, and the same packet format in firmware, dashboard and Python tools. Next step: the Wokwi simulation and then the breadboard.

With hardware later: replace step 2 with **Connect patch** and a live trace from the electrodes.

## 9. Known limits and next steps

### Limits today

- **Not a medical device.** Heart rate and lead-off detection are for demonstration only.
- **Not tested on real hardware yet.** The firmware compiles for every build, but the breadboard is not wired, so BLE range, battery life and signal quality are not measured.
- **Wokwi cannot run the ADS1115 path.** The simulator uses the internal-ADC code path; a custom ADS1115 chip for Wokwi is a stretch goal.
- **Sessions live in one browser.** Export them to keep them; clearing browser data deletes them.
- **BLE and USB serial need Chrome or Edge** on desktop, on localhost or HTTPS.
- **Battery %** is a simple voltage estimate and charging state may read as unknown.

### Next steps

| Phase | Work |
|---|---|
| 2. Simulation | run both Wokwi builds, check lead-off, motion and ECG-source controls, capture packets and confirm 25 pkt/s with loss under 1 % |
| 3. Dashboard parity | turn a Wokwi capture into a session, check the dashboard and the Python tools agree on beats, heart rate and loss, add an automatic dashboard check |
| 4. Hardware bring-up | wire the breadboard, follow [BRINGUP.md](BRINGUP.md): I2C scan, lead-off pins, battery, BLE connection, packet loss, SD logging |
| 5. Polish | screenshots, formatting, make sure every README command works, update the changelog |
| 6. Final check | full review of the repository and a release |

After the proof of concept: an enclosure and a flexible patch PCB (v1).
