# Simulating the patch in Wokwi

Wokwi has no AD8232, no ADS1115 and no Bluetooth, so the `wokwi` build swaps them for parts it does have:

| Real part | In the simulator |
|---|---|
| AD8232 output | potentiometer on D1, or a generated PQRST ECG (72 bpm, baseline wander, 50 Hz pickup) |
| AD8232 LO+ / LO- | slide switches on D2 / D3 (right = lead off) |
| ADS1115 | not used; the internal-ADC path runs, same 125 uV count units |
| ECG source | slide switch on D6: right = generated ECG, left = potentiometer |
| MPU-6050 | `wokwi-mpu6050` on D4/D5 (click it to move the accel/gyro sliders) |
| Battery divider | potentiometer on D0 |
| microSD | `wokwi-microsd-card` on D7-D10 |
| BLE | off; data goes out over USB serial frames instead |

Files: `firmware/diagram.json` (circuit) and `firmware/wokwi.toml` (points at the PlatformIO build).

## Run it

1. Open the `firmware/` folder in VS Code (or the repo root and use **F1 > Wokwi: Select Config File** to pick `firmware/wokwi.toml`).
2. Build: `pio run -e wokwi` (binary frames) or `pio run -e wokwi_text` (one readable line per second). If you use `wokwi_text`, switch the two paths in `wokwi.toml`.
3. **F1 > Wokwi: Start Simulator**. The first run asks for a free Wokwi licence key.

## What to expect

`wokwi_text` prints something like:

```
Medi Patch fw 0.1.0 | ADC internal | MediPatch-0110
I2C scan: 0x68
t=5s seq=125 fs=250 lo=00 ecg=13342 (1667.8 mV) acc=0,0,1000 mg bat=3972mV 66% drop=0 src=generated
```

- Flip LO+ or LO-: `lo=` changes and the ECG flags set bits 0/1.
- Move the MPU-6050 sliders: `acc=` follows.
- Flip the source switch and turn the ECG potentiometer: `ecg=` follows the knob.

The `wokwi` build streams binary frames. Decode them live through the RFC2217 port set in `wokwi.toml`:

```
python tools/decode_serial.py rfc2217://localhost:4000 --seconds 15
```

Expected: 25 ECG packets per second, one status packet per second, no sequence gaps, `PASS: packet loss < 1 %`.

## Stretch goal

A Wokwi custom chip (`chips/ads1115.chip.c` + `ads1115.chip.json`) that emulates ADS1115 continuous conversion would let the real `xiao` ADC code path run in simulation too.
