# Build guide (POC-A): parts to finished patch

One night, start to finish. Breadboard first, one module at a time, with a check after every stage.
The perfboard build (Stage 8) is **deferred, not needed now**: the patch stays on the breadboard for the current tests. microSD (Stage 5) is also deferred.

Pins come from `firmware/include/pins.h`, `hardware/pinmap.csv` and `docs/WIRING.md`, and match the Seeed XIAO ESP32C3 wiki pin table. If this file and `pins.h` ever disagree, `pins.h` wins.

Always wire by the **printed label** on the module.

---

## 1. Parts check

| Part | Use it? | Notes |
|---|---|---|
| Seeed Studio XIAO ESP32C3 (SKU 113991054) | **Yes** | Onboard LiPo charger on the BAT pads. Needs its U.FL antenna clipped on for BLE. |
| SparkFun-style AD8232 (pins GND, 3.3v, OUTPUT, LO-, LO+, SDN; jack; RA/LA/RL pads) + 3-lead snap cable + gel electrodes | **Yes** | |
| "ADS1115" module (VDD, GND, SCL, SDA, ADDR, ALRT, A0 to A3) | **Yes** | Has 10 kOhm pull-ups on SCL, SDA, ADDR and ALRT. ADDR to GND gives 0x48. The board on this build turned out to carry an **ADS1015** (12-bit, 2 mV steps). Bench test and firmware detect which chip it is and set 250 SPS for either. |
| SmartElex MPU-6050 6-DoF (VIN, 3Vo, GND, SCL, SDA, INT; 2 Qwiic ports) | **Yes** | Back says "Default I2C Addr 0x68". **Leave the AD0 jumper as it came** (open). Closing it changes the address to 0x69. |
| 6-pin microSD breakout (3V3, CS, MOSI, CLK, MISO, GND) | **Yes** | 3.3 V module, no regulator. Correct for the XIAO and for running on the LiPo. |
| 3.7 V 400 mAh LiPo, 2-pin white JST plug | **Yes** | Polarity and connector size checked in Stage 6. |
| Spare: microSD module with AMS1117 regulator (VCC, GND, MISO, MOSI, SCK, CS) | **No** | Needs 5 V on VCC. The XIAO only has 5 V when USB is plugged in. |
| Spare: GY-521 MPU-6050 (VCC, GND, SCL, SDA, XDA, XCL, AD0, INT) | **Backup only** | Works at 3.3 V on VCC, address 0x68 with AD0 open. Use it only if the SmartElex board fails. |

**Charging module: not needed.** The XIAO ESP32C3 charges the LiPo on its BAT pads from USB-C (380 mA fast, 40 mA trickle, per the Seeed wiki). Do **not** add a TP4056 or any other charger: two chargers on one cell fight each other.

**Battery protection: add one (Rs 37).** The cell is labelled "Lithium ion battery 3.7V 400mAh" with no mention of a protection circuit (PCM), and this device sits on a body. A small DW01A + FS8205 protection board goes between the cell and everything else. It cuts the cell off on a short circuit or over-current (3 A), on over-charge (4.25 V) and on over-discharge (about 2.5 V). The XIAO charger still does the charging; the protection board only guards. It is not a second charger, so it does not fight the XIAO.

How it sits in the circuit:

```
cell +  -> protection B+          protection P+ -> switch -> XIAO BAT +
cell -  -> protection B-          protection P- -> XIAO BAT -  (= GND)
```

Nothing except the cell touches B-. Everything that was "battery -" now goes to P-. Wiring is in Stage 6.

Even with protection: never short the cell, switch off at the dashboard's 15 % warning, and stay nearby while it charges. 380 mA is about 1C for 400 mAh: fine, but stop if the cell gets warm.

---

## 2. Buy list (final)

All robu.in, price and stock checked on 12 Dec 2026. Prices change; stock can run out.

**Must buy**

| # | Item | Qty | Price | Link |
|---|---|---|---|---|
| 1 | 3.7 V Li-ion/LiPo protection board, DW01A type, 3 A (B+ B- P+ P-) | 1 (buy 2) | Rs 37 each | https://robu.in/product/3-7v-lithium-battery-protection-board-for-polymer-18650-bonding-pad-can-spot-weld-3a-overcurrent-value/ |
| 2 | Slide switch SS-12D00, SPDT, 3 pins at 2.5 mm, 0.5 A | 1 (buy 3) | Rs 1.61 each | https://robu.in/product/1-month-warranty-255/ |
| 3 | 220 kOhm 1 % metal film resistor (Multicomp MF25) | 2 (buy 4) | Rs 2.99 each | https://robu.in/product/mf25-220k-multicomp-pro-through-hole-resistor-220-kohm-mf25-series-250-mw-%c2%b1-1-axial-leaded-250-v/ |
| 4 | MB102 830-point breadboard | 1 | Rs 69 | https://robu.in/product/mb102-830-points-solderless-prototype-pcb-breadboard-high-quality/ |
| 5 | 65 pcs flexible breadboard jumpers (male-male) | 1 pack | Rs 89 | https://robu.in/product/65pcs-flexible-breadboard-jumper/ |
| 6 | Male header strip 1x40, 2.54 mm (pack of 3) | 1 pack | Rs 14 | https://robu.in/product/2-54mm-1x40-pin-male-single-row-straight-long-header-strip-pack-of-3/ |
| 7 | Female header strip 1x20, 2.54 mm | 4 | Rs 12 each | https://robu.in/product/2-54mm-1x20-pin-female-single-row-straight-header-strip-pack-of-5/ |
| 8 | Perfboard 7 x 9 cm, single-sided, 2.54 mm | 1 (buy 2) | Rs 42 each | https://robu.in/product/7-x-9-cm-universal-pcb-prototype-board-single-sided-2-54mm-hole-pitch/ |
| 9 | Battery connector, only if your plug is 2.0 mm (JST-PH): PH2.0 2-pin through-hole header | 2 (buy 5) | Rs 0.73 each | https://robu.in/product/wafer-ph2-0-2pzz-xunpu-1x2p-ph-2p-tin-2-25%e2%84%8385%e2%84%83-2a-1-2mm-brass-direct-insert-pluginp2mm-wire-to-board-connector-rohs/ |

Item 7: the listing says SMD in one line; the photo shows normal through-hole strips. Check before you order, or use the 120-piece female header kit (Rs 619, https://robu.in/product/120pcs-single-row-female-pin-socket-connector-kit/).

**Buy only if you do not have one**

| # | Item | Price | Link |
|---|---|---|---|
| 10 | Multimeter with continuity beep: Haoyue MAS830L, in stock (the Rs 199 DT830D is out of stock) | Rs 420 | https://robu.in/product/haoyue-mas830l-digital-handheld-multimeter-600-vac-dc/ |
| 11 | 9-in-1 60 W soldering kit (iron, stand, solder, flux, paste, pump, tweezers, sponge), in stock | Rs 1,659 | https://robu.in/product/9-in-1-60w-soldering-handy-kit/ |
| 12 | 26 AWG silicone wire kit, 5 colours x 10 m, with stripper and heat shrink | Rs 759 | https://robu.in/product/pro-range-26awg-silicone-wire-kit-5colors-x-10m50m/ |
| 13 | Heat-shrink kit, 168 pcs, 1.5 to 10 mm (stock not shown on the page; skip if you buy item 12) | Rs 359 | https://robu.in/product/colorful-heat-shrink-tubing-hst-insulation-assorted-kit-90-mm-length-168pcs/ |
| 14 | microSD card, 32 GB or smaller, FAT32 | local shop | |

Not needed: a charging module (the XIAO charges), the 3-pin JST-XH cable (wrong pin count), an extra antenna (one came in the XIAO box).

**Battery plug: measure before you buy item 9.** Put a ruler or calipers across the plug's two pins, centre to centre. 2.0 mm = JST-PH: buy item 9. 2.5 mm = JST-XH: robu's 2-pin XH cable is out of stock, so use Stage 6a option A (no connector). If you cannot tell, also use option A.

---|---|---|
| 220 kOhm 1 % resistor | 2 (buy 5) | battery voltage divider to D0 |
| 830-point breadboard | 1 | bring-up |
| Male-male jumper wires | 40 | breadboard |
| Male header strip, 2.54 mm, 40-pin | 2 | XIAO (2 x 7) and any module without enough pins |
| Female header strip, 2.54 mm, 40-pin | 2 | perfboard sockets, so every module can be unplugged |
| Perfboard (dot type), about 7 x 9 cm | 1 | final build |
| Hook-up wire, 24 to 26 AWG, red, black and 2 other colours | 1 m each | perfboard wiring |
| 2-pin JST socket with wires, matching the battery plug | 2 | so the battery plug is never cut. Measure the pin spacing: 2.0 mm = JST-PH, 2.5 mm = JST-XH |
| SPDT slide switch, 2.54 mm pins | 1 | battery on/off |
| Heat-shrink tube, 2 to 3 mm | 1 pack | battery and pad joints |
| Soldering iron with fine tip, 0.8 mm rosin-core solder, flux pen, brass tip cleaner | 1 set | |
| Digital multimeter with continuity beep | 1 | every check below |
| microSD card, 32 GB or smaller, formatted FAT32 | 1 | logging |
| 2.4 GHz U.FL antenna | 1 | only if none came in the XIAO box |
| Isopropyl alcohol wipes, spare gel electrodes | | skin prep |

---

## 3. Safety rules

**LiPo**
- BAT+ and BAT- must never touch. Solder one lead at a time and insulate it before the next.
- Measure polarity with the multimeter. Do not trust wire colours or the connector.
- A swollen, dented or hot cell goes in a battery recycling bin, not back on the bench.

**Electrodes on a person**
- Only when the board runs from the LiPo with USB unplugged, or when the laptop runs on its own battery with its charger unplugged and nothing else plugged into the laptop (monitor, dock). Never from a desktop PC.
- Not on broken skin, and not on anyone with a pacemaker or other implanted device.
- Proof of concept only. Not for diagnosis.

---

## 4. Pin map (final, locked)

| Signal | Module pin | XIAO pin | GPIO |
|---|---|---|---|
| I2C SDA | ADS1115 SDA, MPU-6050 SDA | D4 | 6 |
| I2C SCL | ADS1115 SCL, MPU-6050 SCL | D5 | 7 |
| ADS1115 ready | ADS1115 ALRT | D6 | 21 |
| Lead-off + | AD8232 LO+ | D2 | 4 |
| Lead-off - | AD8232 LO- | D3 | 5 |
| ECG analog | AD8232 OUTPUT | ADS1115 A0, and D1 | 3 |
| Battery sense | 220k / 220k divider midpoint | D0 | 2 |
| SD chip select | SD CS | D7 | 20 |
| SD clock | SD CLK | D8 | 8 |
| SD data in to XIAO | SD MISO | D9 | 9 |
| SD data out of XIAO | SD MOSI | D10 | 10 |
| 3.3 V | all module power pins | 3V3 | |
| Ground | all module GND pins | GND | |

XIAO pin order, top view (components up, USB-C at the top). The board's underside is printed with the same labels; the 5V pin is printed "VUSB" there.

```
            USB-C
   D0  o              o  5V (VUSB)
   D1  o              o  GND
   D2  o              o  3V3
   D3  o              o  D10
   D4  o              o  D9
   D5  o              o  D8
   D6  o              o  D7
```

Not connected anywhere: XIAO 5V, MPU-6050 3Vo and INT, ADS1115 A1 to A3, the MPU Qwiic ports.

---

## 5. Night plan

| Time | Stage |
|---|---|
| 0:00 | Stage 0: prepare, solder headers |
| 0:45 | Stage 1: XIAO alone |
| 1:05 | Stage 2: ADS1115 |
| 1:25 | Stage 3: MPU-6050 |
| 1:40 | Stage 4: AD8232 |
| 2:10 | Stage 5: microSD |
| 2:25 | Stage 6: battery and divider |
| 3:10 | Stage 7: main firmware and dashboard |
| 3:40 | Stage 9: final checks and first wear |
| later | Stage 8: perfboard build (deferred, not needed now) |

Unplug USB (and switch the battery off once it is fitted) before every wiring change.

---

## 6. How to run the bench test and send the output

1. **Open the folder.** VS Code: File > Open Folder > `E:\Medi Patch\hardware\bench_test`. Wait until the PlatformIO icon (ant head) in the left bar finishes "Initializing".
2. **Make `pio` work in the terminal.** On this PC `pio` is not on PATH. In every new PowerShell terminal, run first:
   ```powershell
   Set-Alias pio "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
   ```
   To make it permanent (once), run these two lines, then close and reopen VS Code:
   ```powershell
   New-Item -Force $PROFILE
   Add-Content $PROFILE 'Set-Alias pio "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"'
   ```
3. **Compile.**
   ```powershell
   cd "E:\Medi Patch\hardware\bench_test"
   pio run
   ```
   Pass: the last lines say `[SUCCESS]`.
4. **Plug in the XIAO** with a USB-C **data** cable (some cables only charge). Windows makes a new COM port: check Device Manager > Ports (COM & LPT) > "USB Serial Device (COMx)".
5. **Upload** (this PC: COM3).
   ```powershell
   pio run -t upload --upload-port COM3
   ```
   Pass: `Hard resetting via RTS pin...` then `[SUCCESS]`. If it stalls at `Connecting...` or no port is found: unplug USB, hold the **B** (BOOT) button, plug USB in, release B, run the upload again, then press **R** (RESET) once.
   If the XIAO shows up on another port, use that number instead of COM3.
6. **Monitor**, either way:
   - **Terminal:**
     ```powershell
     pio device monitor -p COM3 -b 115200
     ```
   - **Serial Monitor extension** (Microsoft "Serial Monitor", from the Extensions view): View > Serial Monitor (a tab next to Terminal at the bottom). Port **COM3**, baud rate **115200**, line ending none, then **Start Monitoring**. Click **Stop Monitoring** before every upload.

   A report block prints every second. Press **R** on the XIAO to see the start-up lines (`ADC chip: ...`) and the SD test from the beginning.
7. **Copy the output.** Let it run 5 seconds, press **Ctrl+C** to stop the monitor. Drag-select from the first `I2C scan` line through the end of the last full report block, press **Ctrl+C** (in the VS Code terminal, a right-click also copies a selection), paste it into the chat as plain text. One full block is enough; two is better.
8. **Before the next upload** always stop the monitor (Ctrl+C, or Stop Monitoring) first; an open monitor holds the COM port and the upload fails with "Access denied" or "port busy".

**Things that look wrong but are normal**
- `Battery NNNN mV` jumps around (and often reads about twice the D1 value) until Stage 6: D0 has nothing connected yet and copies its neighbour pin. Check once with USB off that D0 to D1 does **not** beep, then ignore it until Stage 6.
- With no electrodes, the AD8232 `OUTPUT` and its heart LED wander between 0 and about 3 V. That is an open input, not a fault.
- The red LED by the XIAO USB port flickers while no battery is fitted. That is the charge LED.

---

## Stage 0: prepare (nothing powered)

1. **Headers.** Solder male headers, long pins pointing down, onto: XIAO (2 x 7), ADS1115 (10), MPU-6050 (6, the VIN to INT row), AD8232 (6, GND to SDN), microSD (6). Push the headers into the breadboard first and lay the module on top: the breadboard holds them straight while you solder. Each joint shiny and cone-shaped, no bridges.
2. **Antenna.** Clip the U.FL antenna onto the XIAO: press straight down until it clicks.
3. **Breadboard rails.** Continuity from one end of each rail to the other. Some boards split the rails in the middle: if yours does, bridge the halves. Mark red = 3V3, blue = GND. There is no 5 V rail in this build.
4. **SD card.** Format FAT32.
5. **Electrode cable mapping.** Plug the cable into the AD8232 jack. Continuity from each snap to the RA, LA and RL pads at the top of the AD8232 board. On this build's cable: **RA = red, LA = green, RL = yellow.** If you ever change cable, measure again; the measurement overrides any colour chart.
6. **Bench test.** Unzip `hardware-build.zip` into `E:\Medi Patch` so that `E:\Medi Patch\hardware\bench_test\platformio.ini` exists. Do the first compile now (section 6, step 2): it downloads the ESP32 toolchain once, which can take 5 to 10 minutes.

**Pass:** all headers soldered, antenna on, rails continuous, snap-to-pad mapping written down.

---

## Stage 1: XIAO alone

Place the XIAO across the centre gap at one end of the board, USB-C off the edge.

| Wire | From | To |
|---|---|---|
| W1 | XIAO 3V3 | red rail |
| W2 | XIAO GND | blue rail |

**Power-off check:** red rail to blue rail: no beep. XIAO 3V3 to red rail: beep. XIAO GND to blue rail: beep.

**Test:** upload and open the monitor as in section 6.

**Pass:** a report block every second showing `I2C scan: nothing`, `ADS1115 not found` (the label stays ADS1115 until a chip is detected), `MPU-6050 not found`, `microSD not found`. Multimeter, DC volts, red to blue rail: about 3.3 V.

---

## Stage 2: ADS1115

| Wire | ADS1115 pin | To |
|---|---|---|
| W3 | VDD | red rail |
| W4 | GND | blue rail |
| W5 | SCL | XIAO D5 |
| W6 | SDA | XIAO D4 |
| W7 | ADDR | blue rail |
| W8 | ALRT | XIAO D6 |

**Power-off check:** red to blue no beep; each of W3 to W8 beeps end to end; D4 to D5 no beep.

**Test:** `pio device monitor`, press RESET on the XIAO.
- `ADC chip: ADS1115` or `ADC chip: ADS1015` at start-up. Many blue "ADS1115" boards carry the 12-bit ADS1015; both work here (same pins, address and mV scale, 2 mV steps on the ADS1015). The bench test and firmware detect it and set 250 SPS either way.
- `I2C scan: 0x48`
- `ADS1015  OK   A0 last ... RDY 250/s (expect ~250)  raw edges 250/s  reads 250/s` (or `ADS1115` in the same place). RDY and reads 245 to 255 are fine. `raw edges` may be higher: the ALRT input ignores extra edges closer than 2 ms, so only one count per conversion is kept.
- Temporary jumper ADS A0 to blue rail: `A0 last` about 0 mV. Move it to red rail: about 3300 mV. **Remove the jumper.**

RDY 0/s but A0 values present: check W8. RDY near 480/s and raw edges near 2400/s: the bench test is an old copy without the chip check; update `hardware/bench_test/src/main.cpp`.

---

## Stage 3: MPU-6050 (SmartElex)

| Wire | MPU-6050 pin | To |
|---|---|---|
| W9 | VIN | red rail |
| W10 | GND | blue rail |
| W11 | SCL | XIAO D5 (free hole, same row as W5) |
| W12 | SDA | XIAO D4 (free hole, same row as W6) |

No wire on 3Vo or INT. Qwiic ports empty. AD0 jumper untouched.

**Power-off check:** red to blue no beep; W9 to W12 beep; D4 to D5 no beep.

**Test:** RESET.
- `I2C scan: 0x48 0x68`
- `MPU-6050 OK WHO_AM_I 0x68`
- Flat on the table: `z` about +1000 mg, `x` and `y` near 0. Tilt: values move. Upside down: `z` about -1000 mg.

0x69 instead of 0x68: the AD0 jumper is closed; open it.

---

## Stage 4: AD8232

| Wire | AD8232 pin | To |
|---|---|---|
| W13 | 3.3v | red rail |
| W14 | GND | blue rail |
| W15 | OUTPUT | ADS1115 A0 |
| W16 | OUTPUT (second hole, same row) | XIAO D1 |
| W17 | LO+ | XIAO D2 |
| W18 | LO- | XIAO D3 |
| W19 | SDN | red rail |

Keep W15 and W16 short and away from the SD wires.

**Power-off check:** red to blue no beep; W13 to W19 beep; OUTPUT to GND no beep; LO+ to LO- no beep.

**Test, no electrodes (USB is fine):** `AD8232 LO+ 1 LO- 1`.

**Test without using up electrode pads (finger test)** (laptop charger unplugged, as below):
1. Plug the cable into the AD8232. No gel pads.
2. Wet your fingertips slightly. Pinch the **red (RA)** snap between right thumb and finger, the **green (LA)** snap between left thumb and finger, and press the **yellow (RL)** snap against your right palm or wrist.
3. Sit still, arms resting on the table.
- `LO+ 0 LO- 0` while you hold all three. Let go of one: its LO line goes to 1.
- `OUTPUT` moves around the middle of its range (roughly 1000 to 2300 mV). Hand contact is noisy, so a clean ECG shape is not expected here; that is what the gel pads are for.

**Test, electrodes on you** (laptop on its own battery, charger and everything else unplugged):
1. Wipe the skin with alcohol, let it dry, fresh electrodes.
2. Red (RA) snap: right upper chest below the collarbone. Green (LA): left upper chest below the collarbone. Yellow (RL): lower right ribcage.
3. Sit still.
- `LO+ 0 LO- 0`
- `OUTPUT` stays mostly between about 1000 and 2300 mV; short jumps to 0 or about 3200 mV mean movement.
- `ADS1015 ... p-p` (or `ADS1115`) rises and falls with each heartbeat; the D1 reading follows it. The red LED on the AD8232 may blink with the beat.
- Pull one electrode: that LO line goes to 1.

---

## Stage 5: microSD (new 6-pin 3V3 breakout)

> **Deferred.** The slot does not seat a card yet; try another card or another breakout later. Everything else works without it.

| Wire | SD pin | To |
|---|---|---|
| W20 | 3V3 | red rail |
| W21 | GND | blue rail |
| W22 | CS | XIAO D7 |
| W23 | CLK | XIAO D8 |
| W24 | MISO | XIAO D9 |
| W25 | MOSI | XIAO D10 |

**Power-off check:** red to blue no beep; W20 to W25 beep; no beep between any two of D7, D8, D9, D10.

**Test:** card in, RESET.
- `microSD OK, NNNN MB, write/read OK`
- All earlier lines unchanged.

If nothing prints any more: D8 and D9 are boot strapping pins. Unplug W24, press RESET. If it starts now, report back before going on.

---

## Stage 6: battery, switch and battery sense

**6a. Battery to protection board** (battery away from the XIAO, nothing else connected)

First read the four pads on the protection board: **B+ B- P+ P-** (some boards print B+ and P+ as one pad "+": that is fine, it is the same copper).

Measure polarity: multimeter DC volts on the battery plug's two contacts. Positive reading (3.0 to 4.2 V): the red probe is on **+**. Mark that side. Below 3.0 V: charge it through the XIAO in 6e before use and watch it.

Choose one:
- **Option A, no connector (works for any plug).** Cut **one** battery wire only, about 1 cm from the plug, with flush cutters. Never cut both wires in one bite: that shorts the cell through the blades. Strip 3 mm, tin, solder to the board pad (+ wire to **B+**, - wire to **B-**), heat-shrink. Then cut, strip and solder the second wire. The battery is now part of the patch and charges through USB-C.
- **Option B, keep the plug (2.0 mm JST-PH plugs only).** Solder 2 short wires to a PH2.0 header (buy list item 9), heat-shrink each, and plug the battery in. Header + wire to **B+**, - wire to **B-**. Check by continuity from the plug contacts to B+ and B- before plugging the battery in.

Then solder a 10 cm red wire to **P+** and a 10 cm black wire to **P-**. Heat-shrink everything.

**Check:** DC volts P+ to P-: same as the battery. If it reads 0 V, the board is in its off state (normal for a new board): it wakes the first time the XIAO charges it in 6e.

**6b. Pad leads on the XIAO** (USB unplugged, battery unplugged)
1. On the underside, find the two pads printed **BAT** with **-** and **+** beside them. Read the marks on your board.
2. Tin each pad, then solder a 10 cm red wire to **+** and a 10 cm black wire to **-**.
3. Heat-shrink or tape each joint. Continuity red wire to black wire: **no beep**.

**6c. Breadboard.** Four free rows: P (protected +), B (switched +), M (midpoint), N (protected -).

| Wire / part | From | To |
|---|---|---|
| W31 | protection **P+** wire | row P |
| W32 | protection **P-** wire | row N |
| SW | SS-12D00: one **outer** pin in row P, **middle** pin in row B (the third pin stays unconnected) | |
| W28 | XIAO BAT **+** wire | row B |
| W29 | XIAO BAT **-** wire | row N |
| R1 220 kOhm | row B | row M |
| R2 220 kOhm | row M | blue rail |
| W30 | row M | XIAO D0 |

W26 (cell + to B+) and W27 (cell - to B-) were done in 6a. **B- connects to nothing else.**

**6c, no free breadboard rows (solder the joints in air instead).** Slide heat-shrink on before each joint.
1. Ground: P- wire + XIAO BAT- wire + one leg of R2 (220 kOhm) twisted, soldered, heat-shrunk.
2. Switch: P+ wire on one outer pin; XIAO BAT+ wire + one leg of R1 (220 kOhm) on the middle pin; third pin cut short. Heat-shrink each pin.
3. Midpoint: free legs of R1 and R2 soldered together with a male jumper wire; heat-shrink; jumper into a free hole in the XIAO D0 row.
4. Tape the switch and resistors to the breadboard so nothing pulls on the XIAO pads. Then do 6d: switch off P+ to BAT+ no beep, switch on beep; BAT+ to BAT- about 440 kOhm; D0 jumper to GND about 220 kOhm.

**6d. Power-off check** (nothing plugged in)
- Row P to row N: no beep. Row B to blue rail: no beep.
- Resistance row M to blue rail: above 100 kOhm.

**6e. Battery on**
1. Switch off, connect the battery (option B: plug it in; option A: it is already on).
2. DC volts row P to row N: battery voltage (0 V on a new protection board: plug USB in with the switch on for 2 seconds to wake it, then unplug and measure again). Row B to row N: about 0 V with the switch off.
3. Switch on. Row B to row N: battery voltage. Row M to row N: about half.
4. USB in, `pio device monitor`: `Battery NNNN mV` within 50 mV of the meter on row B.
5. USB out: the XIAO keeps running (no LED is normal on battery).

---

## Stage 7: main firmware and dashboard

1. Debug build, USB in:
   ```powershell
   cd "E:\Medi Patch\firmware"
   pio run -e xiao_debug -t upload
   pio device monitor
   ```
   **Pass:** `Medi Patch fw 1.1.0 | ADC ADS1115 | MediPatch-XXXX` and a reset reason, then `I2C scan: 0x48 0x68`, then `[mp] ECG ADC running: ADS1015` (or ADS1115, whichever chip your board really has; the device card shows the same). No `ECG ADC init failed`, no `SD not found`.
2. Normal build: `pio run -e xiao -t upload`. Close the serial monitor.
3. Dashboard:
   ```powershell
   cd "E:\Medi Patch"
   python -m http.server 8000
   ```
   Chrome or Edge: `http://localhost:8000/dashboard/`. **USB serial**: Device shows fw 1.1.0, the detected ADC (ADS1015 on this build), 250 Hz; lead-off banner with no electrodes.
4. USB out, battery switch on, **Connect patch** over BLE: `MediPatch-XXXX` appears.
5. Electrodes on (battery only): banner clears, ECG trace, heart rate within about 10 s, IMU panel moves when tilted.
6. SD logging: deferred (the slot does not seat a card). Skip this item for now.
7. **Recording, Save to:** *This laptop* keeps the session in the browser (Review, CSV, JSON) and downloads a CSV when you stop. *Patch SD card* makes the patch log to its card (needs a card). *Both* does both, and falls back to the laptop when no card is in.
8. **IMU mounting:** the MPU-6050 Y arrow points to the feet, so `IMU_MOUNT_ROT180 1` in `firmware/include/config.h` flips X and Y in firmware. After this build, upright reads Y about **+1000 mg**. If it reads about -1000, the old firmware is still on the board.
9. **Motion card:** stand straight with the patch on and press **Set upright** once (it is saved in the browser; press it again after reflashing or remounting). **Pass:**
   - Still: Motion *Still*, Activity below about 20 mg and 8 deg/s.
   - Slide the board side to side, up/down or front/back: *Moving* with that direction within half a second; *Still* again 1 s after you stop.
   - Bend forward or back past 25 deg: *Leaning forward* / *Leaning back* with the angle. Past 60 deg: *Lying on back / face down / left side / right side*.
   - Twist without sliding: *Moving · turning / tilting* (from the gyro).
   - Battery card shows *No battery* until Stage 6 is done (D0 floats).

**The breadboard is now proven. Take a photo of it.** Go on to Stage 9; Stage 8 is deferred.

---

## Stage 8: perfboard build (deferred, not needed now)

> **Deferred.** Not needed for the current tests: the patch stays on the breadboard. Kept here for later.

Same circuit, same wire numbers. Modules sit in female headers so any one can be swapped.

1. **Layout** (pencil on the perfboard first): XIAO at one short edge, USB-C overhanging the edge. AD8232 at the opposite end, its jack facing outward. ADS1115 next to the AD8232 (short W15). MPU-6050 and microSD between the XIAO and the ADS1115. Leave room beside the XIAO for the switch and the two resistors.
2. **Female headers.** Push each module's male pins into female header strips, place them on the board, solder one corner pin of each strip, check they sit flat, then solder the rest. Remove the modules.
3. **Power buses.** One red wire run for 3V3 and one black run for GND along the board. Connect XIAO 3V3 and GND sockets to them (W1, W2).
4. **Signal wires.** Solder W3 to W25 and W30 exactly as in the full wire list below, ticking each one off. Keep the AD8232 OUTPUT wires (W15, W16) short and away from the SD wires (W22 to W25).
5. **Battery section.** Solder the switch, R1, R2, W28 to W32 as in Stage 6c. The protection board lies flat on the back next to the cell, wrapped in heat-shrink or tape so no pad touches the perfboard. The XIAO BAT pad wires go to the switched + node (B) and the P- node (N).
6. **Whole-board check before any module goes in** (no battery, no USB):
   - 3V3 bus to GND bus: no beep.
   - Every wire in the full wire list: beep end to end.
   - No beep between neighbouring XIAO sockets (D0 to D1, D1 to D2 ... D7 to D8 ... D9 to D10).
7. **Bring-up again, one module at a time:** XIAO alone, then ADS1115, MPU-6050, AD8232, microSD, battery, each with the same bench test result as on the breadboard.
8. Flash `pio run -e xiao -t upload` once more and repeat Stage 7 steps 3 to 5.

---

## Stage 9: final checks and first wear

- Battery taped or strapped flat to the back of the board (the breadboard for now, the perfboard later), wires short, no sharp solder points pressing into it.
- Electrode cable strain-relieved (a cable tie through a hole in the board).
- 30-minute run on the battery with the dashboard connected: battery % drops smoothly, no reboots.
- Charge from USB-C with the switch **on** (the switch sits between the cell and the XIAO, so the cell only charges when it is on). Stay nearby.
- Work through the rest of `docs/BRINGUP.md` (packet loss, reconnect, sessions).

---

## Full wire list

| Wire | From | To |
|---|---|---|
| W1 | XIAO 3V3 | 3V3 rail |
| W2 | XIAO GND | GND rail |
| W3 | ADS1115 VDD | 3V3 rail |
| W4 | ADS1115 GND | GND rail |
| W5 | ADS1115 SCL | XIAO D5 |
| W6 | ADS1115 SDA | XIAO D4 |
| W7 | ADS1115 ADDR | GND rail |
| W8 | ADS1115 ALRT | XIAO D6 |
| W9 | MPU-6050 VIN | 3V3 rail |
| W10 | MPU-6050 GND | GND rail |
| W11 | MPU-6050 SCL | XIAO D5 |
| W12 | MPU-6050 SDA | XIAO D4 |
| W13 | AD8232 3.3v | 3V3 rail |
| W14 | AD8232 GND | GND rail |
| W15 | AD8232 OUTPUT | ADS1115 A0 |
| W16 | AD8232 OUTPUT | XIAO D1 |
| W17 | AD8232 LO+ | XIAO D2 |
| W18 | AD8232 LO- | XIAO D3 |
| W19 | AD8232 SDN | 3V3 rail |
| W20 | SD 3V3 | 3V3 rail |
| W21 | SD GND | GND rail |
| W22 | SD CS | XIAO D7 |
| W23 | SD CLK | XIAO D8 |
| W24 | SD MISO | XIAO D9 |
| W25 | SD MOSI | XIAO D10 |
| W26 | cell + | protection B+ |
| W27 | cell - | protection B- (nothing else on B-) |
| W31 | protection P+ | node P |
| W32 | protection P- | node N |
| SW | switch outer pin / middle pin | node P / node B |
| W28 | XIAO BAT + pad | node B |
| W29 | XIAO BAT - pad | node N |
| R1 | 220 kOhm | node B to node M |
| R2 | 220 kOhm | node M to GND rail |
| W30 | node M | XIAO D0 |
