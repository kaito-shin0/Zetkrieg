cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# CMAKE_OSX_ARCHITECTURES is Apple-only. Do not set it for Android: the
# Android64 toolchain/ANDROID_ABI must be the sole source of architecture
# selection for the primary arm64-v8a build.
if ("${CMAKE_SYSTEM_NAME}" STREQUAL "iOS" OR IOS)
    set(CMAKE_OSX_ARCHITECTURES "arm64")
elseif (NOT ANDROID AND NOT GEODE_TARGET_PLATFORM MATCHES "^Android"
        AND "${CMAKE_HOST_SYSTEM_NAME}" STREQUAL "Darwin")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(zetkrieg VERSION 1.1.2)

# Fail fast if a caller selects an Android Geode target without the matching
# Android NDK ABI. This prevents a nominal Android64 request from packaging a
# host/desktop binary by mistake.
if (GEODE_TARGET_PLATFORM STREQUAL "Android64")
    if (NOT ANDROID OR NOT "${ANDROID_ABI}" STREQUAL "arm64-v8a")
        message(FATAL_ERROR "Android64 requires the Android NDK toolchain with ANDROID_ABI=arm64-v8a")
    endif()
elseif (GEODE_TARGET_PLATFORM STREQUAL "Android32")
    if (NOT ANDROID OR NOT "${ANDROID_ABI}" STREQUAL "armeabi-v7a")
        message(FATAL_ERROR "Android32 requires the Android NDK toolchain with ANDROID_ABI=armeabi-v7a")
    endif()
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${SOURCES})

# Pure, Geode-independent core (progression algorithm, recap model).
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
