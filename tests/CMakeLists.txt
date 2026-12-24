# Unit tests for snl_core
add_executable(test_core test_core.cpp)
target_link_libraries(test_core PRIVATE snl_core snl_build_options)
add_test(NAME test_core COMMAND test_core)

# Fake 32-bit SFM host + DLLs for end-to-end proxy & runtime preload testing
add_library(fake_d3d9_stock SHARED fake_dll_tag.cpp)
target_compile_definitions(fake_d3d9_stock PRIVATE DLL_TAG="STOCK_D3D9")
set_target_properties(fake_d3d9_stock PROPERTIES OUTPUT_NAME "d3d9" PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_stock"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_stock")

add_library(fake_d3d9_runtime SHARED fake_dll_tag.cpp)
target_compile_definitions(fake_d3d9_runtime PRIVATE DLL_TAG="REMIX_RUNTIME_D3D9")
set_target_properties(fake_d3d9_runtime PROPERTIES OUTPUT_NAME "d3d9" PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_runtime"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_runtime")

add_library(fake_shaderapi_runtime SHARED fake_dll_tag.cpp)
target_compile_definitions(fake_shaderapi_runtime PRIVATE DLL_TAG="SOURCEPT_SHADERAPI")
set_target_properties(fake_shaderapi_runtime PROPERTIES OUTPUT_NAME "shaderapidx9" PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_shaderapi"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_shaderapi")

add_library(fake_launcher SHARED fake_launcher.cpp fake_launcher.def)
# Use the proxy's import library so fake_launcher imports wsock32.dll and exercises
# the same forwarding path as SFM's launcher.dll.
target_link_libraries(fake_launcher PRIVATE snl_build_options wsock32_proxy)
set_target_properties(fake_launcher PROPERTIES OUTPUT_NAME "launcher" PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_host")

add_executable(sfm_test_host fake_host.cpp)
target_link_libraries(sfm_test_host PRIVATE snl_build_options)
set_target_properties(sfm_test_host PROPERTIES OUTPUT_NAME "sfm_test_host"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/e2e_host")

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME test_e2e
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_e2e.py"
      --dist "${CMAKE_BINARY_DIR}/dist"
      --fixtures "${CMAKE_CURRENT_BINARY_DIR}"
      --work "${CMAKE_CURRENT_BINARY_DIR}/e2e_work")
endif()
