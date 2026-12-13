# Medi Patch Monitor (dashboard)

Single file, no build step, no dependencies besides a web font (IBM Plex, with system fallbacks offline).

```bash
python -m http.server 8000      # from the repo root
# Chrome or Edge: http://localhost:8000/dashboard/
```

- **Patch**: Web Bluetooth, finds `MediPatch-XXXX`; subscribes to the Aux characteristic (`…0006`) when the firmware has it
- **USB**: Web Serial fallback, same packets in `A5 5A` frames
- **Simulate**: normal, exercise, bradycardia, walking (motion artefact), packet loss, lead-off, plus preview buttons for lead off, posture lean, irregular rhythm, fall and link drop. It builds real v1.1 packets and feeds them through the same parser
- **Dark / Light**: engineering view, or clinical view on ECG paper
- **Raw / Clean**: Clean is a 0.5–40 Hz band-pass (biquads) with a 50 Hz notch, at the stream sample rate
- **Tiles**: heart rate (RR, HRV, on-patch HR when enabled), breathing from chest motion, signal quality, posture, power (with battery calibration)
- **Alerts**: fall (red, "I'm OK" acknowledges on the patch), lead off, link drop, posture lean with coaching
- **Rhythm flags**: slow, fast or irregular from RR intervals, against the subject's HR range. Labelled "review", not a diagnosis
- **Heart rate and posture**: HR trend shaded where the subject leaned, moved or lay down, with markers
- **Recording**: subject profiles, placement, note, save to this laptop, patch SD or both; markers; sessions are kept in the browser (IndexedDB)
- **Review** (dialog): 10 s strip with a full-session overview strip; click or drag the window box, or use ◀ 10 s / 10 s ▶. Filtered/Raw, marker chips, HR/posture trend, CSV and JSON export
- **One-page report**: light printable sheet; Save as PDF opens the print dialog and prints only the sheet
- **Device**: Patch (firmware, last restart reason, on-patch HR, Ping, Update firmware), Connection (received, missing, delay, reconnects), Settings (auto-reconnect, HR on patch, auto power-off, battery calibration), Data format v1.1
- **Update firmware**: choose a `.bin`; the dashboard stops streaming, sends it in 160-byte (BLE) or 240-byte (USB) chunks and waits for the patch's OTA status after every chunk
- `?session=<url>` opens a session file on load, e.g. `?session=../data/samples/session_rest_walk.json`
- `node tools/dashboard_check.mjs` loads every demo session headless and compares the summary with Python

Profiles, theme, settings, the upright reference and battery calibration (per device ID) are kept in `localStorage`.

Web Bluetooth and Web Serial only work in Chrome or Edge on `http://localhost` or HTTPS. Firefox and Safari can still use the simulator and review.

The packet parser (`onEcg`, `onStatus`, `onAux`, `serialLoop`) must stay in step with `firmware/lib/protocol`. See `docs/PACKET_FORMAT.md`.
