cmake_minimum_required(VERSION 3.24)
project(USBMirrorServer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(USBMirrorServer src/main.cpp)

if(WIN32)
    target_compile_definitions(USBMirrorServer PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(USBMirrorServer PRIVATE
        ws2_32
        d3d11
        dxgi
        mfplat
        mfreadwrite
        mfuuid
        wmcodecdspuuid
        swdevice
    )
endif()
