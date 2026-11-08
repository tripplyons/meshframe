cmake_minimum_required(VERSION 3.28)
project(meshframe VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(MESHFRAME_TESTS "Build tests" ON)
option(MESHFRAME_METAL "Accelerate rendering with Metal on macOS" ON)

find_package(PkgConfig REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Freetype REQUIRED)
find_package(Threads REQUIRED)
# Homebrew keeps each package under a versioned path and removes the old one
# on upgrade. Ask pkg-config again on every configure, and configure again when
# a package's .pc file changes or disappears, so the cache never keeps a
# removed path.
macro(mf_pkg_check prefix)
  unset(__pkg_config_checked_${prefix} CACHE)
  get_cmake_property(_mf_cache CACHE_VARIABLES)
  foreach(_mf_var IN LISTS _mf_cache)
    if(_mf_var MATCHES "^pkgcfg_lib_${prefix}_")
      unset(${_mf_var} CACHE)
    endif()
  endforeach()
  pkg_check_modules(${prefix} REQUIRED IMPORTED_TARGET ${ARGN})
  foreach(_mf_module IN ITEMS ${ARGN})
    execute_process(COMMAND ${PKG_CONFIG_EXECUTABLE} --variable=pcfiledir ${_mf_module}
      OUTPUT_VARIABLE _mf_dir OUTPUT_STRIP_TRAILING_WHITESPACE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_mf_dir}/${_mf_module}.pc)
  endforeach()
endmacro()
mf_pkg_check(LUAJIT luajit)
mf_pkg_check(LIBXML2 libxml-2.0)
mf_pkg_check(FFMPEG libavformat libavcodec libavutil libswscale libswresample libavfilter)

set(MF_WARNINGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

file(GLOB_RECURSE MF_CORE_SOURCES CONFIGURE_DEPENDS
  src/core/*.cpp src/model/*.cpp src/engine/*.cpp src/script/*.cpp src/media/*.cpp
  src/render/*.cpp src/audio/*.cpp src/exporter/*.cpp src/session/*.cpp)
add_library(meshframe_core STATIC ${MF_CORE_SOURCES})
if(APPLE AND MESHFRAME_METAL)
  enable_language(OBJCXX)
  target_sources(meshframe_core PRIVATE src/render/gpu_metal.mm)
  set_source_files_properties(src/render/gpu_metal.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(meshframe_core PUBLIC "-framework Foundation" "-framework Metal")
  target_compile_definitions(meshframe_core PRIVATE MF_METAL=1)
endif()
target_include_directories(meshframe_core PUBLIC src)
target_compile_options(meshframe_core PRIVATE ${MF_WARNINGS})
target_link_libraries(meshframe_core PUBLIC
  SDL3::SDL3 fmt::fmt nlohmann_json::nlohmann_json Freetype::Freetype
  PkgConfig::LUAJIT PkgConfig::LIBXML2 PkgConfig::FFMPEG Threads::Threads)

file(GLOB_RECURSE MF_UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp)
add_library(meshframe_ui STATIC ${MF_UI_SOURCES})
target_compile_options(meshframe_ui PRIVATE ${MF_WARNINGS})
target_link_libraries(meshframe_ui PUBLIC meshframe_core)

add_executable(meshframe src/app/main.cpp)
target_compile_options(meshframe PRIVATE ${MF_WARNINGS})
target_link_libraries(meshframe PRIVATE meshframe_ui)

add_executable(meshframe-cli src/cli/main.cpp)
target_compile_options(meshframe-cli PRIVATE ${MF_WARNINGS})
target_link_libraries(meshframe-cli PRIVATE meshframe_core)

# Renders the projects in bench/projects and reports deterministic work counts.
option(MESHFRAME_BENCH "Build the render benchmark" OFF)
if(MESHFRAME_BENCH)
  add_executable(meshframe_bench tools/bench_render.cpp)
  target_compile_options(meshframe_bench PRIVATE ${MF_WARNINGS})
  target_link_libraries(meshframe_bench PRIVATE meshframe_core)
  add_executable(meshframe_workflows_bench tools/bench_workflows.cpp)
  target_link_libraries(meshframe_workflows_bench PRIVATE meshframe_core)
  add_executable(meshframe_features_bench tools/bench_features.cpp)
  target_compile_options(meshframe_features_bench PRIVATE ${MF_WARNINGS})
  target_link_libraries(meshframe_features_bench PRIVATE meshframe_core)
endif()

if(MESHFRAME_TESTS)
  find_package(GTest CONFIG REQUIRED)
  enable_testing()
  file(GLOB MF_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(meshframe_tests ${MF_TEST_SOURCES})
  target_compile_options(meshframe_tests PRIVATE ${MF_WARNINGS})
  target_link_libraries(meshframe_tests PRIVATE meshframe_ui GTest::gtest_main)
  # The bridge tests run the CLI binary.
  add_dependencies(meshframe_tests meshframe-cli)
  target_compile_definitions(meshframe_tests PRIVATE
    MF_TEST_BIN_DIR="$<TARGET_FILE_DIR:meshframe-cli>")
  include(GoogleTest)
  gtest_discover_tests(meshframe_tests DISCOVERY_MODE PRE_TEST)
endif()
