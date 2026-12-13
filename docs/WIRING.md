# Wiring (POC-A, 400-point breadboard)

All modules run from the XIAO 3V3 pin. Valid for firmware 1.1.0; `pins.h` did not change from 0.1. Pin numbers match `firmware/include/pins.h`. Step-by-step build: [BUILD.md](BUILD.md).

## Pin map

| Signal | XIAO pin | GPIO | Notes |
|---|---|---|---|
| I2C SDA (ADS1x15, MPU-6050) | D4 | 6 | 400 kHz, shared bus |
| I2C SCL | D5 | 7 | |
| ADS1x15 ALERT/RDY | D6 | 21 | conversion ready, falling edge; drives sampling and the ADS1115/ADS1015 check at boot |
| AD8232 LO+ | D2 | 4 | HIGH = lead off |
| AD8232 LO- | D3 | 5 | HIGH = lead off |
| AD8232 OUTPUT | ADS1x15 A0 | | also to D1 (GPIO3) for the internal-ADC build |
| Battery sense | D0 / A0 | 2 | 2 x 220 kOhm divider BAT+ to GND, midpoint to A0, reading x 2 |
| SD CS | D7 | 20 | microSD deferred: the slot does not seat a card yet; wiring kept for later |
| SD SCK / MISO / MOSI | D8 / D9 / D10 | 8 / 9 / 10 | GPIO8/9 are strapping pins: keep the module pull-ups, do not pull low at boot |
| AD8232 SDN | 3V3 | | always on |
| ADS1x15 ADDR | GND | | I2C address 0x48. Boards sold as ADS1115 may carry an ADS1015 (this build does); the firmware detects it |
| MPU-6050 AD0 | open | | SmartElex board default, I2C address 0x68 (do not close the AD0 jumper) |
| Power | 3V3 / GND | | all modules on 3V3; use the 3.3 V microSD breakout (no regulator), not a 5 V module |

## Power path

```
 LiPo 3.7 V 400 mAh
   + ---- B+ [protection board DW01A + FS8205] P+ ---- SS-12D00 switch ---- node B ---- XIAO BAT+
   - ---- B-                                   P- ----------------------------------- XIAO BAT- (GND)
 node B --[220k R1]--+--[220k R2]-- GND
                     +--> D0/A0 (battery sense, reading x 2)
```

- The XIAO's onboard charger (about 380 mA) charges the cell from USB-C through the protection board. Leave the switch ON while charging.
- The firmware reports the source in the status flags: USB host attached (b6), charging (b4), no battery (b7: BAT+ swings by more than 150 mV, or reads above 4.3 V on USB, as when the switch is off).
- Battery voltage is averaged over 8 s and can be calibrated against a multimeter in the dashboard (Settings).

## Breadboard layout

```
                 +--------------------- 3V3 rail (red) ---------------------+
                 |  +------------------ GND rail (blue) ---------------+    |
                 |  |                                                 |    |
   [AD8232]      |  |        [XIAO ESP32C3]  USB-C up                 |    |
   3.3V ---------+  |        D0/A0 <-- battery divider midpoint       |    |
   GND  ------------+        D1    <-- AD8232 OUT (internal ADC)      |    |
   OUTPUT --+-----------------> D1                                    |    |
            +-----------------> ADS1x15 A0                            |    |
   LO+  ----------------------> D2                                    |    |
   LO-  ----------------------> D3                                    |    |
   SDN  ---> 3V3               D4 (SDA) <--> ADS1x15 SDA, MPU SDA     |    |
                               D5 (SCL) <--> ADS1x15 SCL, MPU SCL     |    |
   [ADS1x15] VDD 3V3, GND      D6       <--  ADS1x15 ALRT             |    |
             ADDR -> GND       D7 (CS)  -->  SD CS                    |    |
   [MPU-6050] VCC 3V3, GND     D8 (SCK) -->  SD SCK                   |    |
             AD0 open (0x68)   D9 (MISO)<--  SD MISO                  |    |
   [microSD] VCC, GND          D10(MOSI)-->  SD MOSI                  |    |
                               3V3 ----------------------------------------+
                               GND -----------------------------------+

   switched BAT+ (node B) --[220k]--+--[220k]-- GND   (midpoint -> D0/A0)
```

Keep the AD8232 output and electrode leads short and away from the SPI lines. Twist the electrode cable if you can.

## Electrode placement (Lead I)

| Electrode | AD8232 pin | Position |
|---|---|---|
| RA (red) | RA | right upper chest, below the collarbone |
| LA (yellow) | LA | left upper chest, below the collarbone |
| RL (green) | RL | reference, lower right ribcage or abdomen |

Clean the skin, use fresh gel snap patches, and keep still for the first readings. Run from the LiPo (USB unplugged from mains) when you want the cleanest trace.

Safety: this is a proof of concept, not a medical device. Never connect electrodes to a person while the circuit is powered from a mains-connected computer without USB isolation.
