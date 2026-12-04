# Packet format v1

One format is used everywhere: BLE notifications, USB serial frames and microSD logs.
All integers are little-endian. The reference implementations are:

| Side | File |
|---|---|
| Firmware (C++) | `firmware/lib/protocol/packet.h`, `packet.cpp` |
| Dashboard (JS) | `dashboard/index.html` (`onEcg`, `onStatus`, `serialLoop`, `frame`) |
| Host tools (Python) | `tools/mp_protocol.py` |

Change all three together and bump the version in this file.

## BLE GATT

Advertised name: `MediPatch-XXXX` (last two bytes of the BT MAC, upper-case hex).

| Item | UUID | Properties |
|---|---|---|
| Service | `4d454449-5041-5443-4800-000000000001` | |
| ECG stream | `4d454449-5041-5443-4800-000000000002` | notify |
| Status | `4d454449-5041-5443-4800-000000000003` | notify, read (1 Hz) |
| Control | `4d454449-5041-5443-4800-000000000004` | write, write without response |
| Device info | `4d454449-5041-5443-4800-000000000005` | read (UTF-8 JSON) |

Connection: MTU 185 requested, preferred interval 7.5-15 ms, TX power +9 dBm.
Advertising restarts automatically on disconnect. Subscribing to the ECG characteristic starts streaming.

## ECG packet (type 0x01), 22 + 2n bytes, 42 bytes at n = 10

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | type = `0x01` |
| 1 | u8 | flags: b0 LO+, b1 LO-, b2 SD logging, b3 device buffer overflow since last packet, b4 IMU valid |
| 2 | u16 | seq, +1 per packet, wraps at 65535, keeps counting while disconnected (gaps = lost packets) |
| 4 | u32 | t_ms, device `millis()` of the first sample |
| 8 | u8 | n, samples in this packet (10; receivers reject n > 40) |
| 9 | u8 | reserved, 0 |
| 10 | i16 x3 | ax, ay, az in mg (MPU-6050, +/-2 g) |
| 16 | i16 x3 | gx, gy, gz in 0.1 deg/s (+/-250 deg/s) |
| 22 | i16 x n | ECG samples: AD8232 output voltage in 125 uV counts |

Converting a sample: `AD8232 out (mV) = count x 0.125`, `ECG at the skin (mV) = (count x 0.125) / 1100`.
The baseline sits near 1650 mV (13200 counts). The internal-ADC build sends `round(mV x 8)` so both ADC options share units.

At 250 Hz with 10 samples per packet the patch sends 25 ECG packets per second.

## Status packet (type 0x02), 16 bytes, once per second

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | type = `0x02` |
| 1 | u8 | battery % |
| 2 | u16 | battery mV |
| 4 | i8 | RSSI dBm, 0 if unknown |
| 5 | u8 | flags: b0 SD present, b1 SD logging, b2 IMU ok, b3 ADS1115 (0 = internal ADC), b4 charging (0 if unknown), b5 streaming |
| 6 | u16 | sample rate in Hz |
| 8 | u32 | uptime in s |
| 12 | u16 | samples dropped on the device (saturates at 65535) |
| 14 | u8 | firmware major |
| 15 | u8 | firmware minor |

## Device info (characteristic 0x0005, serial type 0x03)

```json
{"id":"MP-A1B2","name":"MediPatch-A1B2","fw":"0.1.0","hw":"POC-A breadboard","adc":"ADS1115","fs":250,"n":10,"gain":1100,"imu":"MPU6050"}
```

## Control opcodes (BLE control write or serial frame)

| Byte 0 | Args | Action |
|---|---|---|
| `0x01` | | start streaming |
| `0x02` | | stop streaming |
| `0x03` | | start SD logging (new file) |
| `0x04` | | stop SD logging |
| `0x05` | u32 unix time | time sync, stored as an offset for SD timestamps |
| `0x06` | | identify (blink LED if fitted, else log) |
| `0x07` | u16 Hz | sample rate 125 / 250 / 500 (ADS1115 uses 128 / 250 / 475 SPS) |
| `0x08` | | resend device info |

## USB serial framing

```
A5 5A len payload[len] xor(payload)
```

921600 baud (ignored by USB CDC). Payload types: `0x01` ECG, `0x02` status, `0x03` + device-info JSON.
Hosts send control opcodes in the same framing. Anything outside a valid frame (boot text, noise) is skipped by every parser.
A frame needs `len` >= 1 and a matching XOR; zero-length frames are ignored.

## microSD log

`/MP_<boot>_<n>.bin`: ECG packets written back to back with no framing, exactly the BLE bytes.
Convert with `python tools/sd_to_csv.py MP_3_1.bin --json session.json`.
