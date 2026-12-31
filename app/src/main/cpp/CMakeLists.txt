cmake_minimum_required(VERSION 3.22)
project(m8axminer)

# Mismo codigo para las 4 arquitecturas de Android. Cada una con su motor:
# arm64 NEON, arm32 escalar, x86/x86_64 SSE2 y, si la CPU dice que si,
# AVX2 y SHA-NI en ficheros aparte con sus flags.
set(FUENTES
    native_main.cpp
    gfx_android.cpp
    engines.cpp
    miner.cpp
    netdata.cpp
    telegram.cpp
    sdcard.cpp
    webserver.cpp
    images.cpp
    screens.cpp
    screens_blk0.cpp
    screens_blk1.cpp
    screens_blk2.cpp
    screens_blk3.cpp
    screens_blk4.cpp)

if(ANDROID_ABI STREQUAL "x86" OR ANDROID_ABI STREQUAL "x86_64")
    list(APPEND FUENTES engines_avx2.cpp engines_shani.cpp)
    # Solo esos dos ficheros llevan instrucciones nuevas; el resto va
    # con la base de la arquitectura y no revienta en CPUs viejas.
    set_source_files_properties(engines_avx2.cpp PROPERTIES
        COMPILE_OPTIONS "-mavx2;-mbmi;-mbmi2;-mlzcnt")
    set_source_files_properties(engines_shani.cpp PROPERTIES
        COMPILE_OPTIONS "-msha;-mssse3;-msse4.1")
    set_source_files_properties(engines.cpp PROPERTIES
        COMPILE_OPTIONS "-msse2")
endif()

add_library(m8axminer SHARED ${FUENTES})
target_compile_features(m8axminer PRIVATE cxx_std_17)
target_compile_options(m8axminer PRIVATE -O3 -Wall)
# Mi fecha fija de compilacion, como en el PC y en las placas: el
# Telegram ensena F.C.FW Nov 10 2026 A Las 00:00:00 y el Hace cuenta
# desde ahi, compile cuando compile.
target_compile_definitions(m8axminer PRIVATE
    __DATE__="Nov 10 2026" __TIME__="00:00:00")
if(ANDROID_ABI STREQUAL "arm64-v8a")
    target_compile_options(m8axminer PRIVATE -mtune=cortex-a76)
endif()
# Moviles nuevos con paginas de 16 KB: sin esto la libreria ni carga.
target_link_options(m8axminer PRIVATE "-Wl,-z,max-page-size=16384")
target_link_libraries(m8axminer android log jnigraphics)