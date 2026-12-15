# The platform contract (M7): the PC build for the tests, the Xbox 360 build
# through the xsdk's toolchain file.
#
# PC:   cmake -S platform -B platform/build && cmake --build platform/build &&
#       ctest --test-dir platform/build
# 360:  cmake -S platform -B platform/build-360 -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=out/work/xsdk/cmake/xsdk.cmake \
#         -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc
#       cmake --build platform/build-360
cmake_minimum_required(VERSION 3.25)
project(rac_platform LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# The same on every platform.
set(RAC_PLATFORM_SHARED_SOURCES
    src/shared/frame_pacer.cpp
    src/shared/allocator.cpp
    src/shared/file_stdio.cpp)

if(XSDK)
    # The Xbox 360, through the xsdk's toolchain file (cmake/xsdk.cmake).
    add_library(rac_platform STATIC
        ${RAC_PLATFORM_SHARED_SOURCES}
        src/xbox360/time.cpp
        src/xbox360/thread.cpp
        src/xbox360/memory.cpp
        src/xbox360/log.cpp
        src/xbox360/video.cpp
        src/xbox360/input.cpp
        src/xbox360/audio.cpp)
    target_include_directories(rac_platform PUBLIC include)
    target_link_libraries(rac_platform PUBLIC Threads::Threads)
    target_compile_options(rac_platform PRIVATE -Wall -Wextra -Werror)

    add_executable(platform_title title/main.cpp)
    target_link_libraries(platform_title PRIVATE rac_platform)
    target_compile_options(platform_title PRIVATE -Wall -Wextra -Werror)

    # The title's build stamp, logged first: a log read on the console says
    # which binary wrote it (the log is tied to the XEX by its folder, not its
    # contents).
    find_package(Git QUIET)
    set(RAC_PLATFORM_COMMIT "unknown")
    if(GIT_FOUND)
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}"
            rev-parse --short HEAD
            OUTPUT_VARIABLE RAC_PLATFORM_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        # A build of an edited tree says so: the stamp is only trusted clean.
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}"
            status --porcelain
            OUTPUT_VARIABLE RAC_PLATFORM_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT RAC_PLATFORM_DIRTY STREQUAL "")
            string(APPEND RAC_PLATFORM_COMMIT "-dirty")
        endif()
    endif()
    string(TIMESTAMP RAC_PLATFORM_TIME "%Y-%m-%d %H:%M" UTC)
    target_compile_definitions(platform_title PRIVATE
        RAC_PLATFORM_BUILD="${RAC_PLATFORM_COMMIT}-${RAC_PLATFORM_TIME}")
    xsdk_add_xex(platform_title TITLE_ID 0x52433630 NAME "Rac360 platform")
else()
    # The PC, with the tests.
    add_library(rac_platform STATIC
        ${RAC_PLATFORM_SHARED_SOURCES}
        src/pc/time.cpp
        src/pc/thread.cpp
        src/pc/memory.cpp
        src/pc/log.cpp
        src/pc/video.cpp
        src/pc/input.cpp
        src/pc/audio.cpp)
    target_include_directories(rac_platform PUBLIC include)
    target_link_libraries(rac_platform PUBLIC Threads::Threads)
    target_compile_options(rac_platform PRIVATE -Wall -Wextra -Werror)

    enable_testing()
    add_executable(platform_tests
        tests/test_main.cpp
        tests/test_time.cpp
        tests/test_memory.cpp
        tests/test_file.cpp
        tests/test_thread.cpp
        tests/test_log.cpp
        tests/test_video.cpp
        tests/test_input.cpp
        tests/test_audio.cpp)
    target_link_libraries(platform_tests PRIVATE rac_platform)
    target_compile_options(platform_tests PRIVATE -Wall -Wextra -Werror)
    add_test(NAME platform_tests COMMAND platform_tests)
endif()
