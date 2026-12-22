cmake_minimum_required(VERSION 3.16)
project(ccleste C CXX)

option(CELESTE_FIXEDP "Use fixed point math, like real PICO-8" OFF)
option(HACKED_BALLOONS "Enable the hacked balloons behaviour" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --- dependencies, downloaded and built from source --------------------------
include(FetchContent)

# lets CMake 4 configure dependencies that declare a very old minimum version
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(BUILD_SHARED_LIBS OFF)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(USE_EXTERNAL_GLFW OFF CACHE STRING "" FORCE)

FetchContent_Declare(raylib
  URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
FetchContent_MakeAvailable(raylib)

# --- game ---------------------------------------------------------------------
add_executable(ccleste main.c celeste.c audio.c)

target_link_libraries(ccleste PRIVATE raylib)
if(UNIX)
  target_link_libraries(ccleste PRIVATE m)
endif()

if(CELESTE_FIXEDP)
  set_source_files_properties(celeste.c PROPERTIES LANGUAGE CXX)
  target_compile_definitions(ccleste PRIVATE CELESTE_P8_FIXEDP)
  set_target_properties(ccleste PROPERTIES LINKER_LANGUAGE CXX)
endif()
if(HACKED_BALLOONS)
  target_compile_definitions(ccleste PRIVATE CELESTE_P8_HACKED_BALLOONS)
endif()

# the game loads its files relative to the working directory
add_custom_command(TARGET ccleste POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/data $<TARGET_FILE_DIR:ccleste>/data
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/gamecontrollerdb.txt $<TARGET_FILE_DIR:ccleste>)
