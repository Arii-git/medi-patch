# Wiring (POC-A, 400-point breadboard)

All modules run from the XIAO 3V3 pin. Pin numbers match `firmware/include/pins.h`.

## Pin map

| Signal | XIAO pin | GPIO | Notes |
|---|---|---|---|
| I2C SDA (ADS1115, MPU-6050) | D4 | 6 | 400 kHz, shared bus |
| I2C SCL | D5 | 7 | |
| ADS1115 ALERT/RDY | D6 | 21 | conversion ready, falling edge |
| AD8232 LO+ | D2 | 4 | HIGH = lead off |
| AD8232 LO- | D3 | 5 | HIGH = lead off |
| AD8232 OUTPUT | ADS1115 A0 | | also to D1 (GPIO3) for the internal-ADC build |
| Battery sense | D0 / A0 | 2 | 2 x 220 kOhm divider BAT+ to GND, midpoint to A0, reading x 2 |
| SD CS | D7 | 20 | |
| SD SCK / MISO / MOSI | D8 / D9 / D10 | 8 / 9 / 10 | GPIO8/9 are strapping pins: keep the module pull-ups, do not pull low at boot |
| AD8232 SDN | 3V3 | | always on |
| ADS1115 ADDR | GND | | I2C address 0x48 |
| MPU-6050 AD0 | GND | | I2C address 0x68 |
| Power | 3V3 / GND | | if the SD module has a 5 V regulator and level shifter, feed it from 5V (USB) or use a 3.3 V module |

LiPo: Witty Fox 3.7 V 400 mAh to the BAT+ / BAT- pads under the XIAO (onboard charger, charges from USB-C).

## Breadboard layout

```
                 +--------------------- 3V3 rail (red) ---------------------+
                 |  +------------------ GND rail (blue) ---------------+    |
                 |  |                                                 |    |
   [AD8232]      |  |        [XIAO ESP32C3]  USB-C up                 |    |
   3.3V ---------+  |        D0/A0 <-- battery divider midpoint       |    |
   GND  ------------+        D1    <-- AD8232 OUT (internal ADC)      |    |
   OUTPUT --+-----------------> D1                                    |    |
            +-----------------> ADS1115 A0                            |    |
   LO+  ----------------------> D2                                    |    |
   LO-  ----------------------> D3                                    |    |
   SDN  ---> 3V3               D4 (SDA) <--> ADS1115 SDA, MPU SDA     |    |
                               D5 (SCL) <--> ADS1115 SCL, MPU SCL     |    |
   [ADS1115] VDD 3V3, GND      D6       <--  ADS1115 ALRT             |    |
             ADDR -> GND       D7 (CS)  -->  SD CS                    |    |
   [MPU-6050] VCC 3V3, GND     D8 (SCK) -->  SD SCK                   |    |
             AD0 -> GND        D9 (MISO)<--  SD MISO                  |    |
   [microSD] VCC, GND          D10(MOSI)-->  SD MOSI                  |    |
                               3V3 ----------------------------------------+
                               GND -----------------------------------+

   BAT+ pad --[220k]--+--[220k]-- GND          (midpoint -> D0/A0)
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
