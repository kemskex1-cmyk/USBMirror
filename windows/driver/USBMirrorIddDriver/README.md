# USBMirror IddCx UMDF Driver

This is a fresh USBMirror-named IddCx indirect display driver project. The driver project is based on Microsoft's official Windows Driver Samples IddSample implementation and retains its UMDF/IddCx lifecycle and Direct3D swap-chain processing structure.

## Initial behavior

- Registers one software-created indirect display adapter.
- Reports one EDID-less virtual monitor.
- Reports conservative 60 Hz modes only: 1920x1080, 1280x720, and 1024x768.
- Uses the USBMirror software-device hardware ID `USBMirrorIdd`, matching the Windows host's `SwDeviceCreate` call.
- Accepts IddCx swap-chain buffers and completes frame processing. Frame export/encoding into the USB transport is not yet connected in this driver revision.

## Build

Open `USBMirrorIddDriver.sln` in Visual Studio with a compatible Windows Driver Kit (WDK) and the Windows UMDF/IddCx build components installed. Build **Release | x64**.

The output is not a production-ready or signed driver. Before installing on a normal PC, the package needs WDK validation, INF/catalog generation, signing, and an end-to-end test on a separate Windows test installation. Do not enable test-signing or install an unsigned driver on the user's primary system as a shortcut.

## Upstream and licensing

The original driver implementation is adapted from Microsoft's [Indirect Display Driver Sample](https://github.com/microsoft/Windows-driver-samples/tree/main/video/IndirectDisplay). Microsoft describes that sample as a basic IddCx implementation and explicitly calls out production TODOs, especially in swap-chain processing and device capabilities. See the [IddCx model overview](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/indirect-display-driver-model-overview).

The original Microsoft sample portions remain under the Microsoft Public License (MS-PL); see [LICENSE-MICROSOFT-MSPL.txt](../LICENSE-MICROSOFT-MSPL.txt).
