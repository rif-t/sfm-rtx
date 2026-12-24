cmake_minimum_required(VERSION 3.25)

project(sfm_native_loader
  VERSION 0.1.0
  DESCRIPTION "32-bit bootstrap loader that deploys and preloads RTX Remix / SourcePT runtimes for Source Filmmaker"
  LANGUAGES C CXX ASM_MASM)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "sfm_native_loader targets 32-bit Source Filmmaker (sfm.exe): build with MSVC x86 (tools/build.ps1).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT: the proxy loads into sfm.exe inside launcher.dll startup and must not
# depend on the VC++ redistributable being installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded)

add_library(snl_build_options INTERFACE)
target_compile_options(snl_build_options INTERFACE
  "$<$<COMPILE_LANGUAGE:C,CXX>:/W4;/permissive-;/utf-8;/Zc:__cplusplus;/Zc:preprocessor>")
target_compile_definitions(snl_build_options INTERFACE
  WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _WIN32_WINNT=0x0A00)
target_link_options(snl_build_options INTERFACE
  /DEBUG
  $<$<NOT:$<CONFIG:Debug>>:/OPT:REF>
  $<$<NOT:$<CONFIG:Debug>>:/OPT:ICF>)

# Core reusable static library (JSON, config, logging, SHA-256, manifest, paths)
add_library(snl_core STATIC
  src/core/fs_util.cpp
  src/core/json.cpp
  src/core/config.cpp
  src/core/sha256.cpp
  src/core/manifest.cpp
  src/core/logger.cpp
  src/core/cmdline.cpp
)
target_include_directories(snl_core PUBLIC src)
target_link_libraries(snl_core PUBLIC snl_build_options bcrypt)

# Thin wsock32.dll forwarding proxy (placed in SourceFilmmaker\game\bin\wsock32.dll)
# Mirrors SheepyLord/Gmod-Workshop-RTX-Remix loader/proxy/forwarder.cpp (ADR 0324).
add_library(wsock32_proxy SHARED
  src/proxy/forwarder.cpp
  src/proxy/generated/wsock32/thunks.asm
  src/proxy/generated/wsock32/wsock32.def
)
target_include_directories(wsock32_proxy PRIVATE src/proxy src/proxy/generated/wsock32)
target_link_libraries(wsock32_proxy PRIVATE snl_build_options)
target_link_options(wsock32_proxy PRIVATE /SAFESEH:NO)
set_target_properties(wsock32_proxy PROPERTIES
  OUTPUT_NAME "wsock32"
  ARCHIVE_OUTPUT_NAME "wsock32_proxy"  # must not shadow the SDK's wsock32.lib
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/game/bin")

# Older builds left the proxy's import library here, where link.exe finds it first.
file(REMOVE "${CMAKE_BINARY_DIR}/wsock32.lib")

# Main 32-bit native loader DLL (placed beside wsock32.dll in SourceFilmmaker\game\bin\sfm_native_loader.dll)
add_library(sfm_native_loader SHARED
  src/loader/dllmain.cpp
  src/loader/hook.cpp
  src/loader/runtime.cpp
  src/loader/sfm_native_loader.def
)
target_include_directories(sfm_native_loader PRIVATE src)
target_link_libraries(sfm_native_loader PRIVATE snl_core snl_build_options)
set_target_properties(sfm_native_loader PROPERTIES
  OUTPUT_NAME "sfm_native_loader"
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/game/bin")

# Companion management CLI (mirrors loader/cli/nlctl.cpp)
add_executable(sfm_nlctl
  src/cli/sfm_nlctl.cpp
)
target_include_directories(sfm_nlctl PRIVATE src)
target_link_libraries(sfm_nlctl PRIVATE snl_core snl_build_options)
set_target_properties(sfm_nlctl PROPERTIES
  OUTPUT_NAME "sfm-nlctl"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist")

# Copy default config.json to dist output
configure_file(
  "${CMAKE_SOURCE_DIR}/dist/native-loader/config.json"
  "${CMAKE_BINARY_DIR}/dist/game/native-loader/config.json"
  COPYONLY)

enable_testing()
add_subdirectory(tests)
