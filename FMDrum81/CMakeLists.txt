cmake_minimum_required(VERSION 3.18)
project(FMDrum81 VERSION 1.3.0 LANGUAGES C CXX)

if(NOT DEFINED IPLUG2_DIR)
  set(IPLUG2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../iPlug2" CACHE PATH "iPlug2 root directory")
endif()
set(FMD_ENGINE_COPIES 16 CACHE STRING "How many FMDrum81 instances can run in one host process")

include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# ---- the ported LXR-02 firmware, built as N private copies (it keeps its state in globals) ----
file(GLOB_RECURSE FMD_ENGINE_DEPS CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/engine/firmware/*.c ${CMAKE_CURRENT_SOURCE_DIR}/engine/firmware/*.h
  ${CMAKE_CURRENT_SOURCE_DIR}/engine/port/*.c ${CMAKE_CURRENT_SOURCE_DIR}/engine/port/*.h
  ${CMAKE_CURRENT_SOURCE_DIR}/engine/port/*.inc ${CMAKE_CURRENT_SOURCE_DIR}/engine/port/sources.txt)
set(FMD_ENGINE_DIR ${CMAKE_CURRENT_BINARY_DIR}/fmd_engines)
set(FMD_ENGINE_OBJS)
math(EXPR _last "${FMD_ENGINE_COPIES} - 1")
foreach(k RANGE ${_last})
  list(APPEND FMD_ENGINE_OBJS ${FMD_ENGINE_DIR}/fmd_engine_${k}.o)
endforeach()
set(_arch_args)
if(APPLE)
  set(_archs ${CMAKE_OSX_ARCHITECTURES})
  if(NOT _archs)
    set(_archs ${CMAKE_HOST_SYSTEM_PROCESSOR})
  endif()
  foreach(a ${_archs})
    list(APPEND _arch_args --arch ${a})
  endforeach()
endif()
set(_deploy ${CMAKE_OSX_DEPLOYMENT_TARGET})
if(NOT _deploy)
  set(_deploy 10.13)
endif()
add_custom_command(
  OUTPUT ${FMD_ENGINE_OBJS} ${FMD_ENGINE_DIR}/fmd_engines.c
  COMMAND ${CMAKE_COMMAND} -E env CC=${CMAKE_C_COMPILER} MACOSX_DEPLOYMENT_TARGET=${_deploy}
          ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/engine/tools/build_engines.py
          --out ${FMD_ENGINE_DIR} --instances ${FMD_ENGINE_COPIES} ${_arch_args}
  DEPENDS ${FMD_ENGINE_DEPS} ${CMAKE_CURRENT_SOURCE_DIR}/engine/tools/build_engines.py
  COMMENT "Building ${FMD_ENGINE_COPIES} copies of the FMDrum81 engine"
  VERBATIM)
add_library(fmdengines STATIC ${FMD_ENGINE_OBJS} ${FMD_ENGINE_DIR}/fmd_engines.c)
set_target_properties(fmdengines PROPERTIES POSITION_INDEPENDENT_CODE ON LINKER_LANGUAGE C)
target_include_directories(fmdengines PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/engine/port/include ${CMAKE_CURRENT_SOURCE_DIR}/src)

iplug_add_plugin(${PROJECT_NAME}
  SOURCES
    src/FMDrum81.cpp
    src/FMDrum81.h
    src/EngineHost.cpp
    src/EngineHost.h
    src/Randomizer.cpp
    src/MidiExport.cpp
    src/ui/BuildUI.cpp
    config.h
  RESOURCES
    resources/fonts/Roboto-Regular.ttf
  FORMATS APP VST3 CLAP AU
  LINK fmdengines
)
