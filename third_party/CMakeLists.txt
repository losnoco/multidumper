# Build files for the vendored libraries. Warnings are left at the compiler
# defaults: this code is upstream's, not ours.

# --- Game_Music_Emu ---------------------------------------------------------

file(GLOB gme_sources CONFIGURE_DEPENDS
    gme/gme/*.cpp
    gme/gme/ext/*.c)
# Ym2612_Emu.h picks the Nuked OPN2 core by default; leave the others out.
list(FILTER gme_sources EXCLUDE REGEX "Ym2612_(GENS|MAME)\\.cpp$")
list(APPEND gme_sources
    gme/higan/processor/spc700/spc700.cpp
    gme/higan/smp/memory.cpp
    gme/higan/smp/timing.cpp
    gme/higan/smp/smp.cpp
    gme/higan/dsp/dsp.cpp
    gme/higan/dsp/SPC_DSP.cpp)

add_library(gme STATIC ${gme_sources})
target_include_directories(gme SYSTEM PUBLIC gme/gme)
# PUBLIC: libmultidumper includes GME's internal headers (Spc_Emu.h), whose
# layout depends on these.
target_compile_definitions(gme PUBLIC HAVE_STDINT_H HAVE_ZLIB_H VGM_YM2612_NUKED)
if(CMAKE_CXX_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    target_compile_definitions(gme PUBLIC BLARGG_BIG_ENDIAN=1)
else()
    target_compile_definitions(gme PUBLIC BLARGG_LITTLE_ENDIAN=1)
endif()
target_link_libraries(gme PUBLIC ZLIB::ZLIB)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # Upstream relies on wrapping signed arithmetic.
    target_compile_options(gme PRIVATE -fwrapv -w)
elseif(MSVC)
    target_compile_options(gme PRIVATE /W0)
endif()

# --- Highly Experimental (PlayStation SPU only) ------------------------------

add_library(highly_experimental STATIC
    highly_experimental/spu.c
    highly_experimental/spucore.c)
target_include_directories(highly_experimental SYSTEM PUBLIC highly_experimental)
target_compile_definitions(highly_experimental PRIVATE EMU_COMPILE HAVE_STDINT_H)
if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    target_compile_definitions(highly_experimental PRIVATE EMU_BIG_ENDIAN)
else()
    target_compile_definitions(highly_experimental PRIVATE EMU_LITTLE_ENDIAN)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(highly_experimental PRIVATE -fwrapv -w)
elseif(MSVC)
    target_compile_options(highly_experimental PRIVATE /W0)
endif()
