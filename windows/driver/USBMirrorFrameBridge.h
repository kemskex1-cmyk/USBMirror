#pragma once
#include <windows.h>
#include <cstdint>

// Shared-memory ABI between the USBMirror IddCx swap-chain producer and the
// Windows USBMirror transport host. Keep fields fixed-width and 8-byte aligned.
namespace USBMirrorBridge {
static constexpr wchar_t MappingName[] = L"Global\\USBMirrorFrameBuffer";
static constexpr wchar_t EventName[] = L"Global\\USBMirrorFrameReady";
static constexpr uint32_t Magic = 0x524D5355; // "USMR" little-endian
static constexpr uint32_t Version = 1;
static constexpr uint32_t MaxWidth = 3840;
static constexpr uint32_t MaxHeight = 2160;
static constexpr uint64_t MaxFrameBytes =
    static_cast<uint64_t>(MaxWidth) * MaxHeight * 4;

struct alignas(8) Header {
    uint32_t magic;
    uint32_t version;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t dxgiFormat;
    uint64_t frameBytes;
    volatile LONG64 sequence; // odd while writing; even when stable
};

static constexpr SIZE_T MappingBytes =
    sizeof(Header) + static_cast<SIZE_T>(MaxFrameBytes);
}
