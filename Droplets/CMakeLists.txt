cmake_minimum_required(VERSION 3.18)
project(Droplets VERSION 1.0.0 LANGUAGES C CXX)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

# ---- the sound engine (Emilie Gillet's beads + stmlib, and the MPC version's panel, LFOs; MIDI on the Mac) ----
set(B engine/beads)
add_library(dropletsengine STATIC
  ${B}/dsp/delay_clock.cc ${B}/dsp/delay_controller.cc ${B}/dsp/mu_law.cc ${B}/dsp/processor.cc
  ${B}/dsp/trigger_generator.cc ${B}/resources.cc engine/stmlib/dsp/units.cc engine/stmlib/utils/random.cc
  engine/droplets_engine.cc)
target_include_directories(dropletsengine PUBLIC engine PRIVATE engine/mpc)
# TEST selects stmlib's portable code (no ARM intrinsics), as in the MPC build; the other flags are the MPC build's
# that matter to the sound.
target_compile_definitions(dropletsengine PUBLIC TEST)
target_compile_options(dropletsengine PRIVATE -O2 -w -ffp-contract=off -fwrapv -fno-strict-aliasing)
set_target_properties(dropletsengine PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 14)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/Droplets.cpp
    src/Droplets.h
    src/DropletsParams.h
    src/ui/BuildUI.cpp
    src/ui/BuildUI.h
    src/ui/Controls.h
    src/ui/Theme.h
    config.h
  RESOURCES
    resources/fonts/TitilliumWeb-Regular.ttf
    resources/fonts/TitilliumWeb-SemiBold.ttf
    resources/fonts/TitilliumWeb-Bold.ttf
  FORMATS APP VST3 CLAP AU
  LINK dropletsengine
)
