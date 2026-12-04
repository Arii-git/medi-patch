# Architecture

```
 electrodes -> AD8232 (gain 1100) --+--> ADS1115 A0 --I2C--+
                LO+/LO- ------------|---------------------+|
                                    +--> D1 (internal ADC) ||
 MPU-6050 --------------------------------------I2C-------+|
                                                          v
                         XIAO ESP32C3 firmware (FreeRTOS)
   sample task (prio high)  : 250 Hz tick / ADS RDY IRQ -> 10 samples + 1 IMU read -> packet
   packet queue (50 = 2 s)  : drop-oldest on overflow, flag b3, count dropped samples
   link task                : BLE notify (NimBLE) + USB serial frame, status 1 Hz, control in
   SD writer task (low)     : 16 KB stream buffer -> 4 KB block writes, flush every 2 s
                                                          |
              BLE GATT (service 4d454449-...-0001)        |  USB CDC frames A5 5A
                                                          v
                 dashboard/index.html (Chrome/Edge, Web Bluetooth / Web Serial)
   filters 0.5-40 Hz + 50 Hz notch, R-peak HR, lead-off, IMU posture, sessions in IndexedDB,
   review, CSV/JSON export, built-in simulator
```

## Design choices

- **One wire format** for BLE, serial and SD logs, so every tool reads every source.
- **Sampling never waits on radio or storage.** The sample task only talks to I2C and queues; BLE and SD run in their own tasks.
- **Sequence numbers keep counting while disconnected**, so hosts can mark gaps instead of stretching time.
- **Same units for both ADCs** (125 uV counts), so the dashboard does not care which ADC is fitted.
- **Simulation first.** The Wokwi build and the dashboard simulator share the same synthetic ECG shape, so the whole data path can be tested without hardware.

## Repository map

| Path | What |
|---|---|
| `firmware/` | PlatformIO project, Wokwi diagram, host unit tests |
| `firmware/lib/protocol/` | portable packet encoder/decoder and synthetic ECG |
| `dashboard/` | single-file web dashboard |
| `tools/` | Python: demo data generator, serial decoder, SD log converter |
| `data/samples/` | demo sessions (JSON/CSV), serial capture, SD log |
| `hardware/` | BOM and pin map (CSV + Markdown) |
| `docs/` | wiring, packet format, Wokwi, bring-up |
