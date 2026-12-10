# USBMirror stream protocol (v1)

All integer fields are unsigned and big-endian unless noted otherwise.

## Transport

The Android receiver connects to `127.0.0.1:27183`; the PC server listens on TCP port `27183`. USB forwarding is established with:

```powershell
adb reverse tcp:27183 tcp:27183
```

No Wi-Fi transport is used.

## Packet framing

Each packet begins with a 12-byte header:

| Offset | Size | Meaning |
|---:|---:|---|
| 0 | 4 | Magic bytes: ASCII `USMR` |
| 4 | 1 | Protocol version: `1` |
| 5 | 1 | Packet type |
| 6 | 2 | Flags; zero in v1 |
| 8 | 4 | Payload length |

Packet types:
- `1`: stream configuration JSON (UTF-8)
- `2`: H.264 access-unit payload (Annex B start codes)
- `3`: end-of-stream / graceful close

The receiver must reject unknown versions, invalid magic, and payloads larger than 16 MiB. TCP is a byte stream: implementations must read exactly the header and then exactly the declared payload length.

## Stream configuration

Example JSON payload:

```json
{"codec":"h264","width":1920,"height":1080,"fps":60,"format":"annexb"}
```

The configuration packet must be sent before video packets. H.264 parameter sets (SPS/PPS) must be available to the decoder before or with the first keyframe.

## Latency and recovery

Prefer low-latency encoder settings and periodic IDR frames. On reconnect, send a fresh configuration followed by an IDR frame. FPS in configuration is a requested/nominal rate; clients must report measured decode/render rates separately.
