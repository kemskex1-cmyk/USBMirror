# USBMirror

USBMirror is intended to turn an Android phone into a **real extended Windows display** over a USB cable. The phone must appear in Windows Display Settings as a second monitor; users should be able to choose **Extend these displays** and move windows onto the phone.

> Project status: the Windows host now has an initial IddCx software-device startup path and a shared-memory frame consumer. The driver source publishes swap-chain frames, but the UMDF driver has not yet been built, installed, or tested. This is **not yet a working second monitor**.

## Product requirements

- USB cable is the only transport; no Wi-Fi or internet is required.
- No IP address, port, or network setup should be exposed to the user.
- Windows detects a virtual/indirect monitor while the phone is connected.
- The phone is a true extended desktop, not a duplicate of the primary monitor.
- The Windows display mode list should offer supported resolutions and refresh rates up to 120 Hz where the PC, driver, USB link, Android decoder, and phone panel can sustain them.
- Mouse and keyboard remain handled by Windows desktop input routing; moving the pointer onto the extended display should work as it does with a normal second monitor.
- Disconnecting USB should remove the virtual monitor cleanly.

## Target architecture

1. **Windows indirect display driver**
   - Implement a Windows Indirect Display Driver (IDD) using IddCx/UMDF.
   - Report a monitor to Windows, advertise validated display modes, and receive the desktop image frames from the IDD swap chain.
   - The driver is responsible for PnP, power, monitor arrival/departure, mode changes, and safe frame handoff.
2. **Windows user-mode host**
   - Receive frames from the IDD pipeline, encode them (hardware H.264/HEVC where supported, with a tested fallback), and send them to the connected phone.
   - Keep connection setup and transport details out of the user-facing UI.
3. **USB transport**
   - Use a USB data channel only. ADB forwarding may be used as an initial development transport, but its TCP endpoint is an implementation detail and must not require users to type IP addresses or ports.
   - A later direct USB transport can replace ADB if it can be implemented reliably across supported Android devices and Windows versions.
4. **Android receiver**
   - Decode the incoming stream with MediaCodec and render to the phone display at the negotiated mode.
   - Show connection state, selected resolution/refresh rate, measured FPS, and latency.
   - Provide a simple connect/disconnect experience; no manual network settings.

## Refresh rate and performance

- Target selectable modes: 30, 60, 90, and 120 Hz/FPS, but only advertise modes that the complete pipeline can actually sustain.
- A 120 Hz mode in Windows is not proof of 120 unique decoded frames per second. Measure capture, encode, USB transport, decode, presentation, and panel refresh independently.
- Actual performance depends on the PC/GPU, encoder, USB controller/cable, Android SoC/decoder, thermal state, and phone panel.
- Begin with a stable 60 Hz mode, then validate 90 Hz and 120 Hz end-to-end before enabling them by default.

## Development phases

1. Complete and validate the adapted IddCx indirect display driver based on Microsoft's Windows Driver Samples.
2. Build monitor enumeration, plug/unplug, 60 Hz mode negotiation, and a reliable swap-chain frame pipeline.
3. Harden the current shared-memory handoff, then validate the user-mode host, H.264 encoder, and USB-only transport.
4. Update the Android app for negotiated modes, robust decoding, measured FPS, and latency.
5. Test extended desktop behavior and sustained 60/90/120 Hz on the target PC and Android device.
6. Package the driver with an appropriate signing/install path and a safe uninstall/recovery procedure.

## Important installation constraint

A real Windows display driver is not an ordinary desktop EXE. Development and installation require the Windows Driver Kit/toolchain and administrator approval. Production distribution requires an appropriate driver-signing path. The project must not silently enable test-signing or weaken Windows security settings.

## Current implementation snapshot

- `windows/src/main.cpp` now creates the USBMirror software display device through `SwDeviceCreate`, waits for the IddCx frame bridge, converts BGRA frames to NV12, and feeds the existing H.264 encoder.
- `windows/driver/IddSampleDriver/Driver.cpp` reports one EDID-less indirect-wired monitor, limits advertised modes to 60 Hz, and copies swap-chain frames into a shared-memory mailbox.
- The host TCP listener is bound to loopback; the current development transport still uses `adb reverse` over USB.
- The Windows host and Android APK have passed their GitHub Actions compile jobs. The UMDF IddCx driver has **not** yet been built with WDK, installed, or runtime-tested. Shared-memory access permissions and sustained frame performance still need validation.

The earlier DXGI Desktop Duplication path was removed from the current host capture flow. Do not describe the project as a working extended monitor until the driver is built, installed, and verified in Windows Display Settings.
