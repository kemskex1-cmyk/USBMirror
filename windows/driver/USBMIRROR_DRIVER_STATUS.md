# USBMirror IddCx driver baseline

## What is in this folder

This folder vendors the Microsoft Windows Driver Samples IndirectDisplay/IddSample baseline and its MS-PL license notice. The source is retained as a reference baseline; it is not yet a USBMirror production driver.

## What the Microsoft sample currently does

- Implements a UMDF IddCx indirect display driver.
- Enumerates a sample monitor when the software device enters the started/D0 state.
- Demonstrates monitor mode callbacks and the IddCx swap-chain processing loop.
- The sample swap-chain loop intentionally does not encode, copy, or transmit frame contents; it releases each acquired frame and reports processing completion.
- The companion sample application creates a software device using SwDeviceCreate and keeps it alive until the user exits.

## USBMirror work still required

1. Replace sample device identity, INF metadata, EDID, and monitor descriptors with USBMirror-specific values.
2. Implement a safe user-mode host/service lifecycle that creates and removes the software device only while a supported USB phone session exists.
3. Add a frame handoff from the IddCx swap-chain processor to the USBMirror host. The driver processing loop must remain responsive and must not block on USB writes or video encoding.
4. Connect the frame handoff to the existing encoder and a USB-only transport. The legacy DXGI Desktop Duplication path captures the primary monitor and must not be used for the extended-display content.
5. Implement negotiated mode handling. Begin with validated 60 Hz modes; do not advertise 90/120 Hz until the full path has measured sustainable throughput.
6. Implement phone discovery/connection, unplug/replug, host crash recovery, sleep/resume, and explicit cleanup.
7. Produce a signed driver package and a tested install/uninstall/recovery flow. Never disable Windows driver-signature enforcement automatically.

## Build prerequisites

Build on a Windows machine with a compatible Visual Studio C++ toolchain, Windows Driver Kit (WDK), Windows SDK, and IddCx/UMDF components. The current Android/Windows application GitHub Actions workflow is not evidence that this driver builds. A dedicated driver build must be configured and run on a suitable Windows + WDK environment before claiming build success.

## Legal and attribution

The sample source is from Microsoft's `Windows-driver-samples` repository. The Microsoft Public License text is included at `MICROSOFT-MSPL-LICENSE.txt`. Preserve the original copyright headers and license notices in derived files.
