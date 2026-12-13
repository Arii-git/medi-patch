# Changelog

## Unreleased

- Docs: `docs/SETUP.md`, a step-by-step setup for a new Windows laptop
- CI: GitHub Actions moved to Node 24 versions; the headless dashboard check ignores problems loading the web font from the internet, so a slow font download no longer fails CI

## 1.1.0 (2026-12-13)

Wire format v1.1, backward compatible with v1 in both directions (see `docs/PACKET_FORMAT.md`).

- Firmware 1.1.0
  - Tilt angle from a complementary filter (accelerometer + gyro) in ECG byte 9; 127 = unknown
  - Fall detection on the patch (impact, then lying still), latched in ECG flag b5 until acknowledged or 60 s
  - Optional on-patch heart-rate detector (off by default), reported in the status packet; ECG flag b6
  - Task watchdog (5 s); last restart reason in the status packet and device info
  - Auto power-off after 5, 10 or 30 min with no host connected (default 10, or never); wake with the slide switch or reset
  - Firmware update over BLE or USB serial with per-chunk flow control, into the spare OTA app slot
  - Status packet grows to 24 bytes (patch HR, reset reason, settings, events, patch version); 16-byte status still accepted
  - New replies PONG (0x05) and OTA status (0x06), on a new BLE Aux characteristic; new control opcodes 0x09 to 0x0C and 0x10 to 0x13; identify now answers with a PONG
  - BLE MTU 247 requested, control writes up to 244 bytes
  - ADS1115 / ADS1015 detected at boot (ready-pulse count over 200 ms); 250 SPS on either chip, same 125 uV units
  - IMU range raised to ±8 g and ±500 °/s for fall impacts; `IMU_MOUNT_ROT180` build flag for a board fitted upside down
  - Power source in the status flags: b6 USB host attached, b7 no battery, b4 charging; battery voltage averaged over 8 s
  - Sampling driven by the ADC ready interrupt on D6
- Dashboard
  - New layout with dark and light themes
  - Raw / Clean filter (0.5-40 Hz band-pass + 50 Hz notch), breathing rate from chest motion, rhythm flags for review (not a diagnosis)
  - Fall alert with "I'm OK", posture alerts from the subject profile, heart rate trend shaded by posture
  - Subject profiles, recording to laptop / microSD / both, review with the overview strip and window box, one-page report with Save as PDF
  - BLE auto-reconnect with gap markers, Connection details (missing packets, ping delay, reconnects), last restart reason
  - Settings: auto-reconnect, heart rate on patch, auto power-off, battery calibration against a multimeter; Ping patch; Update firmware
- Tools: `mp_protocol.py` reads and writes v1.1 (tilt, new flags, 24-byte status, PONG, OTA status) and still reads v1; `decode_serial.py` prints the new fields and has `--ping`; demo data rebuilt as v1.1 (the serial capture now includes a fall and ping replies)
- Hardware: staged breadboard build guide (`docs/BUILD.md`) and a standalone bench test (`hardware/bench_test/`); battery through a DW01A protection board and slide switch; microSD and the perfboard stage deferred
- Docs: README rewritten with results and citation (`CITATION.cff`); packet format v1.1 with the OTA flow; user guide, architecture, bring-up, wiring and BOM updated for 1.1

## 0.1.0 (2026-12)

- Dashboard: live ECG strip, HR, lead-off, IMU posture, simulator, sessions, review, CSV/JSON export and import, `?session=` loader
- Wire format v1 for BLE, USB serial and SD logs, with host unit tests
- Firmware scaffold: ADS1115 / internal ADC / Wokwi builds, NimBLE GATT server, USB serial frames, SD logging, battery monitor
- Wokwi circuit with generated ECG, lead-off switches, MPU-6050 and microSD
- Demo data and Python tools (generator, serial decoder, SD log converter)
- CI and GitHub Pages deployment for the dashboard
