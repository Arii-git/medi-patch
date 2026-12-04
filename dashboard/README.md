# Medi Patch Monitor (dashboard)

Single file, no build step, no dependencies besides a web font.

```bash
python -m http.server 8000      # from the repo root
# Chrome or Edge: http://localhost:8000/dashboard/
```

- **Connect patch**: Web Bluetooth, finds `MediPatch-XXXX`
- **USB serial**: Web Serial fallback, same packets in `A5 5A` frames
- **Simulator**: normal, exercise, bradycardia, walking (motion artefact), packet loss, lead-off
- **Record / Mark**: sessions are saved in the browser (IndexedDB)
- **Review**: 10 s window, overview scrubber, markers, gaps; export CSV or JSON; import JSON
- `?session=<url>` opens a session file on load, e.g. `?session=../data/samples/session_rest_walk.json`
- `node tools/dashboard_check.mjs` loads every demo session headless and compares the summary with Python

Web Bluetooth and Web Serial only work in Chrome or Edge on `http://localhost` or HTTPS. Firefox and Safari can still use the simulator and review.

The packet parser (`onEcg`, `onStatus`, `serialLoop`) must stay in step with `firmware/lib/protocol`. See `docs/PACKET_FORMAT.md`.
