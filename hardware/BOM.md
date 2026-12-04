# Bill of materials (POC-A)

Target: under Rs 5,000 for the proof of concept, all on dev boards. Machine-readable copy: [`bom.csv`](bom.csv). Fill in `unit_cost_inr` from your receipts.

| # | Qty | Part | Role | Interface |
|---|---|---|---|---|
| 1 | 1 | Seeed Studio XIAO ESP32C3 | MCU, BLE 5, LiPo charger | USB-C |
| 2 | 1 | AD8232 ECG module | single-lead front end, gain 1100 | analog, LO+/LO- |
| 3 | 3 | Gel snap electrodes | RA, LA, RL | snap |
| 4 | 1 | ADS1115 16-bit ADC | primary ECG ADC, 250 SPS | I2C 0x48 |
| 5 | 1 | MPU-6050 | motion and posture | I2C 0x68 |
| 6 | 1 | Mini microSD module + card | raw packet logging | SPI |
| 7 | 1 | Witty Fox 3.7 V 400 mAh LiPo | battery | BAT pads |
| 8 | 2 | 220 kOhm resistors | battery divider | A0 |
| 9 | 1 | 400-point breadboard + jumpers | prototype | |

Power budget (rough): ESP32-C3 BLE streaming ~25-35 mA average, AD8232 ~0.2 mA, ADS1115 ~0.2 mA, MPU-6050 ~3.9 mA, SD idle ~1 mA and 30-100 mA bursts while writing. Expect roughly 8-10 hours on 400 mAh with SD off; measure on the bench.
