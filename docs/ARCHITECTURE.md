# Architecture (firmware 1.1.0, wire format v1.1)

## Data path

```mermaid
flowchart LR
    E["Electrodes RA, LA, RL"] --> A["AD8232<br/>gain 1100"]
    A -->|"OUT"| ADC["ADS1115 / ADS1015 A0<br/>250 SPS"]
    A -->|"OUT (internal-ADC build)"| D1["XIAO D1"]
    A -->|"LO+ / LO-"| LO["XIAO D2 / D3"]
    ADC -->|"I2C 0x48, RDY on D6"| FW["XIAO ESP32-C3 firmware"]
    IMU["MPU-6050 ±8 g, ±500 °/s"] -->|"I2C 0x68"| FW
    D1 --> FW
    LO --> FW
    FW -->|"BLE GATT 4d454449-...-0001"| DB["dashboard/index.html"]
    FW -->|"USB CDC, A5 5A frames, 921600 baud"| DB
    FW -->|"USB CDC"| PY["tools/*.py"]
```

## Firmware tasks

```
 ADS1x15 ALERT/RDY (D6) ISR, 250 Hz
        |
 sample task (high priority)
   10 ECG samples + 1 IMU read per packet (25 packets/s)
   lead-off from LO+/LO-, tilt filter, fall detector, beat detector (if enabled)
   seq number keeps counting while no host is connected
        |
 packet queue: 50 packets (2 s), drop oldest on overflow, flag b3, dropped count in status
        |
 link task
   BLE notify on ECG / Status / Aux characteristics (NimBLE, MTU 247)
   USB serial frames with the same packets
   status packet every 1 s: battery, flags, patch HR, reset reason, settings, events
   control writes: start/stop, info, ping, fall acknowledge, HR on patch, auto power-off, OTA
        |
 OTA writer: chunks into the spare app slot, per-chunk OTA status reply, restart on done
 task watchdog: 5 s; last restart reason reported in status and device info
 auto power-off: deep sleep after 5/10/30 min with no BLE link, no serial frame in 60 s and no OTA
 SD writer (low priority, built but deferred on this hardware)
```

## Detectors (firmware/lib/detectors)

| Detector | Input | Output |
|---|---|---|
| Tilt | accelerometer + gyro, complementary filter | angle from the upright axis in ECG byte 9 (127 = unknown) |
| Fall | impact above 2.5 g, then still (0.8 to 1.2 g, gyro under 30 °/s) for 2 s within 3 s, while lying (tilt over 60°) | flag b5, latched until "I'm OK" (control) or 60 s |
| Beats | ECG samples: light Pan-Tompkins (50 Hz moving average, derivative, square, 150 ms integration, adaptive threshold, 250 ms refractory), integer maths | heart rate in the status packet when enabled, flag b6 |

All three are plain C++ with no Arduino dependency, so `pio test -e native` runs them on the PC (21 tests). The wire format has its own 11 tests.

## Design choices

- **One wire format** for BLE, serial and SD logs, so every tool reads every source. v1.1 stays readable by v1 hosts and still reads v1 patches.
- **Sampling never waits on the radio or storage.** The sample task only talks to I2C and the queue.
- **Sequence numbers and timestamps keep counting while disconnected**, so hosts mark gaps instead of stretching time.
- **Same units for every ADC** (125 µV counts): ADS1115, ADS1015 (12-bit values scaled up) and the internal ADC all look the same to the dashboard. The ADS1x15 type is detected at boot by counting ready pulses for 200 ms.
- **The patch does the safety-relevant work** (fall, tilt, optional HR), so alerts still reach the host after a link drop; the dashboard does the heavy filtering and review.
- **IMU mounting is a build flag** (`IMU_MOUNT_ROT180` in `config.h`), so every host sees +Y towards the head whatever way the board is fitted.
- **Simulation first.** The Wokwi build and the dashboard simulator share the same synthetic ECG, so the whole data path can be tested without hardware.

## Repository map

| Path | What |
|---|---|
| `firmware/` | PlatformIO project, Wokwi diagram, host unit tests |
| `firmware/lib/protocol/` | portable packet encoder/decoder (wire format v1.1) and synthetic ECG |
| `firmware/lib/detectors/` | portable tilt filter, fall detector and beat detector |
| `firmware/src/` | ADC, IMU, battery, BLE, serial, OTA, settings, SD, device info, main |
| `dashboard/` | single-file web dashboard |
| `tools/` | Python protocol library, demo data generator, serial decoder, SD log converter, headless dashboard check |
| `data/samples/` | synthetic demo sessions (JSON/CSV), serial capture, SD log |
| `hardware/` | BOM, pin map, standalone bench test |
| `docs/` | user guide, build, bring-up, wiring, packet format, Wokwi |
