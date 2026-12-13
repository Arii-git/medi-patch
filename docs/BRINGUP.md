# Bring-up checklist (firmware 1.1.0)

Building the breadboard from scratch? Follow [BUILD.md](BUILD.md) first. Work top to bottom and tick each line before moving on. On Windows, `pio` may not be on PATH: use `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"`.

## Bench, no electrodes

- [ ] `pio test -e native` passes (`test_packet` 11/11, `test_detectors` 21/21)
- [ ] `pio run -e xiao_debug -t upload`, then `pio device monitor -b 921600`: banner shows `Medi Patch fw 1.1.0`, a reset reason, and `ECG ADC running: ADS1115` or `ADS1015`
- [ ] I2C scan shows `0x48` (ADS1x15) and `0x68` (MPU-6050)
- [ ] LO+ and LO- read HIGH with no electrodes attached
- [ ] Flash the normal build over USB: `pio run -e xiao -t upload` (the first 1.1.0 flash must be over USB)

## Dashboard

- [ ] `python -m http.server 8000` from the repo root, open http://localhost:8000/dashboard/ in Chrome or Edge (not Brave), hard-refresh once (Ctrl+Shift+R)
- [ ] **USB** connects; Device shows fw 1.1.0, the detected ADC and 250 Hz
- [ ] **Patch** (BLE) finds `MediPatch-XXXX`
- [ ] With electrodes off the lead-off alert shows; with electrodes on it clears
- [ ] ECG at 25 mm/s and 10 mm/mV, heart rate settles within about 10 s; Raw/Clean removes drift and 50 Hz hum
- [ ] Stand straight and press **Set upright**; upright reads Y about +1000 mg; leaning past 25° gives a posture alert naming the direction
- [ ] **Ping patch** shows a round-trip time
- [ ] **Settings > HR on patch** on: on-patch HR appears next to the dashboard HR
- [ ] Walk out of range and back: "Link lost", then "Reconnected", missing packets counted in Connection
- [ ] Fall test (hold the patch, one sharp tap, then flat and still for 3 s): red fall alert; **I'm OK** clears it on the patch

## Recording and update

- [ ] Pick or create a profile, record 60 s with a marker, open **Review**, drag the window box, export CSV and JSON
- [ ] **Report > Save as PDF** prints one page
- [ ] Rebuild (`pio run -e xiao`), then **Update firmware** with `firmware/.pio/build/xiao/firmware.bin`: progress completes, the patch restarts and reconnects

## Battery and power

- [ ] Battery tile reads "On USB charging" with USB in and "On battery" with USB out; the voltage is within 50 mV of a multimeter on BAT+ (calibrate in Settings if not)
- [ ] Run from the LiPo for 30 min: battery % falls smoothly; low-battery warning at 15 %
- [ ] Auto power-off set to 5 min: with no host, the patch turns off after 5 min; slide switch off/on or RESET wakes it. Set it back to 10 min

## Deferred

- [ ] microSD logging (the slot does not seat a card yet): when fixed, log 60 s and convert with `python tools/sd_to_csv.py MP_x_y.bin --json s.json`
