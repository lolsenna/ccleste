cmake_minimum_required(VERSION 3.16)
project(ccleste C CXX)

option(CELESTE_FIXEDP "Use fixed point math, like real PICO-8" OFF)
option(CELESTE_TEST_HOOKS "For the network tests: a button that moves you to the next room" OFF)
option(HACKED_BALLOONS "Enable the hacked balloons behaviour" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --- dependencies: git submodules, built from source --------------------------
#
#   git submodule update --init
#
# raylib 5.5 and GekkoNet commit daee028 are what this has been tested with. The folders are looked for in
# dependencies/ and then in the project root. To put them somewhere else:
#   cmake -DRAYLIB_DIR=/path/to/raylib-src -DGEKKONET_DIR=/path/to/gekkonet-src ...
set(RAYLIB_DIR "" CACHE PATH "raylib source (the folder with src/raylib.h)")
set(GEKKONET_DIR "" CACHE PATH "GekkoNet source (the folder with GekkoLib/include/gekkonet.h)")

foreach(dep RAYLIB GEKKONET)
  if(NOT ${dep}_DIR)
    string(TOLOWER ${dep} name)
    foreach(candidate
        "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/${name}-src"
        "${CMAKE_CURRENT_SOURCE_DIR}/${name}-src")
      if(EXISTS "${candidate}/CMakeLists.txt")
        set(${dep}_DIR "${candidate}" CACHE PATH "" FORCE)
        break()
      endif()
    endforeach()
  endif()
  if(NOT EXISTS "${${dep}_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "${dep} was not found. Run 'git submodule update --init', or set -D${dep}_DIR=<path>")
  endif()
endforeach()

# lets CMake 4 configure dependencies that declare a very old minimum version
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(BUILD_SHARED_LIBS OFF)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(USE_EXTERNAL_GLFW OFF CACHE STRING "" FORCE)

# GekkoNet does the rollback. it is given the packets by network.cpp, so it does not need any sockets of its own
set(NO_ASIO_BUILD ON CACHE BOOL "" FORCE)

if(EMSCRIPTEN)
  set(PLATFORM Web CACHE STRING "raylib platform" FORCE)
endif()

add_subdirectory("${RAYLIB_DIR}" raylib EXCLUDE_FROM_ALL)
add_subdirectory("${GEKKONET_DIR}" gekkonet EXCLUDE_FROM_ALL)

# --- game ---------------------------------------------------------------------
add_executable(ccleste main.c celeste.c audio.c coop.c network.cpp)
target_include_directories(ccleste PRIVATE ${GEKKONET_DIR}/GekkoLib/include)
target_link_libraries(ccleste PRIVATE raylib GekkoNet)
if(UNIX AND NOT EMSCRIPTEN)
  target_link_libraries(ccleste PRIVATE m)
endif()

if(CELESTE_FIXEDP)
  set_source_files_properties(celeste.c PROPERTIES LANGUAGE CXX)
  target_compile_definitions(ccleste PRIVATE CELESTE_P8_FIXEDP)
  set_target_properties(ccleste PROPERTIES LINKER_LANGUAGE CXX)
endif()
if(CELESTE_TEST_HOOKS)
  target_compile_definitions(ccleste PRIVATE CELESTE_TEST_HOOKS)
endif()
if(HACKED_BALLOONS)
  target_compile_definitions(ccleste PRIVATE CELESTE_P8_HACKED_BALLOONS)
endif()

if(EMSCRIPTEN)
  # a web page: ccleste.html built from web/shell.html, with the networking scripts next to it.
  # network.cpp calls the window.network_* functions that web/networking.js provides
  set_target_properties(ccleste PROPERTIES SUFFIX ".html")
  target_link_options(ccleste PRIVATE
    "SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
    "SHELL:-s USE_GLFW=3"
    "SHELL:-s ASYNCIFY"
    "SHELL:-s ALLOW_MEMORY_GROWTH=1"
    "SHELL:-s STACK_SIZE=1048576"
    # raylib's web audio and web/networking.js read the heap through these
    "SHELL:-s EXPORTED_RUNTIME_METHODS=HEAPU8,HEAPF32,HEAP32"
    "SHELL:--preload-file ${CMAKE_CURRENT_SOURCE_DIR}/data@/data")
  add_custom_command(TARGET ccleste POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
            ${CMAKE_CURRENT_SOURCE_DIR}/web/networking.js
            ${CMAKE_CURRENT_SOURCE_DIR}/web/networkingcom.js
            $<TARGET_FILE_DIR:ccleste>)
else()
  # the game loads its files relative to the working directory
  add_custom_command(TARGET ccleste POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/data $<TARGET_FILE_DIR:ccleste>/data
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/gamecontrollerdb.txt $<TARGET_FILE_DIR:ccleste>)
endif()