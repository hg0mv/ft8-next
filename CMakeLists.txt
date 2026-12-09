# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)
project(ft8next VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(FT8NEXT_BUILD_GUI "Build the Qt6 desktop application" ON)
option(FT8NEXT_BUILD_TESTS "Build unit tests" ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(FFTW3F REQUIRED IMPORTED_TARGET fftw3f)
find_package(Threads REQUIRED)

# ---- protocol + decoder core (no Qt) ---------------------------------------
add_library(ft8core STATIC
  src/core/protocol.cpp
  src/core/ldpc_tables.cpp
  src/core/ldpc.cpp
  src/core/message.cpp
  src/core/synth.cpp
  src/core/decoder.cpp
  src/core/ap.cpp
  src/core/cty.cpp
  src/core/worked.cpp
  src/core/qsl.cpp
  src/core/ft4.cpp
  src/core/ft4decoder.cpp
  src/core/wav.cpp
  src/core/qso.cpp
  src/core/txlevel.cpp
  src/core/freqplan.cpp
  src/core/pskreporter.cpp
  src/core/usbtopo.cpp
  src/core/geo.cpp
)
target_include_directories(ft8core PUBLIC src)
target_link_libraries(ft8core PUBLIC PkgConfig::FFTW3F Threads::Threads)
target_compile_options(ft8core PRIVATE -Wall -Wextra -O2)

add_executable(ft8next-cli tools/ft8next_cli.cpp)
target_link_libraries(ft8next-cli PRIVATE ft8core)

if(FT8NEXT_BUILD_TESTS)
  enable_testing()
  add_executable(ft8core-tests tests/core_tests.cpp)
  target_link_libraries(ft8core-tests PRIVATE ft8core)
  target_compile_definitions(ft8core-tests PRIVATE FT8NEXT_TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data"
    FT8NEXT_CTY_DAT="${CMAKE_SOURCE_DIR}/data/cty/cty.dat")
  add_test(NAME ft8core-tests COMMAND ft8core-tests)
endif()

if(FT8NEXT_BUILD_GUI)
  add_subdirectory(src/app)
endif()
