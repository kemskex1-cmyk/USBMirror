# USBMirror

USBMirror is a wired Windows-to-Android screen viewer. The Android app receives and displays the Windows desktop stream only; it does not send touch or mouse input back to the PC.

## Target setup

- Windows 10 PC (host)
- Android phone (initial test device: Xiaomi 12)
- USB cable only for the data connection
- Android USB debugging enabled
- Android Debug Bridge (ADB) on Windows

## Planned architecture

1. **Windows host**
   - Capture the desktop with the Windows Desktop Duplication API (DXGI).
   - Encode frames with a hardware H.264 encoder when available; provide a software fallback.
   - Send a low-latency framed H.264 stream over a local TCP socket.
2. **USB transport**
   - Use `adb reverse tcp:27183 tcp:27183` so the Android app can connect to the PC-side server through the USB ADB connection.
   - No Wi-Fi or internet connection is required for the video transport.
3. **Android receiver**
   - Connect to `127.0.0.1:27183`.
   - Decode H.264 with Android `MediaCodec` hardware decoding when supported.
   - Render video full-screen and expose connection and stream statistics.

## Performance goals

Selectable target modes: 30, 60, 90, and 120 frames per second. 120 FPS is a performance target, not a guarantee: actual displayed frame rate depends on the PC capture/encoder, USB/ADB throughput, Android decoder, thermal state, and the phone display refresh rate. The receiver should report measured FPS rather than claiming the selected target was achieved.

Initial quality presets:
- 720p: low bandwidth
- 1080p: balanced
- 1440p: high bandwidth (only when the host and phone can sustain it)

## Initial development milestones

- [ ] Define a versioned stream protocol and connection handshake.
- [ ] Build the Windows 10 DXGI capture and H.264 streaming host.
- [ ] Build the Android USB/ADB receiver and MediaCodec renderer.
- [ ] Add resolution/FPS controls and measured FPS/latency statistics.
- [ ] Test stability and sustained performance on Xiaomi 12.

## Important scope

This project is receive-only. It will not implement remote mouse, keyboard, touch injection, or screen control.

## Repository layout (planned)

```
USBMirror/
├── android/       # Android receiver app (Kotlin)
├── windows/       # Windows 10 capture/encoder/server (C++)
├── protocol/      # Stream protocol documentation and test vectors
└── README.md
```
