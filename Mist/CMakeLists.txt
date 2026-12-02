cmake_minimum_required(VERSION 3.18)
project(Mist VERSION 1.0.0 LANGUAGES C CXX)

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

# ---- the texture engine (Emilie Gillet's clouds + stmlib, and the MPC version's panel, LFOs; MIDI on the Mac) ----
set(C engine/clouds)
add_library(mistengine STATIC
  ${C}/dsp/correlator.cc ${C}/dsp/granular_processor.cc ${C}/dsp/mu_law.cc ${C}/dsp/pvoc/frame_transformation.cc
  ${C}/dsp/pvoc/phase_vocoder.cc ${C}/dsp/pvoc/stft.cc ${C}/resources.cc engine/stmlib/dsp/units.cc
  engine/stmlib/dsp/atan.cc engine/stmlib/utils/random.cc engine/mist_engine.cc)
target_include_directories(mistengine PUBLIC engine PRIVATE engine/mpc)
# TEST selects stmlib's portable code (no ARM intrinsics), as in the MPC build.
target_compile_definitions(mistengine PUBLIC TEST)
if(MSVC)
  # MSVC: /fp:precise never fuses multiply-adds, and MSVC does no type-based alias analysis. msvc_compat.h
  # drops the engine's GCC __attribute__s.
  target_compile_options(mistengine PRIVATE /O2 /fp:precise /w /FI${CMAKE_CURRENT_SOURCE_DIR}/engine/msvc_compat.h)
else()
  target_compile_options(mistengine PRIVATE -O2 -w)
endif()
set_target_properties(mistengine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 14)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/Mist.cpp
    src/Mist.h
    src/MistParams.h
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
  LINK mistengine
)
