#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <swdevice.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mferror.h>
#include <codecapi.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "../driver/USBMirrorFrameBridge.h"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

using Microsoft::WRL::ComPtr;
static constexpr unsigned short PORT = 27183;
static constexpr size_t MAX_PACKET = 16 * 1024 * 1024;

static bool sendAll(SOCKET s, const uint8_t* data, size_t size) {
    while (size) {
        int chunk = static_cast<int>((std::min)(size, static_cast<size_t>(1 << 20)));
        int sent = send(s, reinterpret_cast<const char*>(data), chunk, 0);
        if (sent <= 0) return false;
        data += sent;
        size -= static_cast<size_t>(sent);
    }
    return true;
}

static bool sendPacket(SOCKET s, uint8_t type, const uint8_t* payload, size_t length) {
    if (length > MAX_PACKET) return false;
    uint8_t header[12] = {'U','S','M','R',1,type,0,0,
        static_cast<uint8_t>((length >> 24) & 255),
        static_cast<uint8_t>((length >> 16) & 255),
        static_cast<uint8_t>((length >> 8) & 255),
        static_cast<uint8_t>(length & 255)};
    return sendAll(s, header, sizeof(header)) && (!length || sendAll(s, payload, length));
}

static void bgraToNv12(const uint8_t* src, uint8_t* dst, int width, int height, int pitch) {
    uint8_t* yPlane = dst;
    uint8_t* uvPlane = dst + static_cast<size_t>(width) * height;
    for (int y = 0; y < height; ++y) {
        const uint8_t* row = src + static_cast<size_t>(y) * pitch;
        for (int x = 0; x < width; ++x) {
            int b = row[x * 4 + 0], g = row[x * 4 + 1], r = row[x * 4 + 2];
            int yy = ((66*r + 129*g + 25*b + 128) >> 8) + 16;
            yPlane[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>((std::clamp)(yy, 0, 255));
        }
    }
    for (int y = 0; y < height; y += 2) {
        const uint8_t* row0 = src + static_cast<size_t>(y) * pitch;
        const uint8_t* row1 = src + static_cast<size_t>((std::min)(y + 1, height - 1)) * pitch;
        for (int x = 0; x < width; x += 2) {
            int r=0,g=0,b=0;
            for (int dy=0; dy<2; ++dy) for (int dx=0; dx<2; ++dx) {
                const uint8_t* p = (dy ? row1 : row0) + (x + dx) * 4;
                b += p[0]; g += p[1]; r += p[2];
            }
            r/=4; g/=4; b/=4;
            int u = ((-38*r - 74*g + 112*b + 128) >> 8) + 128;
            int v = ((112*r - 94*g - 18*b + 128) >> 8) + 128;
            size_t at = static_cast<size_t>(y/2) * width + x;
            uvPlane[at] = static_cast<uint8_t>((std::clamp)(u, 0, 255));
            uvPlane[at+1] = static_cast<uint8_t>((std::clamp)(v, 0, 255));
        }
    }
}

struct USBMirrorSwDeviceCallbackState {
    HANDLE eventHandle = nullptr;
    HRESULT result = E_PENDING;
    volatile LONG references = 2; // caller + asynchronous SwDeviceCreate callback
};

static VOID WINAPI USBMirrorSwDeviceCreated(
    HSWDEVICE,
    HRESULT result,
    PVOID context,
    PCWSTR)
{
    auto* state = static_cast<USBMirrorSwDeviceCallbackState*>(context);
    state->result = result;
    SetEvent(state->eventHandle);
    if (InterlockedDecrement(&state->references) == 0) {
        CloseHandle(state->eventHandle);
        delete state;
    }
}

class USBMirrorVirtualDisplay {
    HSWDEVICE device = nullptr;
public:
    bool start() {
        auto* callbackState = new USBMirrorSwDeviceCallbackState();
        callbackState->eventHandle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!callbackState->eventHandle) {
            delete callbackState;
            std::cerr << "Could not create virtual-display startup event.\\n";
            return false;
        }

        SW_DEVICE_CREATE_INFO info{};
        info.cbSize = sizeof(info);
        info.pszInstanceId = L"USBMirrorIdd";
        info.pszzHardwareIds = L"USBMirrorIdd\\0\\0";
        info.pszzCompatibleIds = L"USBMirrorIdd\\0\\0";
        info.pszDeviceDescription = L"USBMirror Virtual Display";
        info.CapabilityFlags = SWDeviceCapabilitiesRemovable |
                               SWDeviceCapabilitiesSilentInstall |
                               SWDeviceCapabilitiesDriverRequired;

        HRESULT hr = SwDeviceCreate(
            L"USBMirrorIdd",
            L"HTREE\\ROOT\\0",
            &info,
            0,
            nullptr,
            USBMirrorSwDeviceCreated,
            callbackState,
            &device);

        if (FAILED(hr)) {
            // SwDeviceCreate did not accept the request, so no callback owns
            // the second reference.
            InterlockedDecrement(&callbackState->references);
            if (InterlockedDecrement(&callbackState->references) == 0) {
                CloseHandle(callbackState->eventHandle);
                delete callbackState;
            }
            std::cerr << "SwDeviceCreate failed: 0x" << std::hex << hr << "\\n";
            return false;
        }

        DWORD wait = WaitForSingleObject(callbackState->eventHandle, 15000);
        HRESULT createResult = callbackState->result;
        if (InterlockedDecrement(&callbackState->references) == 0) {
            CloseHandle(callbackState->eventHandle);
            delete callbackState;
        }

        if (wait != WAIT_OBJECT_0 || FAILED(createResult)) {
            std::cerr << "Windows did not finish creating the USBMirror virtual device. ";
            if (wait == WAIT_OBJECT_0)
                std::cerr << "Device creation status: 0x" << std::hex << createResult;
            else
                std::cerr << "Timed out waiting for Plug and Play.";
            std::cerr << "\\n";
            stop();
            return false;
        }

        std::cout << "USBMirror virtual display device created. Waiting for IddCx frames...\\n";
        return true;
    }

    void stop() {
        if (device) {
            SwDeviceClose(device);
            device = nullptr;
        }
    }

    ~USBMirrorVirtualDisplay() { stop(); }
};

class SharedFrameCapture {
    HANDLE mapping = nullptr;
    HANDLE frameEvent = nullptr;
    USBMirrorBridge::Header* header = nullptr;
    std::vector<uint8_t> bgra;
public:
    int width = 0, height = 0;

    bool init() {
        // The IddCx driver creates these objects when Windows activates the
        // virtual monitor and assigns its swap chain.
        for (int attempt = 0; attempt < 150; ++attempt) {
            mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, USBMirrorBridge::MappingName);
            if (mapping) {
                header = static_cast<USBMirrorBridge::Header*>(
                    MapViewOfFile(mapping, FILE_MAP_READ, 0, 0,
                                  USBMirrorBridge::MappingBytes));
                if (header) {
                    frameEvent = OpenEventW(SYNCHRONIZE, FALSE, USBMirrorBridge::EventName);
                    if (frameEvent) break;
                    UnmapViewOfFile(header); header = nullptr;
                }
                CloseHandle(mapping); mapping = nullptr;
            }
            Sleep(200);
        }
        if (!header || !frameEvent) {
            std::cerr << "USBMirror virtual-display frame bridge was not found. "
                         "Start the USBMirror virtual display and set Windows to Extend.\n";
            return false;
        }
        std::cout << "Connected to USBMirror virtual display frame bridge.\n";
        return true;
    }

    bool nextFrame(std::vector<uint8_t>& nv12, UINT timeoutMs) {
        if (WaitForSingleObject(frameEvent, timeoutMs) != WAIT_OBJECT_0)
            return false;

        for (int retry = 0; retry < 4; ++retry) {
            const LONG64 before = InterlockedCompareExchange64(
                const_cast<volatile LONG64*>(&header->sequence), 0, 0);
            if (before == 0 || (before & 1)) { YieldProcessor(); continue; }

            const uint32_t w = header->width;
            const uint32_t h = header->height;
            const uint32_t stride = header->stride;
            const uint64_t bytes = header->frameBytes;
            if (header->magic != USBMirrorBridge::Magic ||
                header->version != USBMirrorBridge::Version ||
                w == 0 || h == 0 || w > USBMirrorBridge::MaxWidth ||
                h > USBMirrorBridge::MaxHeight || stride < w * 4 ||
                bytes != static_cast<uint64_t>(stride) * h ||
                bytes > USBMirrorBridge::MaxFrameBytes)
                return false;

            bgra.resize(static_cast<size_t>(bytes));
            const BYTE* source = reinterpret_cast<const BYTE*>(header + 1);
            memcpy(bgra.data(), source, static_cast<size_t>(bytes));
            MemoryBarrier();
            const LONG64 after = InterlockedCompareExchange64(
                const_cast<volatile LONG64*>(&header->sequence), 0, 0);
            if (before != after || (after & 1)) continue;

            width = static_cast<int>(w);
            height = static_cast<int>(h);
            if ((width & 1) || (height & 1)) return false;
            nv12.resize(static_cast<size_t>(width) * height * 3 / 2);
            bgraToNv12(bgra.data(), nv12.data(), width, height, static_cast<int>(stride));
            return true;
        }
        return false;
    }

    ~SharedFrameCapture() {
        if (frameEvent) CloseHandle(frameEvent);
        if (header) UnmapViewOfFile(header);
        if (mapping) CloseHandle(mapping);
    }
};

class H264Encoder {
    ComPtr<IMFTransform> transform;
    DWORD outputStream = 0;
    bool providesSamples = false;
    LONGLONG frameDuration = 0;
public:
    bool init(int width, int height, int fps, int bitrate) {
        frameDuration = 10'000'000LL / fps;
        MFT_REGISTER_TYPE_INFO outputInfo{MFMediaType_Video, MFVideoFormat_H264};
        IMFActivate** activations = nullptr;
        UINT32 count = 0;
        HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
            MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,
            nullptr, &outputInfo, &activations, &count);
        if (FAILED(hr) || count == 0) {
            if (activations) { for (UINT32 i=0;i<count;i++) activations[i]->Release(); CoTaskMemFree(activations); }
            activations = nullptr; count = 0;
            hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
                MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_LOCALMFT,
                nullptr, &outputInfo, &activations, &count);
        }
        if (FAILED(hr) || count == 0) {
            std::cerr << "No Windows H.264 encoder was found. Install a supported H.264 video encoder.\n";
            return false;
        }
        ComPtr<IMFMediaType> inType;
        hr = MFCreateMediaType(&inType);
        if (FAILED(hr)) { std::cerr << "MFCreateMediaType(input) failed.\\n"; return false; }
        inType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        inType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        MFSetAttributeSize(inType.Get(), MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(inType.Get(), MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(inType.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        inType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);

        ComPtr<IMFMediaType> outType;
        hr = MFCreateMediaType(&outType);
        if (FAILED(hr)) { std::cerr << "MFCreateMediaType(output) failed.\\n"; return false; }
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        MFSetAttributeSize(outType.Get(), MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(outType.Get(), MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(outType.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        outType->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
        outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);

        // Try every enumerated encoder instead of failing on the first hardware
        // encoder. Some drivers advertise H.264 but reject NV12 for a given mode.
        HRESULT lastInputError = E_FAIL;
        HRESULT lastOutputError = E_FAIL;
        for (UINT32 i = 0; i < count && !transform; ++i) {
            ComPtr<IMFTransform> candidate;
            if (FAILED(activations[i]->ActivateObject(IID_PPV_ARGS(&candidate)))) continue;

            // MFT drivers disagree on negotiation order. Try both orders:
            // output-first is required by several Windows H.264 encoders.
            HRESULT outputHr = candidate->SetOutputType(0, outType.Get(), 0);
            HRESULT inputHr = FAILED(outputHr) ? outputHr : candidate->SetInputType(0, inType.Get(), 0);
            if (SUCCEEDED(outputHr) && SUCCEEDED(inputHr)) {
                transform = candidate;
                break;
            }
            lastOutputError = outputHr;
            lastInputError = inputHr;

            // Reset the candidate's partial negotiation before trying input-first.
            candidate->SetInputType(0, nullptr, 0);
            candidate->SetOutputType(0, nullptr, 0);
            inputHr = candidate->SetInputType(0, inType.Get(), 0);
            outputHr = FAILED(inputHr) ? inputHr : candidate->SetOutputType(0, outType.Get(), 0);
            if (SUCCEEDED(inputHr) && SUCCEEDED(outputHr)) {
                transform = candidate;
                break;
            }
            lastInputError = inputHr;
            lastOutputError = outputHr;
        }
        for (UINT32 i = 0; i < count; ++i) activations[i]->Release();
        CoTaskMemFree(activations);

        // If hardware encoders were present but incompatible, try the Windows
        // synchronous/local H.264 encoder as a fallback.
        if (!transform) {
            std::cerr << "Hardware H.264 encoders rejected this mode (input="
                      << std::hex << lastInputError << ", output=" << lastOutputError
                      << "). Trying software encoder...\\n";
            activations = nullptr;
            count = 0;
            hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
                MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_LOCALMFT,
                nullptr, &outputInfo, &activations, &count);
            if (SUCCEEDED(hr) && count > 0) {
                for (UINT32 i = 0; i < count && !transform; ++i) {
                    ComPtr<IMFTransform> candidate;
                    if (FAILED(activations[i]->ActivateObject(IID_PPV_ARGS(&candidate)))) continue;
                    // Software MFTs also vary in negotiation order.
                    HRESULT outputHr = candidate->SetOutputType(0, outType.Get(), 0);
                    HRESULT inputHr = FAILED(outputHr) ? outputHr : candidate->SetInputType(0, inType.Get(), 0);
                    if (SUCCEEDED(outputHr) && SUCCEEDED(inputHr)) {
                        transform = candidate;
                        break;
                    }
                    lastOutputError = outputHr;
                    lastInputError = inputHr;
                    candidate->SetInputType(0, nullptr, 0);
                    candidate->SetOutputType(0, nullptr, 0);
                    inputHr = candidate->SetInputType(0, inType.Get(), 0);
                    outputHr = FAILED(inputHr) ? inputHr : candidate->SetOutputType(0, outType.Get(), 0);
                    if (SUCCEEDED(inputHr) && SUCCEEDED(outputHr)) {
                        transform = candidate;
                        break;
                    }
                    lastInputError = inputHr;
                    lastOutputError = outputHr;
                }
                for (UINT32 i = 0; i < count; ++i) activations[i]->Release();
                CoTaskMemFree(activations);
            }
        }
        if (!transform) {
            std::cerr << "No H.264 encoder accepts NV12 " << width << "x" << height
                      << " at " << fps << " FPS. Last errors: input=" << std::hex
                      << lastInputError << ", output=" << lastOutputError << "\\n";
            return false;
        }

        MFT_OUTPUT_STREAM_INFO streamInfo{};
        transform->GetOutputStreamInfo(0, &streamInfo);
        outputStream = 0;
        providesSamples = (streamInfo.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) != 0;
        transform->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
        transform->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
        return true;
    }

    bool encode(const std::vector<uint8_t>& frame, LONGLONG timestamp, std::vector<std::vector<uint8_t>>& packets) {
        ComPtr<IMFSample> sample;
        ComPtr<IMFMediaBuffer> buffer;
        HRESULT hr = MFCreateSample(&sample);
        if (FAILED(hr)) return false;
        hr = MFCreateMemoryBuffer(static_cast<DWORD>(frame.size()), &buffer);
        if (FAILED(hr)) return false;
        BYTE* dst = nullptr; DWORD maxLen=0, current=0;
        buffer->Lock(&dst, &maxLen, &current);
        memcpy(dst, frame.data(), frame.size());
        buffer->Unlock();
        buffer->SetCurrentLength(static_cast<DWORD>(frame.size()));
        sample->AddBuffer(buffer.Get());
        sample->SetSampleTime(timestamp);
        sample->SetSampleDuration(frameDuration);
        hr = transform->ProcessInput(0, sample.Get(), 0);
        if (hr == MF_E_NOTACCEPTING) {
            if (!drain(packets)) return false;
            hr = transform->ProcessInput(0, sample.Get(), 0);
        }
        if (FAILED(hr)) return false;
        return drain(packets);
    }

    bool drain(std::vector<std::vector<uint8_t>>& packets) {
        for (int tries=0; tries<8; ++tries) {
            MFT_OUTPUT_DATA_BUFFER output{};
            output.dwStreamID = outputStream;
            ComPtr<IMFSample> outSample;
            if (!providesSamples) {
                ComPtr<IMFMediaBuffer> outBuffer;
                if (FAILED(MFCreateMemoryBuffer(8 * 1024 * 1024, &outBuffer)) ||
                    FAILED(MFCreateSample(&outSample)) ||
                    FAILED(outSample->AddBuffer(outBuffer.Get()))) return false;
                output.pSample = outSample.Get();
            }
            DWORD status = 0;
            HRESULT hr = transform->ProcessOutput(0, 1, &output, &status);
            if (output.pEvents) output.pEvents->Release();
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return true;
            if (hr == MF_E_TRANSFORM_STREAM_CHANGE) return false;
            if (FAILED(hr)) { std::cerr << "Encoder ProcessOutput failed: " << std::hex << hr << "\n"; return false; }
            IMFSample* produced = output.pSample ? output.pSample : outSample.Get();
            if (produced) {
                ComPtr<IMFMediaBuffer> contiguous;
                if (SUCCEEDED(produced->ConvertToContiguousBuffer(&contiguous))) {
                    BYTE* bytes=nullptr; DWORD maxLen=0, len=0;
                    if (SUCCEEDED(contiguous->Lock(&bytes, &maxLen, &len))) {
                        if (len > 0 && len <= MAX_PACKET) packets.emplace_back(bytes, bytes + len);
                        contiguous->Unlock();
                    }
                }
            }
            if (output.pSample && output.pSample != outSample.Get()) output.pSample->Release();
        }
        return true;
    }
};

int main(int argc, char** argv) {
    int fps = argc > 1 ? (std::clamp)(std::atoi(argv[1]), 1, 120) : 60;
    int bitrateMbps = argc > 2 ? (std::clamp)(std::atoi(argv[2]), 2, 80) : 12;
    int bitrate = bitrateMbps * 1'000'000;
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) { std::cerr << "Winsock initialization failed.\n"; return 1; }
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) { std::cerr << "COM initialization failed.\n"; WSACleanup(); return 1; }
    hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) { std::cerr << "Media Foundation initialization failed.\n"; CoUninitialize(); WSACleanup(); return 1; }

    USBMirrorVirtualDisplay virtualDisplay;
    if (!virtualDisplay.start()) {
        MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }

    SharedFrameCapture capture;
    if (!capture.init()) {
        virtualDisplay.stop(); MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }
    std::vector<uint8_t> nv12;
    if (!capture.nextFrame(nv12, 30000)) {
        std::cerr << "No frame received from the USBMirror virtual display within 30 seconds.\\n";
        MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }
    H264Encoder encoder;
    if (!encoder.init(capture.width, capture.height, fps, bitrate)) {
        MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }

    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) { std::cerr << "Socket creation failed.\n"; return 1; }
    sockaddr_in address{}; address.sin_family = AF_INET; address.sin_port = htons(PORT); address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    BOOL reuse = TRUE; setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR || listen(listener, 1) == SOCKET_ERROR) {
        std::cerr << "Unable to listen on USB-forwarded loopback port " << PORT << ". Is another USBMirror instance running?\n";
        closesocket(listener); MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }

    std::cout << "USBMirror Server ready\nVirtual display: " << capture.width << "x" << capture.height
              << " | FPS: " << fps << " | Bitrate: " << bitrateMbps << " Mbps\n"
              << "Connect phone using: adb reverse tcp:27183 tcp:27183\nWaiting for Android connection on port " << PORT << "...\n";
    SOCKET client = accept(listener, nullptr, nullptr);
    if (client == INVALID_SOCKET) { std::cerr << "Accept failed.\n"; closesocket(listener); return 1; }
    closesocket(listener);
    BOOL noDelay = TRUE; setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

    std::string config = "{\"codec\":\"h264\",\"width\":" + std::to_string(capture.width) +
        ",\"height\":" + std::to_string(capture.height) + ",\"fps\":" + std::to_string(fps) + ",\"format\":\"annexb\"}";
    if (!sendPacket(client, 1, reinterpret_cast<const uint8_t*>(config.data()), config.size())) {
        std::cerr << "Could not send stream configuration.\n";
    } else {
        std::cout << "Android connected. Streaming USBMirror virtual display...\nPress Ctrl+C to stop.\n";
        std::vector<std::vector<uint8_t>> packets;
        auto start = std::chrono::steady_clock::now();
        uint64_t frameNumber = 0;
        auto frameInterval = std::chrono::microseconds(1'000'000 / fps);
        bool ok = true;
        while (ok) {
            auto target = start + frameInterval * frameNumber;
            auto now = std::chrono::steady_clock::now();
            if (target > now) std::this_thread::sleep_until(target);
            if (!capture.nextFrame(nv12, 50)) continue;
            packets.clear();
            if (!encoder.encode(nv12, static_cast<LONGLONG>(frameNumber) * 10'000'000LL / fps, packets)) {
                std::cerr << "H.264 encoding failed.\n"; break;
            }
            for (const auto& packet : packets) {
                if (!sendPacket(client, 2, packet.data(), packet.size())) { ok = false; break; }
            }
            ++frameNumber;
        }
    }
    sendPacket(client, 3, nullptr, 0);
    closesocket(client);
    virtualDisplay.stop();
    MFShutdown(); CoUninitialize(); WSACleanup();
    return 0;
}
