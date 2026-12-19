cmake_minimum_required(VERSION 3.24)

project(multidumper
    VERSION 2.0.0
    DESCRIPTION "Split chiptunes into one WAV file per voice"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 99)
# Outputs go straight into the build folder with every generator: the
# GUI's project file looks for multidumper-native there. ($<0:> stops
# multi-config generators such as Visual Studio adding a Release/ folder.)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<0:>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<0:>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<0:>")

# Everything links into the shared multidumper-native library too.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(MULTIDUMPER_WARNINGS_AS_ERRORS "Fail the build on warnings in multidumper's own code" OFF)

include(FetchContent)

# --- zlib: use the system copy, fetch one where there is none (Windows) -----

find_package(ZLIB QUIET)
if(NOT ZLIB_FOUND)
    message(STATUS "System zlib not found; fetching zlib 1.3.1")
    set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(zlib
        URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
        URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(zlib)
    target_include_directories(zlibstatic INTERFACE ${zlib_SOURCE_DIR} ${zlib_BINARY_DIR})
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()

# --- Header-only dependencies ---------------------------------------------

FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    EXCLUDE_FROM_ALL)
FetchContent_Declare(cli11
    URL https://github.com/CLIUtils/CLI11/archive/refs/tags/v2.5.0.tar.gz
    URL_HASH SHA256=17e02b4cddc2fa348e5dbdbb582c59a3486fa2b2433e70a0c3bacb871334fd55
    EXCLUDE_FROM_ALL)
set(CLI11_PRECOMPILED OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nlohmann_json cli11)

# --- Vendored emulators ------------------------------------------------------

add_subdirectory(third_party)

# --- libmultidumper: everything but the command line ----------------------

add_library(libmultidumper STATIC
    lib/input.cpp
    lib/wav_writer.cpp
    lib/spu_log.cpp
    lib/gme_backend.cpp
    lib/spu_backend.cpp
    lib/song.cpp)
set_target_properties(libmultidumper PROPERTIES PREFIX "")
add_library(multidumper::multidumper ALIAS libmultidumper)
target_include_directories(libmultidumper
    PUBLIC include
    PRIVATE lib)
target_compile_definitions(libmultidumper PRIVATE MULTIDUMPER_VERSION="${PROJECT_VERSION}")
target_link_libraries(libmultidumper PRIVATE gme highly_experimental ZLIB::ZLIB)

# --- multidumper-native: the C API as a shared library, for other languages ---

add_library(multidumper-native SHARED lib/c_api.cpp)
target_compile_definitions(multidumper-native PRIVATE MULTIDUMPER_NATIVE_BUILD)
target_link_libraries(multidumper-native PRIVATE libmultidumper nlohmann_json::nlohmann_json)
if(APPLE)
    set_target_properties(multidumper-native PROPERTIES INSTALL_NAME_DIR "@rpath")
endif()

# --- multidumper CLI ---------------------------------------------------------

add_executable(multidumper
    cli/main.cpp
    cli/terminal_progress.cpp)
if(WIN32)
    # Makes argv and narrow file APIs UTF-8 (Windows 10 1903 and later).
    target_sources(multidumper PRIVATE cli/multidumper.manifest)
endif()
target_link_libraries(multidumper PRIVATE
    libmultidumper
    nlohmann_json::nlohmann_json
    CLI11::CLI11)

foreach(target libmultidumper multidumper-native multidumper)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        # strerror and _wfopen are fine; MSVC's "use the _s variant" nags aren't.
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
    # Only our targets: the vendored and fetched code isn't ours to fix.
    set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR ${MULTIDUMPER_WARNINGS_AS_ERRORS})
endforeach()

install(TARGETS multidumper RUNTIME DESTINATION bin)
install(TARGETS libmultidumper ARCHIVE DESTINATION lib)
install(TARGETS multidumper-native LIBRARY DESTINATION lib RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)
