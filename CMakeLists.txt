cmake_minimum_required(VERSION 3.23)

project(ReShadeLUTBaker VERSION 1.2.0 LANGUAGES C CXX)

if(NOT WIN32)
  message(FATAL_ERROR "ReShade LUT Baker builds as a Windows ReShade add-on.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Only the x64 ReShade add-on is supported.")
endif()
enable_language(RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")

set(RESHADE_SDK_ROOT "" CACHE PATH "Path to a ReShade source checkout")
set(IMGUI_ROOT "" CACHE PATH "Path to the Dear ImGui checkout used by ReShade")

# Pin the SDK and Dear ImGui together so overlay bindings match ReShade 6.8.0.
set(RESHADE_SDK_COMMIT "18deaa52de0c425a78b329e9cb3c497281cd00ec" CACHE STRING "Pinned ReShade 6.8.0 SDK revision")
set(RESHADE_IMGUI_COMMIT "3912b3d9a9c1b3f17431aebafd86d2f40ee6e59c" CACHE STRING "Pinned ReShade Dear ImGui commit")

include(FetchContent)

# Build only the CPU codec and its pinned libdeflate submodule.
set(GDEFLATE_ROOT "" CACHE PATH "Path to a DirectStorage checkout with the GDeflate libdeflate submodule")
set(GDEFLATE_COMMIT "c53f1499d5f67a61b69a1a348d22dcd2b4cb4ede" CACHE STRING "Pinned Microsoft GDeflate revision")
if(NOT GDEFLATE_ROOT)
  FetchContent_Declare(gdeflate_codec
    GIT_REPOSITORY https://github.com/microsoft/DirectStorage.git
    GIT_TAG ${GDEFLATE_COMMIT}
    GIT_SHALLOW FALSE
    GIT_SUBMODULES "GDeflate/3rdparty/libdeflate"
    GIT_SUBMODULES_RECURSE FALSE
    SOURCE_SUBDIR "GDeflate/GDeflate"
  )
  FetchContent_MakeAvailable(gdeflate_codec)
  set(GDEFLATE_ROOT "${gdeflate_codec_SOURCE_DIR}")
else()
  if(NOT EXISTS "${GDEFLATE_ROOT}/GDeflate/3rdparty/libdeflate/libdeflate.h")
    message(FATAL_ERROR "Initialize the GDeflate/3rdparty/libdeflate submodule in GDEFLATE_ROOT")
  endif()
  add_subdirectory("${GDEFLATE_ROOT}/GDeflate/GDeflate" "${CMAKE_BINARY_DIR}/gdeflate_codec")
endif()

if(NOT RESHADE_SDK_ROOT)
  FetchContent_Declare(
    reshade_sdk
    GIT_REPOSITORY https://github.com/crosire/reshade.git
    GIT_TAG ${RESHADE_SDK_COMMIT}
    GIT_SHALLOW FALSE
    GIT_PROGRESS TRUE
    GIT_SUBMODULES ""
    GIT_SUBMODULES_RECURSE FALSE
    # Populate headers only; never add ReShade's own build to this project.
    SOURCE_SUBDIR "_lut_baker_sdk_headers_only"
  )
  FetchContent_MakeAvailable(reshade_sdk)
  set(RESHADE_SDK_ROOT "${reshade_sdk_SOURCE_DIR}")
endif()

if(NOT IMGUI_ROOT)
  if(EXISTS "${RESHADE_SDK_ROOT}/deps/imgui/imgui.h")
    set(IMGUI_ROOT "${RESHADE_SDK_ROOT}/deps/imgui")
  else()
    FetchContent_Declare(
      reshade_imgui
      GIT_REPOSITORY https://github.com/ocornut/imgui.git
      GIT_TAG ${RESHADE_IMGUI_COMMIT}
      # A shallow clone cannot reliably check out an arbitrary pinned commit.
      GIT_SHALLOW FALSE
      GIT_PROGRESS TRUE
      SOURCE_SUBDIR "_lut_baker_imgui_headers_only"
    )
    FetchContent_MakeAvailable(reshade_imgui)
    set(IMGUI_ROOT "${reshade_imgui_SOURCE_DIR}")
  endif()
endif()

if(NOT EXISTS "${RESHADE_SDK_ROOT}/include/reshade.hpp")
  message(FATAL_ERROR "RESHADE_SDK_ROOT does not contain include/reshade.hpp")
endif()

if(NOT EXISTS "${IMGUI_ROOT}/imgui.h")
  message(FATAL_ERROR "IMGUI_ROOT does not contain imgui.h")
endif()

set(WILDS_FIXTURES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
set(WILDS_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/wilds_resources.rc")
configure_file(cmake/wilds_resources.rc.in "${WILDS_RESOURCES}" @ONLY)
set_property(SOURCE "${WILDS_RESOURCES}" APPEND PROPERTY OBJECT_DEPENDS
  "${WILDS_FIXTURES_DIR}/CommonHDR.rgba16f;${WILDS_FIXTURES_DIR}/f_v1.bin")
# Check even on an incremental build, before any target embeds the files.
add_custom_target(verify_wilds_data
  COMMAND "${CMAKE_COMMAND}" "-DFIXTURES_DIR=${WILDS_FIXTURES_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/verify_wilds_data.cmake"
  VERBATIM)

add_library(reshade_lut_core STATIC
  src/atomic_output.cpp
  src/atomic_output.hpp
  src/bake_control.hpp
  src/cube_lut.cpp
  src/cube_lut.hpp
  src/export_lifecycle.hpp
  src/export_settings.cpp
  src/export_settings.hpp
  src/png_lut.cpp
  src/png_lut.hpp
  src/rehydrated_environment.cpp
  src/rehydrated_environment.hpp
  src/rise_tex.cpp
  src/rise_tex.hpp
  src/runtime_settings.cpp
  src/runtime_settings.hpp
  src/technique_catalog.hpp
  src/technique_preparation.hpp
  src/texture_destination.cpp
  src/texture_destination.hpp
  src/wilds_export.cpp
  src/wilds_lut.cpp
  src/wilds_tex.cpp
)
target_compile_features(reshade_lut_core PUBLIC cxx_std_17)
target_include_directories(reshade_lut_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(reshade_lut_core PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(reshade_lut_core PRIVATE "${GDEFLATE_ROOT}/GDeflate/3rdparty/libdeflate")
target_link_libraries(reshade_lut_core PUBLIC windowscodecs ole32 PRIVATE GDeflate advapi32)

add_library(ReShadeLUTBaker SHARED
  src/addon.cpp
  src/version.hpp
  "${WILDS_RESOURCES}"
)
add_dependencies(ReShadeLUTBaker verify_wilds_data)
target_include_directories(ReShadeLUTBaker PRIVATE
  "${RESHADE_SDK_ROOT}/include"
  "${IMGUI_ROOT}"
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(ReShadeLUTBaker PRIVATE reshade_lut_core shell32)
target_compile_definitions(ReShadeLUTBaker PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  UNICODE
  _UNICODE
)

if(MSVC)
  target_compile_options(reshade_lut_core PRIVATE /W4 /permissive- /EHsc /Zc:__cplusplus)
  target_compile_options(ReShadeLUTBaker PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/EHsc;/Zc:__cplusplus>)
  set_source_files_properties(src/wilds_lut.cpp PROPERTIES COMPILE_OPTIONS "/fp:strict")
else()
  set_source_files_properties(src/wilds_lut.cpp PROPERTIES COMPILE_OPTIONS "-fno-fast-math;-ffp-contract=off")
endif()

set_target_properties(ReShadeLUTBaker PROPERTIES
  PREFIX ""
  SUFFIX ".addon64"
  OUTPUT_NAME "ReShadeLUTBaker"
)

include(CTest)
if(BUILD_TESTING)
  add_executable(cube_core_tests tests/cube_core_tests.cpp)
  target_link_libraries(cube_core_tests PRIVATE reshade_lut_core)
  if(MSVC)
    target_compile_options(cube_core_tests PRIVATE /W4 /permissive- /EHsc /Zc:__cplusplus)
  endif()
  add_test(NAME cube_core_tests COMMAND cube_core_tests)

  add_executable(bake_control_tests tests/bake_control_tests.cpp)
  target_link_libraries(bake_control_tests PRIVATE reshade_lut_core)
  if(MSVC)
    target_compile_options(bake_control_tests PRIVATE /W4 /permissive- /EHsc /Zc:__cplusplus)
  endif()
  add_test(NAME bake_control_tests COMMAND bake_control_tests)

  add_executable(rise_tex_tests tests/rise_tex_tests.cpp)
  target_link_libraries(rise_tex_tests PRIVATE reshade_lut_core)
  target_compile_definitions(rise_tex_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  add_executable(rise_tex_fixtures tools/rise_tex_fixtures.cpp)
  target_link_libraries(rise_tex_fixtures PRIVATE reshade_lut_core)
  if(MSVC)
    target_compile_options(rise_tex_tests PRIVATE /W4 /permissive- /EHsc /Zc:__cplusplus)
    target_compile_options(rise_tex_fixtures PRIVATE /W4 /permissive- /EHsc /Zc:__cplusplus)
  endif()
  add_test(NAME rise_tex_tests COMMAND rise_tex_tests)

  foreach(test_name IN ITEMS export_lifecycle_tests export_formats_tests png_lut_tests technique_preparation_tests runtime_settings_tests wilds_tex_tests rehydrated_environment_tests texture_destination_tests)
    add_executable(${test_name} "tests/${test_name}.cpp")
    target_link_libraries(${test_name} PRIVATE reshade_lut_core)
    target_compile_definitions(${test_name} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    if(MSVC)
      target_compile_options(${test_name} PRIVATE /W4 /permissive- /EHsc /Zc:__cplusplus)
    endif()
    add_test(NAME ${test_name} COMMAND ${test_name})
  endforeach()

  add_executable(wilds_tex_validate tools/wilds_tex_validate.cpp)
  target_link_libraries(wilds_tex_validate PRIVATE reshade_lut_core)

  add_executable(wilds_export_tests tests/wilds_export_tests.cpp "${WILDS_RESOURCES}")
  add_dependencies(wilds_export_tests verify_wilds_data)
  target_compile_definitions(wilds_export_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(wilds_export_tests PRIVATE reshade_lut_core)
  add_test(NAME wilds_export_tests COMMAND wilds_export_tests)

  find_package(Python3 3.10 COMPONENTS Interpreter OPTIONAL_COMPONENTS NumPy)
  if(Python3_Interpreter_FOUND)
    add_test(NAME addon_lifetime
      COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_addon_lifetime.py" "$<TARGET_FILE:ReShadeLUTBaker>")
    if(Python3_NumPy_FOUND)
      add_test(NAME wilds_conversion_reference
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/wilds/check_regression.py"
          "$<TARGET_FILE:wilds_export_tests>" "$<TARGET_FILE:wilds_tex_validate>")
    else()
      message(STATUS "Install NumPy in the selected Python environment to enable the Wilds reference test.")
    endif()
    add_test(
      NAME python_validator_tests
      COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p "test_*.py"
    )
    add_test(
      NAME writer_fixture_reference
      COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_writer_fixtures.py" "$<TARGET_FILE:rise_tex_fixtures>"
    )
  endif()
endif()

option(REQUIRE_VALIDATION_TESTS "Require the Python and NumPy reference tests" OFF)
if(REQUIRE_VALIDATION_TESTS)
  foreach(required_test IN ITEMS python_validator_tests wilds_conversion_reference writer_fixture_reference)
    if(NOT TEST ${required_test})
      message(FATAL_ERROR "Missing ${required_test}. Enable testing and install Python 3.10+ and NumPy.")
    endif()
  endforeach()
endif()
