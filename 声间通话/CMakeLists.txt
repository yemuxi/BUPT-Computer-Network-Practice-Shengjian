cmake_minimum_required(VERSION 3.21)
project(Shengjian LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use the MSVC 2022 x64 Qt kit.")
endif()
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
set(PJ_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../pjproject-2.18" CACHE PATH "PJPROJECT source tree")
set(VIDEO_SDK "${CMAKE_CURRENT_SOURCE_DIR}/video-sdk")
set(FF "${VIDEO_SDK}/ffmpeg-7.1.1-full_build-shared")
set(SDL "${VIDEO_SDK}/SDL2-2.32.10")
add_library(phone STATIC engine.cpp video.cpp videoview.cpp window.cpp)
target_include_directories(phone PRIVATE "${SDL}/include")
target_include_directories(phone PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
foreach(module pjlib pjlib-util pjmedia pjnath pjsip)
    target_include_directories(phone PRIVATE "${PJ_ROOT}/${module}/include")
endforeach()
target_compile_options(phone PRIVATE /utf-8)
target_compile_definitions(phone PRIVATE PJ_WIN64=1 PJ_M_X86_64=1 NOMINMAX SHENGJIAN_VIDEO=1)
set(PJ_ARCHIVE "${PJ_ROOT}/lib/libpjproject-x86_64-x64-vc14-video-$<IF:$<CONFIG:Debug>,Debug,Release>-Dynamic.lib")
target_link_directories(phone PUBLIC "${FF}/lib")
target_link_libraries(phone PRIVATE "${SDL}/lib/x64/SDL2.lib" avcodec avutil avformat swscale strmiids quartz rpcrt4 winmm)
target_link_libraries(phone PUBLIC Qt6::Widgets Qt6::Network PRIVATE "${PJ_ARCHIVE}"
    iphlpapi dsound dxguid netapi32 mswsock ws2_32 odbc32 odbccp32 ole32 uuid winmm
    user32 gdi32 advapi32 oleaut32 secur32 crypt32 bcrypt)
qt_add_executable(Shengjian WIN32 main.cpp)
target_compile_options(Shengjian PRIVATE /utf-8)
target_link_libraries(Shengjian PRIVATE phone)
add_custom_command(TARGET Shengjian POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SDL}/lib/x64/SDL2.dll"
        "${FF}/bin/avcodec-61.dll" "${FF}/bin/avutil-59.dll" "${FF}/bin/avformat-61.dll"
        "${FF}/bin/swscale-8.dll" "${FF}/bin/swresample-5.dll" "$<TARGET_FILE_DIR:Shengjian>"
    COMMAND Qt6::windeployqt "$<IF:$<CONFIG:Debug>,--debug,--release>" --no-translations
        --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler
        "$<TARGET_FILE:Shengjian>"
    VERBATIM)
option(PHONE_BUILD_TEST_DRIVER "Build the offscreen two-client integration driver" OFF)
if(PHONE_BUILD_TEST_DRIVER)
    add_executable(phone_driver tests/driver.cpp)
    foreach(module pjlib pjlib-util pjmedia pjnath pjsip)
        target_include_directories(phone_driver PRIVATE "${PJ_ROOT}/${module}/include")
    endforeach()
    target_compile_definitions(phone_driver PRIVATE PJ_WIN64=1 PJ_M_X86_64=1 NOMINMAX SHENGJIAN_VIDEO=1)
    target_compile_options(phone_driver PRIVATE /utf-8)
    target_link_libraries(phone_driver PRIVATE phone)
    add_dependencies(phone_driver Shengjian)
    add_custom_command(TARGET phone_driver POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
            "$<TARGET_FILE_DIR:phone_driver>/platforms/"
        VERBATIM)
endif()

