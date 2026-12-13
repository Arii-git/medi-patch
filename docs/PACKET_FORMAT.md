# Packet format v1.1

One format is used everywhere: BLE notifications, USB serial frames and microSD logs.
All integers are little-endian. The reference implementations are:

| Side | File |
|---|---|
| Firmware (C++) | `firmware/lib/protocol/packet.h`, `packet.cpp` |
| Dashboard (JS) | `dashboard/index.html` (`onEcg`, `onStatus`, `serialLoop`, `frame`) |
| Host tools (Python) | `tools/mp_protocol.py` |

Change all three together and bump the version in this file.

## What changed from v1

v1.1 is backward compatible in both directions (details in [Compatibility](#compatibility-v1--v11)):

| Item | v1 | v1.1 |
|---|---|---|
| ECG byte 9 | reserved, 0 | `tilt_deg` (i8), 127 = unknown |
| ECG flags | b0 to b4 | + b5 fall latched, b6 on-patch heart rate enabled |
| Status packet | 16 bytes | 24 bytes (bytes 0 to 15 unchanged) |
| Packet types | 0x01, 0x02, 0x03 | + 0x05 PONG, 0x06 OTA status |
| Control opcodes | 0x01 to 0x08 | + 0x09 to 0x0C settings and ping, 0x10 to 0x13 OTA; 0x06 now answers with a PONG |
| BLE | 5 characteristics, MTU 185 | + Aux characteristic (0x0006), MTU 247 requested, control writes up to 244 bytes |
| Firmware version | 0.1.0 | 1.1.0 |

## BLE GATT

Advertised name: `MediPatch-XXXX` (last two bytes of the BT MAC, upper-case hex).

| Item | UUID | Properties |
|---|---|---|
| Service | `4d454449-5041-5443-4800-000000000001` | |
| ECG stream | `4d454449-5041-5443-4800-000000000002` | notify |
| Status | `4d454449-5041-5443-4800-000000000003` | notify, read (1 Hz) |
| Control | `4d454449-5041-5443-4800-000000000004` | write, write without response, up to 244 bytes |
| Device info | `4d454449-5041-5443-4800-000000000005` | read (UTF-8 JSON) |
| Aux (new in v1.1) | `4d454449-5041-5443-4800-000000000006` | notify: PONG (0x05) and OTA status (0x06) replies |

Connection: MTU 247 requested (v1: 185), preferred interval 7.5-15 ms, TX power +9 dBm.
Advertising restarts automatically on disconnect. Subscribing to the ECG characteristic starts streaming.

Hosts subscribe to Aux if the service has it; firmware before 1.1 does not, and then no PONG or OTA replies arrive over BLE.
If the negotiated MTU stays at 185, everything still works: a control write can carry up to MTU - 3 bytes, so an OTA chunk holds at most MTU - 3 - 5 bytes of image data (opcode + u32 offset). The dashboard uses 160-byte chunks over BLE and 240-byte chunks over USB serial.

## ECG packet (type 0x01), 22 + 2n bytes, 42 bytes at n = 10

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | type = `0x01` |
| 1 | u8 | flags (table below) |
| 2 | u16 | seq, +1 per packet, wraps at 65535, keeps counting while disconnected (gaps = lost packets) |
| 4 | u32 | t_ms, device `millis()` of the first sample |
| 8 | u8 | n, samples in this packet (10; receivers reject n > 40) |
| 9 | i8 | `tilt_deg` (v1.1): body tilt in degrees, 0 upright, 90 lying, up to 126; 127 = unknown. v1: reserved 0 |
| 10 | i16 x3 | ax, ay, az in mg (MPU-6050, +/-8 g) |
| 16 | i16 x3 | gx, gy, gz in 0.1 deg/s (+/-500 deg/s) |
| 22 | i16 x n | ECG samples: AD8232 output voltage in 125 uV counts |

### Flags (byte 1)

| Bit | Meaning |
|---|---|
| b0 | LO+ (lead-off, right arm electrode) |
| b1 | LO- (lead-off, left arm electrode) |
| b2 | SD logging |
| b3 | device buffer overflow since the last packet |
| b4 | IMU valid |
| b5 | **v1.1** fall latched: set in every packet from the fall until the host acknowledges it (opcode `0x0B`) or 60 s pass |
| b6 | **v1.1** on-patch heart-rate detector enabled (opcode `0x0A`) |
| b7 | reserved, 0 |

### Tilt (byte 9)

The angle between the wearer's body-up axis and vertical, from a complementary filter (alpha 0.98 at the 25 Hz IMU rate) that fuses the accelerometer and the gyro on the patch, so it stays steady while walking.
Signed byte, values 0 to 126 degrees (clamped), 127 when the IMU is missing or the filter has not settled.
Firmware before 1.1 sends 0: a receiver that knows the firmware version (status bytes 14-15 or the device info `fw`) treats 0 from firmware < 1.1 as unknown.

Axis convention (same as the dashboard), after the `IMU_MOUNT_ROT180` correction done on the patch: +Y towards the head, +Z out of the chest, +X the wearer's left.
Upright, gravity points along -Y in the body frame, so the accelerometer reads about +1000 mg on Y. Leaning forward is a rotation about X (gyro gx).

### Samples

Converting a sample: `AD8232 out (mV) = count x 0.125`, `ECG at the skin (mV) = (count x 0.125) / 1100`.
The baseline sits near 1650 mV (13200 counts). The internal-ADC build sends `round(mV x 8)` so both ADC options share units.

At 250 Hz with 10 samples per packet the patch sends 25 ECG packets per second.

## Status packet (type 0x02), 24 bytes (v1: 16), once per second

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | type = `0x02` |
| 1 | u8 | battery % |
| 2 | u16 | battery mV |
| 4 | i8 | RSSI dBm, 0 if unknown |
| 5 | u8 | flags: b0 SD present, b1 SD logging, b2 IMU ok, b3 ADS1115 (0 = internal ADC), b4 charging (0 if unknown), b5 streaming, b6 USB power attached, b7 no battery (BAT+ reading unstable, cell switched off) |
| 6 | u16 | sample rate in Hz |
| 8 | u32 | uptime in s |
| 12 | u16 | samples dropped on the device (saturates at 65535) |
| 14 | u8 | firmware major |
| 15 | u8 | firmware minor |
| 16 | u8 | **v1.1** heart rate in bpm from the on-patch detector; 0 = detector off or no valid beat in the last 5 s |
| 17 | u8 | **v1.1** reset reason (table below) |
| 18 | u8 | **v1.1** config flags: b0 on-patch heart rate enabled, b1 fall detection enabled (always 1) |
| 19 | u8 | **v1.1** auto power-off minutes, 0 = never |
| 20 | u8 | **v1.1** events: b0 fall latched (same as ECG flag b5) |
| 21 | u8 | **v1.1** firmware patch version |
| 22 | u16 | **v1.1** reserved, 0 |

Receivers require a length of at least 16 and read bytes 16 to 23 only when the length is at least 24.

### Reset reason (byte 17)

The numeric value of the ESP-IDF `esp_reset_reason_t`. The device info JSON carries the same as text (`"reset"`).

| Value | Meaning | Value | Meaning |
|---|---|---|---|
| 0 | unknown | 5 | interrupt watchdog |
| 1 | power-on | 6 | task watchdog |
| 2 | external pin | 7 | other watchdog |
| 3 | software restart (also after an OTA update) | 8 | wake from deep sleep |
| 4 | panic (crash) | 9 | brownout (supply dipped) |

## PONG (type 0x05), 9 bytes, new in v1.1

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | type = `0x05` |
| 1 | u32 | token, copied from the ping (`0x0C`); 0 when answering identify (`0x06`) |
| 5 | u32 | device `millis()` when the reply was sent |

The host measures the round trip from the moment it sent the ping. Over BLE it arrives on the Aux characteristic, over USB as a normal frame.

## OTA status (type 0x06), 7 bytes, new in v1.1

| Offset | Type | Field |
|---|---|---|
| 0 | u8 | type = `0x06` |
| 1 | u8 | state: 0 idle, 1 receiving, 2 done (image verified, restarting in about 1 s), 3 error |
| 2 | u32 | bytes written so far |
| 6 | u8 | error: 0 none, 1 begin failed (no OTA partition or image too large), 2 write failed, 3 end/verify failed, 4 out-of-order chunk or size mismatch, 5 timeout (no chunk for 10 s), 6 not in an OTA update |

## Device info (characteristic 0x0005, serial type 0x03)

```json
{"id":"MP-A1B2","name":"MediPatch-A1B2","fw":"1.1.0","hw":"POC-A breadboard","adc":"ADS1115","fs":250,"n":10,"gain":1100,"imu":"MPU6050",
 "reset":"power-on","ota":true,"hr_onboard":false,"autooff":10}
```

New in v1.1: `reset` (last restart reason as text, for example `"power-on"`, `"watchdog"`, `"panic"`, `"brownout"`), `ota` (the firmware accepts updates over the air), `hr_onboard` (on-patch heart rate on), `autooff` (auto power-off minutes, 0 = never).

## Control opcodes (BLE control write or serial frame)

| Byte 0 | Args | Action |
|---|---|---|
| `0x01` | | start streaming |
| `0x02` | | stop streaming |
| `0x03` | | start SD logging (new file) |
| `0x04` | | stop SD logging |
| `0x05` | u32 unix time | time sync, stored as an offset for SD timestamps |
| `0x06` | | identify. No LED is fitted, so since v1.1 the patch answers with a PONG with token 0 ("patch answered") |
| `0x07` | u16 Hz | sample rate 125 / 250 / 500 (ADS1115 uses 128 / 250 / 475 SPS) |
| `0x08` | | resend device info |
| `0x09` | u8 minutes | **v1.1** auto power-off after N minutes with no host connected. Allowed 0 (never), 5, 10, 30. Default 10. Stored on the patch |
| `0x0A` | u8 0/1 | **v1.1** on-patch heart-rate detector off / on. Default off. Stored on the patch |
| `0x0B` | | **v1.1** acknowledge a fall: clears the latch (ECG flag b5, status event b0) |
| `0x0C` | u32 token | **v1.1** ping: the patch replies with a PONG carrying the same token |
| `0x10` | u32 image size | **v1.1** OTA begin. Replies an OTA status |
| `0x11` | u32 offset, bytes | **v1.1** OTA chunk. `offset` must equal the bytes written so far, else error 4. Replies an OTA status after every chunk |
| `0x12` | | **v1.1** OTA end: verifies the image; on success replies state 2 and restarts after about 0.8 s, else state 3 with error 3 |
| `0x13` | | **v1.1** OTA abort. Replies state 0 |

"No host connected" for auto power-off means no BLE connection and no valid serial frame received recently. The patch never powers off while a host is connected or an OTA update is running.
Power-off is a deep sleep with no wake source: flip the slide switch off and on, or press reset, to start the patch again.

## OTA update flow

The firmware image is the normal application `.bin` (for PlatformIO: `firmware/.pio/build/xiao/firmware.bin`). It is written to the spare app slot of the default partition table (`app0` / `app1`) and only becomes active after it is verified.

1. Host sends `0x02` (stop streaming). The patch does not stop anything by itself; a quiet link makes the update faster.
2. Host sends `0x10` + image size. The patch answers OTA status: state 1 (receiving), 0 bytes; or state 3 with error 1.
3. Host sends `0x11` + offset + data, starting at offset 0. **Flow control:** after each chunk the host waits for the OTA status before it sends the next one. The status shows the new `bytes_written`, which is the next offset.
   - Chunk size: up to 240 bytes over USB serial (1 + 4 + 240 = 245-byte payload, fits the 255-byte frame), 160 bytes over BLE (fits an MTU of 185 or more).
   - If no chunk arrives for 10 s the patch aborts and reports error 5.
4. When every byte is acknowledged, host sends `0x12`. State 2 means the image passed the check; the patch restarts about 0.8 s later into the new firmware. The new firmware reports reset reason 3 (software) and its version in the status packet and device info.
5. On any error state, the old firmware keeps running. The host can send `0x13` to abort at any time and start again.

Python helpers: `tools/mp_protocol.py` has `ctrl_ota_chunks(image, chunk)` (yields the begin, chunk and end payloads) and `OtaStatus.decode()`.

## USB serial framing

```
A5 5A len payload[len] xor(payload)
```

921600 baud (ignored by USB CDC). Payload types: `0x01` ECG, `0x02` status, `0x03` + device-info JSON, `0x05` PONG, `0x06` OTA status.
Hosts send control opcodes in the same framing; the patch's receive buffer holds a full 245-byte OTA chunk frame.
Anything outside a valid frame (boot text, noise) is skipped by every parser.
A frame needs `len` >= 1 and a matching XOR; zero-length frames are ignored.

## microSD log

`/MP_<boot>_<n>.bin`: ECG packets written back to back with no framing, exactly the BLE bytes (v1.1 includes the tilt byte).
Convert with `python tools/sd_to_csv.py MP_3_1.bin --json session.json`.

## Compatibility (v1 <-> v1.1)

- **v1 host, v1.1 patch.** ECG packets keep their size and layout; byte 9 was ignored by v1 hosts and flags b5/b6 were unused. v1 parsers read the first 16 bytes of the 24-byte status and ignore the rest (they must check `len >= 16`, not `len == 16`). Types 0x05 and 0x06 are unknown to them and skipped, and over BLE they arrive on the Aux characteristic, which v1 hosts do not subscribe to.
- **v1.1 host, v1 patch.** A 16-byte status is accepted; on-patch heart rate, reset reason, auto power-off and the fall event read as unknown/off. Byte 9 is 0 and the firmware version is below 1.1, so tilt is shown as unknown (the dashboard falls back to its own tilt from the accelerometer). There is no Aux characteristic, so ping and OTA are not offered; identify does not answer.
- **Opcodes.** A v1 patch ignores opcodes it does not know (0x09 and above).
- **Session files.** The dashboard session JSON (`data/README.md`) is unchanged by v1.1: `"v": 1`, one `imu` row per packet with the flags in the last column.
