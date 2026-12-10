# USBMirror Extended Display Architecture

## Goal

Make a connected Android phone appear to Windows as a second monitor. The user selects **Extend these displays** in Windows and can move windows onto the phone. This is distinct from mirroring the primary desktop.

## Windows display integration

Use the Windows Indirect Display Driver model (IddCx) with a UMDF driver. The driver must:

- Create an indirect display adapter.
- Report monitor arrival when the USBMirror host establishes a phone session.
- Advertise only validated monitor modes (initially 1280x720@60 and 1920x1080@60; add 90/120 Hz only after end-to-end validation).
- Handle mode commits and swap-chain assignment/removal.
- Process frames from the IddCx swap chain and hand them to a user-mode encoding pipeline.
- Report monitor departure on disconnect and recover cleanly from sleep, restart, and USB unplug.

Microsoft's IddCx overview describes virtual monitors and USB-connected display devices as intended IDD scenarios. The official Windows Driver Samples repository contains an IndirectDisplay sample, but Microsoft explicitly describes that sample as a starting point with production TODOs; it is not a ready-made production driver.

## Data path

Windows compositor
  -> IddCx indirect display swap chain
  -> USBMirror user-mode frame processor
  -> low-latency video encoder
  -> USB-only transport
  -> Android MediaCodec decoder
  -> Android display surface

The existing DXGI Desktop Duplication capture path must not be used as the source for the extended monitor. It captures an existing display and therefore cannot create a new Windows desktop target.

## USB connection policy

- User-visible connection method: plug in USB and connect automatically (or one clear Connect button).
- Do not ask the user to enter an IP address, hostname, or port.
- ADB reverse may be used temporarily during development because it carries data over the USB debugging connection. It is not Wi-Fi and does not require internet, but it is still an ADB/TCP implementation detail.
- Direct USB transport is a separate engineering task; choose it only after validating Android USB role/accessory support across target devices.
- Never claim USB only if the implementation silently falls back to Wi-Fi or LAN.

## 120 Hz policy

The Windows driver can advertise a 120 Hz mode only if the driver and host pipeline support its timing. The product should expose 30/60/90/120 options only when available, and report measured displayed FPS separately from the selected refresh rate. Do not promise 120 FPS until sustained end-to-end tests confirm it.

## Security and installation

The IDD is a Windows driver, not just an EXE. Driver development needs the Windows Driver Kit and compatible Visual Studio build components. Installation requires administrator consent, and release distribution needs a valid signing strategy. Do not enable test-signing or disable driver signature enforcement automatically. Provide a documented uninstall and recovery route.

## Milestones

1. Build and install an unmodified Microsoft IDD sample in a controlled Windows test environment; verify Windows enumerates a virtual monitor.
2. Customize monitor identity and plug/unplug lifecycle for USBMirror.
3. Implement swap-chain frame handoff to a separate user-mode host.
4. Implement USB transport and Android decoding.
5. Verify Extend mode, cursor/window movement, hot unplug, sleep/resume, and recovery.
6. Measure latency and sustained 60/90/120 Hz; advertise only validated modes.
