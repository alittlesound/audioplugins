cmake_minimum_required(VERSION 3.18)
project(Halo VERSION 1.0.2 LANGUAGES C CXX)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

if(MSVC)
  add_compile_options(/utf-8)   # sources are UTF-8
endif()
if(WIN32)
  add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)   # M_PI; keep std::min/max usable next to windows.h
  set(PLUG_FORMATS VST3 CLAP)   # Windows: no Audio Unit; the standalone app is not shipped
else()
  set(PLUG_FORMATS APP VST3 CLAP AU)
endif()

# ---- the resonator engine (Emilie Gillet's rings + stmlib, and the MPC version's panel, LFOs and MIDI) ----
add_library(haloengine STATIC
  engine/rings/dsp/part.cc engine/rings/dsp/resonator.cc engine/rings/dsp/string.cc
  engine/rings/dsp/fm_voice.cc engine/rings/resources.cc engine/stmlib/dsp/units.cc
  engine/stmlib/utils/random.cc engine/halo_engine.cc)
target_include_directories(haloengine PUBLIC engine PRIVATE engine/mpc)
# TEST selects stmlib's portable code (no ARM intrinsics), as in the MPC build.
target_compile_definitions(haloengine PRIVATE TEST)
if(MSVC)
  # MSVC: /fp:precise never fuses multiply-adds, and MSVC does no type-based alias analysis. msvc_compat.h
  # drops the engine's GCC __attribute__s.
  target_compile_options(haloengine PRIVATE /O2 /fp:precise /w /FI${CMAKE_CURRENT_SOURCE_DIR}/engine/msvc_compat.h)
else()
  target_compile_options(haloengine PRIVATE -O2 -w)
endif()
set_target_properties(haloengine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 14)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/Halo.cpp
    src/Halo.h
    src/HaloParams.h
    src/ui/BuildUI.cpp
    src/ui/BuildUI.h
    src/ui/Controls.h
    src/ui/Theme.h
    config.h
  RESOURCES
    resources/fonts/TitilliumWeb-Regular.ttf
    resources/fonts/TitilliumWeb-SemiBold.ttf
    resources/fonts/TitilliumWeb-Bold.ttf
  FORMATS ${PLUG_FORMATS}
  LINK haloengine
)
