# USBMirror IddCx driver baseline

## What is in this folder

This folder vendors the Microsoft Windows Driver Samples IndirectDisplay/IddSample baseline and its MS-PL license notice. The source is retained as a reference baseline; it is not yet a USBMirror production driver.

## USBMirror changes made on 2026-12-10

- Added the missing companion-app Visual Studio filters file and Microsoft's upstream IndirectDisplay README.
- Changed the software-device hardware/compatible ID and INF device identity from the sample name to `USBMirrorIdd`, keeping the INF and `SwDeviceCreate` identifiers aligned. The Windows host now creates and closes this software device itself; it no longer relies on the separate sample console app to start the monitor.
- Changed the reported virtual monitor to a single EDID-less display. Removed the Microsoft sample Dell/Lenovo EDID byte blocks and their vendor-specific mode tables from `Driver.cpp`; the EDID parse callback now rejects EDID input, while the EDID-less default-mode callback supplies the conservative USBMirror modes.
- Restricted both the EDID-less default mode list and the IddCx target-mode list to 1920x1080@60, 1280x720@60, and 1024x768@60. Removed the sample's remaining 90/144 Hz target modes.
- Added `USBMirrorFrameBridge.h`, a fixed-layout shared-memory frame mailbox with a sequence counter and frame-ready event.
- Replaced the IddCx sample's frame-discard TODO with a GPU-to-staging copy and BGRA frame publication to that mailbox.
- Changed the Windows host to create the software display device, read the mailbox, convert BGRA to NV12, and feed the existing H.264 encoder. It now waits for a first virtual-display frame before configuring the encoder. CMake links the Windows Software Device API (`swdevice.lib`).
- Restricted the host TCP listener to loopback; the existing `adb reverse` development tunnel can carry that traffic over USB without exposing the listener on the LAN.

The Windows host target previously compiled in GitHub Actions after adding the Software Device API link. A dedicated `.github/workflows/iddcx-driver.yml` workflow has now been added on the Microsoft-documented `windows-2025-vs2026` runner to build `IddSampleDriver.sln` with MSBuild/WDK (Release x64). Its first run must complete successfully before the IddCx driver build can be called successful. This CI build does not install the driver or prove the runtime frame path works. The mailbox is a first functional handoff prototype, not yet a production-safe high-throughput ring buffer.

## What the Microsoft sample currently does

- Implements a UMDF IddCx indirect display driver.
- Enumerates a sample monitor when the software device enters the started/D0 state.
- Demonstrates monitor mode callbacks and the IddCx swap-chain processing loop.
- The sample swap-chain loop intentionally does not encode, copy, or transmit frame contents; it releases each acquired frame and reports processing completion.
- The companion sample application creates a software device using SwDeviceCreate and keeps it alive until the user exits.

## USBMirror work still required

1. Complete review of INF metadata, monitor descriptors, and a stable USBMirror monitor identity. The current EDID-less setup is a conservative first step, not a finished monitor descriptor.
2. Implement a safe user-mode host/service lifecycle that creates and removes the software device only while a supported USB phone session exists.
3. Verify shared-memory object creation/access across the UMDF host and interactive user session, then harden the new shared-memory handoff: add robust cross-session access control, multi-buffer/ring-buffer backpressure, format fallback, mode-change handling, and performance measurements. The current single-frame BGRA mailbox uses a staging readback and may block the swap-chain thread; it is a prototype, not the final high-performance design.
4. Validate the new host path from the shared frame mailbox through H.264 encoding and the USB-forwarded loopback socket. The legacy DXGI Desktop Duplication path captures the primary monitor and is no longer used by the current host source.
5. Implement negotiated mode handling and validate the initial 60 Hz modes end to end; do not advertise 90/120 Hz until the full path has measured sustainable throughput.
6. Implement phone discovery/connection, unplug/replug, host crash recovery, sleep/resume, and explicit cleanup.
7. Produce a signed driver package and a tested install/uninstall/recovery flow. Never disable Windows driver-signature enforcement automatically.

## Build prerequisites

Build on a Windows machine with a compatible Visual Studio C++ toolchain, Windows Driver Kit (WDK), Windows SDK, and IddCx/UMDF components. The Windows Server job in the existing GitHub Actions workflow compiles only `windows/src/main.cpp`. The dedicated IddCx workflow now targets a Windows 2025 + Visual Studio 2026 GitHub-hosted runner, following Microsoft's published driver-build guidance; verify the workflow's actual result and logs before claiming driver build success.

## Legal and attribution

The sample source is from Microsoft's `Windows-driver-samples` repository. The Microsoft Public License text is included at `MICROSOFT-MSPL-LICENSE.txt`. Preserve the original copyright headers and license notices in derived files.
