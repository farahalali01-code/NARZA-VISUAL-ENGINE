cmake_minimum_required(VERSION 3.24)
project(NARZA_VISUAL_ENGINE VERSION 0.2.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: no VC++ redistributable needed

option(NARZA_BUILD_TESTS "Build portable core unit tests" ON)

include(FetchContent)
# Pinned third-party sources (see docs/THIRD_PARTY_LICENSES.md)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git GIT_TAG v1.3.3 SOURCE_SUBDIR _none_)
FetchContent_Declare(imgui   GIT_REPOSITORY https://github.com/ocornut/imgui.git       GIT_TAG v1.90.9 SOURCE_SUBDIR _none_)
FetchContent_MakeAvailable(minhook imgui)

# ---- portable core (also unit-tested on any platform) ----
add_library(narza_core STATIC src/core/ini.cpp src/core/settings.cpp src/core/presets.cpp)
target_include_directories(narza_core PUBLIC src)

if(NARZA_BUILD_TESTS)
  enable_testing()
  add_executable(narza_core_tests tests/test_core.cpp)
  target_link_libraries(narza_core_tests PRIVATE narza_core)
  add_test(NAME core COMMAND narza_core_tests)
endif()

if(WIN32)
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "NARZA targets x64 only. Configure with -A x64.")
  endif()

  add_library(minhook_lib STATIC
    ${minhook_SOURCE_DIR}/src/buffer.c ${minhook_SOURCE_DIR}/src/hook.c
    ${minhook_SOURCE_DIR}/src/trampoline.c ${minhook_SOURCE_DIR}/src/hde/hde64.c)
  target_include_directories(minhook_lib PUBLIC ${minhook_SOURCE_DIR}/include)

  add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp)
  target_include_directories(imgui_lib PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
  target_compile_definitions(imgui_lib PUBLIC IMGUI_DISABLE_DEBUG_TOOLS IMGUI_DISABLE_DEMO_WINDOWS)

  add_library(NARZA SHARED
    src/win/dllmain.cpp src/win/platform.cpp src/win/engine.cpp src/win/hooks.cpp src/win/renderer.cpp src/win/ui.cpp)
  set_target_properties(NARZA PROPERTIES PREFIX "" OUTPUT_NAME "NARZA" SUFFIX ".asi")
  target_link_libraries(NARZA PRIVATE narza_core minhook_lib imgui_lib d3d12 dxgi d3dcompiler version imm32)
  target_compile_definitions(NARZA PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS NARZA_VERSION="${PROJECT_VERSION}")
  if(MSVC)
    target_compile_options(NARZA PRIVATE /W3 /EHsc /permissive- /utf-8)
  endif()

  # ---- portable package layout:  <build>/package/NARZA.asi + NARZA/{shaders,presets,NARZA.ini,...} ----
  set(PKG "${CMAKE_BINARY_DIR}/package")
  add_custom_command(TARGET NARZA POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PKG}/NARZA/shaders" "${PKG}/NARZA/logs"
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:NARZA> "${PKG}/NARZA.asi"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/shaders/postfx.hlsl" "${PKG}/NARZA/shaders/postfx.hlsl"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/package" "${PKG}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/docs" "${PKG}/docs"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/README_AR.md" "${CMAKE_SOURCE_DIR}/CHANGELOG.md" "${PKG}/")
endif()
