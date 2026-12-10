#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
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

class DesktopCapture {
public:
    int width = 0, height = 0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> staging;

    bool init() {
        D3D_FEATURE_LEVEL level{};
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            nullptr, 0, D3D11_SDK_VERSION, &device, &level, &context);
        if (FAILED(hr)) { std::cerr << "D3D11CreateDevice failed: " << std::hex << hr << "\n"; return false; }

        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIOutput> output;
        ComPtr<IDXGIOutput1> output1;
        if (FAILED(device.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter)) ||
            FAILED(adapter->EnumOutputs(0, &output)) || FAILED(output.As(&output1))) {
            std::cerr << "Unable to locate the primary display.\n"; return false;
        }
        DXGI_OUTPUT_DESC desc{};
        output->GetDesc(&desc);
        width = desc.DesktopCoordinates.right - desc.DesktopCoordinates.left;
        height = desc.DesktopCoordinates.bottom - desc.DesktopCoordinates.top;
        if (width <= 0 || height <= 0 || (width & 1) || (height & 1)) {
            std::cerr << "Display dimensions must be positive and even.\n"; return false;
        }
        hr = output1->DuplicateOutput(device.Get(), &duplication);
        if (FAILED(hr)) { std::cerr << "DuplicateOutput failed (close protected/fullscreen overlays and retry): " << std::hex << hr << "\n"; return false; }

        D3D11_TEXTURE2D_DESC td{};
        td.Width = width; td.Height = height; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        hr = device->CreateTexture2D(&td, nullptr, &staging);
        if (FAILED(hr)) { std::cerr << "CreateTexture2D staging failed.\n"; return false; }
        return true;
    }

    bool nextFrame(std::vector<uint8_t>& nv12, UINT timeoutMs) {
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        HRESULT hr = duplication->AcquireNextFrame(timeoutMs, &info, &resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return false;
        if (FAILED(hr)) {
            if (hr == DXGI_ERROR_ACCESS_LOST) {
                std::cerr << "Desktop duplication access lost. Restart the server after display mode changes.\n";
            } else std::cerr << "AcquireNextFrame failed: " << std::hex << hr << "\n";
            return false;
        }
        ComPtr<ID3D11Texture2D> texture;
        hr = resource.As(&texture);
        if (SUCCEEDED(hr)) {
            context->CopyResource(staging.Get(), texture.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            hr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
            if (SUCCEEDED(hr)) {
                nv12.resize(static_cast<size_t>(width) * height * 3 / 2);
                bgraToNv12(static_cast<const uint8_t*>(mapped.pData), nv12.data(), width, height, static_cast<int>(mapped.RowPitch));
                context->Unmap(staging.Get(), 0);
            }
        }
        duplication->ReleaseFrame();
        return SUCCEEDED(hr);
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

    DesktopCapture capture;
    if (!capture.init()) { MFShutdown(); CoUninitialize(); WSACleanup(); return 1; }
    H264Encoder encoder;
    if (!encoder.init(capture.width, capture.height, fps, bitrate)) {
        MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }

    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) { std::cerr << "Socket creation failed.\n"; return 1; }
    sockaddr_in address{}; address.sin_family = AF_INET; address.sin_port = htons(PORT); address.sin_addr.s_addr = htonl(INADDR_ANY);
    BOOL reuse = TRUE; setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR || listen(listener, 1) == SOCKET_ERROR) {
        std::cerr << "Unable to listen on TCP port " << PORT << ". Is another USBMirror instance running?\n";
        closesocket(listener); MFShutdown(); CoUninitialize(); WSACleanup(); return 1;
    }

    std::cout << "USBMirror Server ready\nDisplay: " << capture.width << "x" << capture.height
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
        std::cout << "Android connected. Streaming desktop capture...\nPress Ctrl+C to stop.\n";
        std::vector<uint8_t> nv12;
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
    MFShutdown(); CoUninitialize(); WSACleanup();
    return 0;
}
