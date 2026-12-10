# USBMirror implementation status

Updated: 2026-12-10

## Product definition
USBMirror is a USB-connected **Windows extended display**. Android must be enumerated by Windows as a second monitor. The user must be able to select Extend these displays and move windows between displays. A mirrored copy of the primary desktop does not satisfy the requirement.

## Current repository status

| Component | Status | Notes |
|---|---|---|
| Android receiver | Prototype | H.264 receiver exists; end-to-end virtual-display stream is not yet runtime-tested. |
| Windows host EXE | Initial integration | Creates the USBMirror software device, waits for the IddCx shared-memory frame bridge, converts BGRA to NV12, and passes frames to the H.264 encoder. |
| IddCx virtual display driver | Adapted source; WDK build pending | Based on Microsoft's sample. Reports one EDID-less indirect-wired monitor and advertises only 60 Hz modes. Driver has not been built, installed, or tested. |
| Frame handoff | Prototype | IddCx swap-chain processing copies frames into a shared-memory mailbox. Access control, race/backpressure behavior, and performance require validation. |
| USB transport | Development-only ADB reverse | Traffic goes through the USB debugging connection; local TCP is an internal implementation detail. Not a direct USB protocol implementation. |
| 120 Hz | Disabled | Driver target modes and host FPS are currently capped at 60 pending full validation. |
| App/program artwork | Not requested | Do not add decorative logos, icons, splash art, or promotional images. Keep the UI functional and plain. |

## Required engineering order

1. Build the adapted IddCx driver with a compatible Windows Driver Kit and resolve any WDK compile/package issues.
2. Install the driver explicitly on a test Windows machine and validate that the USBMirror software device creates a monitor in Display Settings.
3. Validate the current shared-memory frame bridge, including cross-session permissions, frame consistency, mode changes, and backpressure.
4. Validate the Windows host path from IddCx swap-chain frames through NV12 conversion, H.264 encoding, and the USB-forwarded loopback transport. Do not capture the primary display as the source.
6. Add Android mode negotiation and low-latency decoding/presentation.
7. Test Extend mode, cursor/window movement, disconnect, reconnect, sleep/resume, and error recovery.
8. Enable 30/60/90/120 Hz modes only after measuring end-to-end performance on the target PC and phone.

## Safety and release requirements

- Do not automatically disable Windows driver signature enforcement or enable test-signing.
- Do not install an unsigned driver silently. Driver installation must be explicit and administrator-approved.
- Provide a tested uninstall/recovery route before asking users to install a driver.
- A successful Windows host CI compile is not proof that the separate UMDF IddCx driver built, Windows installed the driver, or a phone displayed the extended desktop.
- Keep all connection details out of the user-facing app. No user-entered IP address, port, Wi-Fi, or internet requirement.
