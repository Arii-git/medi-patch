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
7. [Firmware: build, flash, simulate, update](#7-firmware-build-flash-simulate-update)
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
| **MPU-6050** | accelerometer and gyroscope: posture, tilt, activity, breathing and falls |
| **microSD** | raw logs of everything the patch sends (deferred for now) |
| **400 mAh LiPo** | battery, charged through the XIAO's USB-C port |
| **Dashboard** | one HTML file that runs in Chrome or Edge: live ECG, heart rate, breathing, posture, alerts, recording, review, report and export |

How the data flows:

```
electrodes -> AD8232 -> ADS1115 -> XIAO ESP32C3 -> BLE or USB serial -> dashboard (browser)
MPU-6050 ---------------------------^         \-> microSD log -> tools/sd_to_csv.py -> dashboard
```

All three paths (BLE, USB serial, microSD) carry the same packet format (v1.1), so every tool reads every source. The format is in [PACKET_FORMAT.md](PACKET_FORMAT.md).

## 2. Status: what works today

| Area | State |
|---|---|
| Dashboard | done: live view with Raw/Clean filter, heart rate, breathing, posture and tilt, rhythm flags, fall and posture alerts, recording with subject profiles, sessions, review with overview strip, one-page report (PDF), CSV/JSON export and import, BLE (with auto-reconnect) and USB serial, settings, ping and firmware update |
| Packet format | v1.1, same in firmware (C++), dashboard (JavaScript) and tools (Python); still reads v1 |
| Firmware | 1.1.0: interrupt-driven sampling, tilt, fall detection, optional heart rate on the patch, watchdog, auto power-off, firmware update over BLE or USB |
| Unit tests | wire format and the tilt, fall and beat detectors (`pio test -e native`) |
| Firmware builds | all 5 ESP32 builds: `xiao`, `xiao_internal_adc`, `xiao_debug`, `wokwi`, `wokwi_text`. Platform and library versions are pinned in `firmware/platformio.ini` |
| Demo data and tools | done: generator, serial decoder, SD log converter, all tested |
| CI | runs the tests, the builds, the tool checks and the dashboard check on every push to `main` |
| Wokwi simulation | circuit and config ready |
| Real hardware | breadboard built and running ([BUILD.md](BUILD.md) stages 0 to 7). The perfboard (stage 8) and microSD (stage 5) are deferred |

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

| Browser | Simulator, review, report, import/export | BLE and USB serial, firmware update |
|---|---|---|
| Chrome, Edge (desktop) | yes | yes |
| Firefox, Safari | yes | no |

The page loads the IBM Plex fonts from Google Fonts when online and falls back to system fonts offline; everything else is inside the one file.

## 4. Dashboard tour

### Top bar

| Control | What it does |
|---|---|
| **Patch** | Web Bluetooth. Pick `MediPatch-XXXX` from the list. Streaming starts as soon as it connects |
| **USB** | Web Serial for a patch plugged in by USB-C. Pick its COM port. Same data as BLE |
| **Simulate** | plays a built-in simulated patch (scenarios below), no hardware needed |
| **Dark / Light** | switches the colour theme. The choice is remembered in this browser |

The status line under the title shows the source (live patch, USB or simulator).

### Status tiles

| Tile | Meaning |
|---|---|
| **Heart rate** | beats per minute from R-peak detection, the last RR interval and HRV. When **Heart rate on patch** is on (Settings) the patch's own value is shown too, so heart rate survives dropped packets |
| **Breathing** | breaths per minute from chest motion: the accelerometer is band-passed to 0.1-0.7 Hz along the chest axis and peaks are counted over 30 s. Needs the wearer fairly still |
| **Signal quality** | Good / Fair / Poor, and the LO+ / LO- lead-off pins |
| **Posture** | Upright, leaning (with direction and angle) or lying, plus Still / Moving. The angle is the tilt sent by the patch (firmware 1.1); with older firmware the dashboard works it out from the accelerometer |
| **Power** | battery %, On battery / USB / charging, and an estimate of the time left |

### Alerts

A banner across the top shows the most important alert, with a **Dismiss** button:

| Alert | When |
|---|---|
| **Fall** (red, highest priority) | the patch saw a hard impact followed by lying still. It runs on the patch, so it still works if the link drops for a moment. Press **I'm OK** to clear it on the patch as well; otherwise it clears itself after 60 s |
| **Electrode lead-off** | either lead-off pin is high: check the gel pads |
| **Posture** | the wearer leans past the profile's lean-alert angle for a while, with a hint to fix it |
| **Link drop** | the BLE link was lost; auto-reconnect is trying (see Settings) |

### ECG strip

| Control | What it does |
|---|---|
| **25 / 50 mm/s** | sweep speed (25 is the clinical standard) |
| **5 / 10 / 20 mm/mV** | vertical scale (10 is the clinical standard) |
| **Freeze** | stops the sweep so you can look at a beat; press again to resume |
| **Filter: Raw / Clean** | Raw is the signal as it arrives. Clean is a 0.5-40 Hz band-pass with a 50 Hz notch (real digital filters): removes baseline wander from breathing and movement, mains hum and muscle noise |

Hover the trace for the time and voltage at that point. Under the strip:

- **Rhythm flags**: *Regular rhythm*, or *Slow*, *Fast* (outside the subject profile's HR range) or *Irregular* (beat-to-beat intervals vary by more than 12 % on average). These are marked **review**: they point at a stretch worth a second look and are **not a diagnosis**.
- **Beats**: beats counted in this session.

### Heart rate and posture

A trend of heart rate over the session, shaded where the wearer was leaning or walking, with markers shown as ticks. Below it: min, average and max heart rate.

### Recording

1. Pick a **Subject** (from the profiles, below) and type a **Note** if you like.
2. Choose **Save to**: **Laptop** keeps the session in this browser (Review, Report, CSV, JSON) and downloads a CSV when you stop; **microSD** makes the patch log to its card; **Both** does both and falls back to the laptop when no card is in.
3. Press **Start recording**. The session ID is assigned at this moment and the timer runs.
4. Press **Mark** to label a moment, for example "start walking".
5. Press **Stop** to save. A BLE drop during a recording is kept as a gap marker, so the review shows exactly where data is missing.

Sessions are saved in this browser (IndexedDB). They stay after a reload but do not move to another browser or PC: export them to keep them.

### Subject profiles

**Profiles** (next to the subject list) opens the profile editor:

| Field | Used for |
|---|---|
| **Subject ID**, **Name**, **Age**, **Sex**, **Notes** | shown on recordings and on the report |
| **Lean alert above (°)** | the posture alert angle for this person |
| **HR range (bpm)** | the limits for the *Slow* and *Fast* rhythm flags |

**Save profile** stores it in this browser; **New profile** starts a blank one.

### Motion

Separate smoothed X, Y and Z lanes (last 10 s, fixed ±1.5 g scale) with live values, the tilt and its direction, Moving / Not moving and the activity level.

**Set upright**: stand (or sit) straight with the patch on and press it once. The posture angles are then measured from that position. It is saved in the browser; press it again after reflashing or moving the patch.

### Device

Fills in when a patch is connected: name, firmware version, board, ECG front end, ADC, IMU, uptime and **Last restart** (why the patch last started: power-on, watchdog, crash, brownout, software restart after an update, ...).

| Button | What it does |
|---|---|
| **Ping patch** | asks the patch to answer and shows the round trip in ms ("patch answered"). Replaces the old *Identify/Blink LED*: the XIAO has no user LED |
| **Update firmware** | installs a new firmware file over the air (see [Firmware update](#firmware-update-over-the-air)) |
| **Start / Stop stream**, **SD log** | start or stop ECG streaming, start or stop logging to the microSD card |

**Connection** explains the link:

| Item | Meaning |
|---|---|
| **received / missing** | packets received and packets missing. Every packet carries a number, so a jump in the numbers is an exact count of lost packets |
| **ms delay** | the round trip of the last ping |
| **Transport** | BLE, USB serial or simulator |
| **Last packet #** | the number of the newest packet |
| **Reconnects** | how many times auto-reconnect brought the link back |

**Settings**:

| Setting | What it does |
|---|---|
| **Auto-reconnect** | when the BLE link drops, retry for 2 minutes with growing pauses, and mark the gap in the recording |
| **Heart rate on patch** | the patch runs its own beat detector and sends the heart rate once a second. Off by default (saves a little battery). Stored on the patch |
| **Auto power-off when not connected** | Never, 5, 10 or 30 min (default 10). The patch switches itself off when no dashboard is connected for that long. Stored on the patch. How to wake it: [Firmware behaviours](#firmware-behaviours) |
| **Battery calibration** | makes the battery reading match a multimeter (below) |

**Battery calibration with a multimeter** (about a minute, optional; without it the reading is already within about 2-3 %):

1. Connect the patch and leave it running on battery (USB unplugged) for a minute.
2. Set the multimeter to DC volts and measure across the battery: red probe on BAT+, black on BAT- (or the XIAO's BAT pads).
3. Type the multimeter reading (for example `3.912` V) into **Battery calibration** and press **Save**.
4. The dashboard works out a correction factor (shown as `correction ×1.0xx`), saves it for this patch in this browser and applies it to every battery voltage and % it shows. The patch itself is not changed.

**Data format v1.1 (for firmware)**: a short copy of the packet layout, for whoever works on the firmware. You do not need it to use the dashboard.

### Saved sessions

A list of every recording in this browser (subject, start, length, heart rate, rhythm flags, where it was saved), with buttons per row:

| Button | What it does |
|---|---|
| **Review** | opens the session in the review panel |
| **Report** | opens the one-page report |
| **CSV** | downloads it as a spreadsheet (columns in [data/README.md](../data/README.md)) |
| **JSON** | downloads it as a session file that the dashboard can import again |
| **Delete** | removes it from this browser |

**Import file** at the top of the list loads a session file: one you exported, a demo from `data/samples/`, or one made by `tools/sd_to_csv.py --json` or `tools/decode_serial.py --json`.

### Review

| Control | What it does |
|---|---|
| Overview strip | the whole session across the full width, with a highlighted box for the 10 s window on show. Click anywhere to jump there, or drag the box to scrub. Markers and gaps (lost packets, link drops) are marked on the strip |
| **◀ 10 s / 10 s ▶** | steps through the recording in 10-second windows |
| Markers | click one to jump to it |
| **Filtered / Raw** | shows the ECG with or without the Clean filter |
| **Export CSV / Export JSON**, **Copy CSV** | download the session, or copy the CSV ready to paste into Excel |

### One-page report

**Report** opens a light, printable summary sheet: subject, age and sex, start and length, average heart rate and range, breathing rate, data missing, rhythm screening flags, a representative 10 s strip at 25 mm/s and 10 mm/mV, time spent in each posture, markers and notes.
**Save as PDF** opens the browser's print dialog with only the sheet; choose **Save as PDF** as the printer. The sheet says it is a screening record from a prototype device and not a diagnosis.

## 5. Demo sessions

The `data/samples/` folder has synthetic sessions (no real patient data). Three ways to open one:

- **Link**: add `?session=` to the dashboard address.
  - Local: `http://localhost:8000/dashboard/?session=../data/samples/session_rest_walk.json`
  - Online: `https://arii-git.github.io/medi-patch/dashboard/?session=../data/samples/session_rest_walk.json`
- **Import**: Saved sessions > **Import file** > pick the file.
- **README**: the three links at the top of the README open the online versions.

| File | Content |
|---|---|
| `session_rest_walk.json` | 60 s: rest, walking from 25 s, lead-off at 40 to 44 s, about 2 % packet loss, 2 markers. The best all-round demo |
| `session_rest.json` | 30 s seated rest, 68 bpm |
| `session_brady.json` | 30 s around 48 bpm |
| `session_exercise.json` | 30 s around 118 bpm |
| `session_rest_walk.csv` | the 60 s session as CSV, for Excel or pandas |
| `serial_capture.bin` | 20 s of raw USB serial bytes (format v1.1): heart rate on the patch, a fall at 12 s, ping replies, 3 dropped packets. For `decode_serial.py` |
| `sd_log_sample.bin` | 20 s microSD log, for `sd_to_csv.py` |

## 6. Python tools

Install once (Python 3.10 or newer):

```bash
pip install -r tools/requirements.txt
```

| Tool | What it does | Example |
|---|---|---|
| `gen_demo_data.py` | rebuilds every file in `data/samples/` (same output every run) | `python tools/gen_demo_data.py` |
| `decode_serial.py` | reads patch packets from a file, a COM port or the Wokwi simulator and prints device info, status (battery, patch heart rate, last restart, auto power-off), tilt and fall changes, ping and update replies, packet rate, sequence gaps, loss and a PASS/CHECK line. Reads v1 and v1.1 | `python tools/decode_serial.py data/samples/serial_capture.bin` |
| `sd_to_csv.py` | converts a microSD log to CSV, and optionally to a session JSON for the dashboard | `python tools/sd_to_csv.py data/samples/sd_log_sample.bin --json session.json` |
| `mp_protocol.py` | the shared packet encoder/decoder the other tools use (not run on its own) | |
| `dashboard_check.mjs` | opens every demo session in a headless browser, fails on console errors and checks that the dashboard's beats, HR and loss match the Python summary | `node tools/dashboard_check.mjs` |

More options:

```bash
# live from the patch on COM5 for 30 s, saving the raw bytes
python tools/decode_serial.py COM5 --seconds 30 --save capture.bin
# live, and measure the round trip with a ping
python tools/decode_serial.py COM5 --seconds 5 --ping
# live from the Wokwi simulator
python tools/decode_serial.py rfc2217://localhost:4000 --seconds 15
# print every ECG packet (with its tilt byte)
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

## 7. Firmware: build, flash, simulate, update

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
pio test -e native             # unit tests: wire format, tilt, fall and beat detectors
pio run -e xiao                # build only
pio run -e xiao -t upload      # build and flash over USB-C
pio device monitor             # serial output (use xiao_debug to read it as text)
```

If the upload cannot find the board: hold **BOOT** on the XIAO, tap **RESET**, release **BOOT**, then upload again.

Wiring and pins: [WIRING.md](WIRING.md). Building the breadboard: [BUILD.md](BUILD.md). First power-up checklist: [BRINGUP.md](BRINGUP.md).

### Firmware behaviours

| Behaviour | What it means for you |
|---|---|
| **Watchdog** | if the firmware ever hangs for more than 5 s, the patch restarts itself and carries on. The dashboard shows the reason under **Last restart** (for example *task watchdog*), so a hang does not go unnoticed |
| **Auto power-off** | with no dashboard connected (no BLE connection and no USB serial data) for the time set in Settings (default 10 min), the patch switches itself off to save the battery. It never does this while connected or while a firmware update runs. **To wake it: flip the slide switch off and on again, or press the reset button.** On USB power it can still switch off; unplugging and replugging also wakes it |
| **Tilt** | the patch combines the accelerometer and gyro (a complementary filter) into a steady tilt angle and sends it in every packet |
| **Fall detection** | always on. A hard impact (over 2.5 g) followed within 3 s by lying still (tilt over 60°, no movement for 2 s) sets the fall flag. It stays set until **I'm OK** is pressed in the dashboard or 60 s pass |
| **Heart rate on patch** | optional (Settings), off by default. When on, the patch finds beats itself and reports the heart rate once a second |
| **Settings memory** | auto power-off and heart rate on patch are stored on the patch and survive restarts |

### Firmware update over the air

New firmware can be installed from the dashboard, over BLE or USB, without PlatformIO:

1. Build the file: `pio run -e xiao`. The file is `firmware/.pio/build/xiao/firmware.bin` (use `xiao_internal_adc` for a patch without the ADS1115).
2. Connect the patch (**Patch** or **USB**). Keep the battery charged or USB plugged in.
3. Device > **Update firmware**, pick the `.bin` file. Streaming stops and a progress bar fills (about a minute over BLE, faster over USB). The dashboard sends the file in small pieces and waits for the patch to confirm each one.
4. At 100 % the patch checks the file and restarts into the new firmware. Reconnect; the Device panel shows the new version and **Last restart** *software*.

If anything goes wrong (link lost, wrong file), the patch keeps running the old firmware: just try again. Over USB you can always flash the normal way with `pio run -e xiao -t upload`.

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

About 6 minutes, no hardware needed. Open the online dashboard (or the local one) in Chrome or Edge before you start.

1. **The idea (30 s).** "Medi Patch is a low-cost chest patch that records a single-lead ECG and motion and streams it to any laptop browser. No app to install." Show the parts table from section 1 or the BOM.
2. **Live view (1 min).** Press **Simulate**: point at the ECG strip at the clinical standard of 25 mm/s and 10 mm/mV, the heart-rate, breathing and posture tiles. Switch **Dark / Light**.
3. **Real-world problems (1 min).** Switch the filter between **Raw** and **Clean** to show the baseline wander and mains hum disappear. Show the lead-off banner and the missing-packet count under **Connection**.
4. **Profiles and recording (1 min).** Open **Profiles**, show a subject with their HR range and lean angle. Pick the subject, press **Start recording**, press **Mark**, wait 15 seconds, press **Stop**. The session appears under Saved sessions.
5. **Review and report (1.5 min).** Open the demo `session_rest_walk.json` (link from the README). Drag the window box along the overview strip, point at the markers and the lead-off and gap sections, switch **Filtered / Raw**. Open **Report** and **Save as PDF**.
6. **Patch features (30 s).** Settings: heart rate on patch, auto power-off, battery calibration; **Ping patch**; **Update firmware**. Mention the watchdog and the fall alert with **I'm OK**.
7. **Under the hood (30 s).** Show the GitHub repo: firmware that builds for 5 targets, unit tests, CI badge, and the same packet format in firmware, dashboard and Python tools.

With hardware: replace step 2 with **Patch** and a live trace from the electrodes.

## 9. Known limits and next steps

### Limits today

- **Not a medical device.** Heart rate, breathing, rhythm flags, lead-off and fall detection are for demonstration and screening review only, never a diagnosis.
- **Real-hardware testing has started on the breadboard.** Battery life, BLE range and on-body signal quality are still being measured.
- **Breathing rate** needs the wearer fairly still; walking hides the chest motion.
- **Fall detection** is a simple impact-then-stillness rule. It can miss slow falls and can trigger on a hard drop of the patch itself.
- **microSD is deferred**: the slot does not seat a card yet. Use Save to **Laptop**.
- **Wokwi cannot run the ADS1115 path.** The simulator uses the internal-ADC code path.
- **Sessions and profiles live in one browser.** Export sessions to keep them; clearing browser data deletes them.
- **BLE, USB serial and firmware update need Chrome or Edge** on desktop, on localhost or HTTPS.

### Next steps

| Step | Work |
|---|---|
| 1 | finish the remaining Stage 7 checks in [BUILD.md](BUILD.md) and test the power states (battery, USB, charging, full) |
| 2 | gel-pad ECG check on the body: 2 minutes still, clear R-peaks, about 1 mV, low 50 Hz hum |
| 3 | record real demo sessions: rest, walking and a posture lean |
| 4 | try the firmware update over BLE and USB on the patch, and the auto power-off and wake-up |
| 5 | sort out microSD (another card or breakout) |
| later | perfboard build, enclosure and a flexible patch PCB |
