# Bill of materials (POC-A, firmware 1.1.0)

Target: under Rs 5,000 for the proof of concept, all on dev boards. Machine-readable copy: [`bom.csv`](bom.csv). Fill in `unit_cost_inr` from your receipts.

| # | Qty | Part | Role | Interface |
|---|---|---|---|---|
| 1 | 1 | Seeed Studio XIAO ESP32C3 | MCU, BLE 5, LiPo charger | USB-C |
| 2 | 1 | AD8232 ECG module | single-lead front end, gain 1100 | analog, LO+/LO- |
| 3 | 3 | Gel snap electrodes | RA, LA, RL | snap |
| 4 | 1 | ADS1115 16-bit ADC (the board bought carries an ADS1015 12-bit; both work, detected at boot) | primary ECG ADC, 250 SPS | I2C 0x48, ALERT/RDY to D6 |
| 5 | 1 | MPU-6050 (SmartElex 6-DoF breakout) | motion and posture | I2C 0x68 |
| 6 | 1 | 3.3 V microSD breakout (6-pin, no regulator) + card | raw packet logging (deferred: slot does not seat a card) | SPI |
| 7 | 1 | 3.7 V 400 mAh LiPo, 2-pin plug | battery | via protection board to BAT pads |
| 8 | 2 | 220 kOhm resistors | battery divider | A0 |
| 9 | 1 | 830-point breadboard + jumpers | bring-up | |
| 10 | 1 | Perfboard, female headers, hook-up wire | final build (deferred; the patch stays on the breadboard for now) | |
| 11 | 1 | SS-12D00 SPDT slide switch (2.5 mm pitch) | battery on/off | between P+ and BAT+ |
| 12 | 1 | 1S Li-ion protection board, DW01A + FS8205 type, 3 A | over-charge, over-discharge, short protection | B+/B- to cell, P+/P- to switch and BAT- |
| 13 | 1 | PH2.0 2-pin header (only if the battery plug is 2.0 mm JST-PH) | removable battery | |

Power budget (rough): ESP32-C3 BLE streaming ~25-35 mA average, AD8232 ~0.2 mA, ADS1115 ~0.2 mA, MPU-6050 ~3.9 mA, SD idle ~1 mA and 30-100 mA bursts while writing. Expect roughly 8-10 hours on 400 mAh with SD off (estimate, not yet measured). Auto power-off (default 10 min with no host) stops the drain when the patch is left on.

Full buy list with sources and prices: [docs/BUILD.md](../docs/BUILD.md) section 2.
