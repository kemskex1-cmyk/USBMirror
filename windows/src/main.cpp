#include <iostream>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

int main() {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        std::cerr << "Winsock initialization failed\n";
        return 1;
    }
    std::cout << "USBMirror Server bootstrap (not streaming yet)\n";
    std::cout << "Planned TCP endpoint: 0.0.0.0:27183\n";
    std::cout << "Next milestone: DXGI capture + H.264 encoder + protocol sender\n";
    WSACleanup();
#else
    std::cout << "USBMirror Server is a Windows application.\n";
#endif
    return 0;
}
