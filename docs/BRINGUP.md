# Bring-up checklist

Work top to bottom. Tick each line before moving on.

## Bench, no electrodes

- [ ] `pio run -e xiao_debug -t upload`, open the serial monitor: banner shows fw version and `ADC ADS1115`
- [ ] I2C scan shows `0x48` (ADS1115) and `0x68` (MPU-6050)
- [ ] Battery reading is within 50 mV of a multimeter on BAT+
- [ ] LO+ and LO- read HIGH with no electrodes attached
- [ ] Flash the normal build: `pio run -e xiao -t upload`

## Dashboard

- [ ] `cd dashboard && python -m http.server 8000`, open http://localhost:8000 in Chrome or Edge
- [ ] **Connect patch** finds `MediPatch-XXXX`; device card shows fw, ADC and sample rate
- [ ] With electrodes off, the lead-off banner shows; with electrodes on, it clears
- [ ] ECG trace visible at 25 mm/s, 10 mm/mV, heart rate settles within 10 s
- [ ] IMU panel changes when you tilt the board; posture reads Upright when standing
- [ ] Packet loss under 1 % over 2 minutes at 1 m
- [ ] Walk out of range and back: dashboard reconnects without a reboot, gap shows as missing data
- [ ] USB fallback: disconnect BLE, **USB serial** connects and streams the same data

## Logging

- [ ] SD log on, record 60 s, SD log off
- [ ] `python tools/sd_to_csv.py MP_x_y.bin --json s.json` converts it; import `s.json` in the dashboard
- [ ] Record a session in the dashboard and export CSV and JSON

## Battery

- [ ] Unplug USB, run from the LiPo for 30 min, battery % drops smoothly
- [ ] Low-battery warning appears at 15 %
