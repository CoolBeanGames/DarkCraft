cmake_minimum_required(VERSION 3.20)
project(DarkCraftRecordingHarness LANGUAGES CXX)
if(NOT WIN32)
    message(FATAL_ERROR "The DarkCraft recording backend requires Windows")
endif()

enable_testing()
add_library(darkcraft_recording STATIC
    ../../src/recording/recorder.cpp
    ../../src/recording/ffmpeg_process.cpp
)
target_include_directories(darkcraft_recording PUBLIC ../../src)
target_compile_features(darkcraft_recording PUBLIC cxx_std_20)

add_executable(recording_test recording_test.cpp)
target_link_libraries(recording_test PRIVATE darkcraft_recording)
if(MSVC)
    target_compile_options(darkcraft_recording PRIVATE /W4 /permissive-)
    target_compile_options(recording_test PRIVATE /W4 /permissive-)
endif()

find_program(DARKCRAFT_FFMPEG ffmpeg REQUIRED)
find_program(DARKCRAFT_FFPROBE ffprobe REQUIRED)
find_program(DARKCRAFT_POWERSHELL NAMES pwsh powershell REQUIRED)
add_test(NAME recording_windows_ffmpeg
    COMMAND "${DARKCRAFT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/verify.ps1"
        -Harness "$<TARGET_FILE:recording_test>"
        -Ffmpeg "${DARKCRAFT_FFMPEG}" -Ffprobe "${DARKCRAFT_FFPROBE}"
        -Output "${CMAKE_CURRENT_BINARY_DIR}/clips"
)
set_tests_properties(recording_windows_ffmpeg PROPERTIES TIMEOUT 180)
