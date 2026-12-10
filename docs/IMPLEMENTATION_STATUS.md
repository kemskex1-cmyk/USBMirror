# USBMirror implementation status

Updated: 2026-12-10

## Product definition
USBMirror is a USB-connected **Windows extended display**. Android must be enumerated by Windows as a second monitor. The user must be able to select Extend these displays and move windows between displays. A mirrored copy of the primary desktop does not satisfy the requirement.

## Current repository status

| Component | Status | Notes |
|---|---|---|
| Android receiver | Prototype | Receives H.264 stream; not yet connected to a virtual monitor pipeline. |
| Windows capture/encoder EXE | Legacy prototype | Captures the primary display using DXGI Desktop Duplication. It cannot create an extended desktop target. |
| IddCx virtual display driver | Not implemented | Required before Windows can expose USBMirror as a second monitor. |
| USB transport | Development-only ADB reverse | Traffic goes through the USB debugging connection; local TCP is an internal implementation detail. Not a direct USB protocol implementation. |
| 120 Hz | Not validated | Must measure sustained capture-to-panel presentation; do not advertise as supported yet. |
| App/program artwork | Not requested | Do not add decorative logos, icons, splash art, or promotional images. Keep the UI functional and plain. |

## Required engineering order

1. Integrate the Microsoft IddCx Indirect Display sample and preserve its MS-PL license/attribution.
2. Build and validate driver installation and monitor enumeration on a test Windows machine.
3. Customize monitor modes and plug/unplug lifecycle for USBMirror.
4. Consume IddCx swap-chain frames in the USBMirror user-mode host. Do not capture the primary display as the source.
5. Connect the frame path to the encoder and USB transport.
6. Add Android mode negotiation and low-latency decoding/presentation.
7. Test Extend mode, cursor/window movement, disconnect, reconnect, sleep/resume, and error recovery.
8. Enable 30/60/90/120 Hz modes only after measuring end-to-end performance on the target PC and phone.

## Safety and release requirements

- Do not automatically disable Windows driver signature enforcement or enable test-signing.
- Do not install an unsigned driver silently. Driver installation must be explicit and administrator-approved.
- Provide a tested uninstall/recovery route before asking users to install a driver.
- A successful CI compile is not proof that Windows installed the driver or that a phone displayed the extended desktop.
- Keep all connection details out of the user-facing app. No user-entered IP address, port, Wi-Fi, or internet requirement.
