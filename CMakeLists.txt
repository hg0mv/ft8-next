# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)
project(ft8next VERSION 1.0.1 LANGUAGES CXX)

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
  src/core/adif.cpp
  src/core/cabrillo.cpp
  src/core/http.cpp
  src/core/spectrum.cpp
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
  src/core/timesync.cpp
  src/core/bandwatch.cpp
  src/core/lotwusers.cpp
)
target_include_directories(ft8core PUBLIC src)
target_link_libraries(ft8core PUBLIC PkgConfig::FFTW3F Threads::Threads)
if(MSVC)
  target_compile_options(ft8core PRIVATE /W3)
else()
  target_compile_options(ft8core PRIVATE -Wall -Wextra -O2)
endif()
if(WIN32)
  target_compile_definitions(ft8core PUBLIC _USE_MATH_DEFINES)
endif()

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
  # --version leaves through exit(): nothing may be left half torn down then.
  if(FT8NEXT_BUILD_TESTS AND UNIX)
    add_test(NAME ft8next-version COMMAND ft8next --version)
    set_tests_properties(ft8next-version PROPERTIES
      ENVIRONMENT QT_QPA_PLATFORM=offscreen
      FAIL_REGULAR_EXPRESSION "QThreadStorage")
  endif()
endif()

# ---- packages (cpack -G DEB / RPM) -------------------------------------------
if(WIN32)
  return()   # Windows: zip and installer from packaging/windows/package.sh
endif()
include(GNUInstallDirs)
install(FILES LICENSE README.md data/fonts/OFL-ShareTechMono.txt DESTINATION ${CMAKE_INSTALL_DOCDIR})

set(CPACK_PACKAGE_NAME "ft8next")
set(CPACK_PACKAGE_VENDOR "HG0MV")
set(CPACK_PACKAGE_CONTACT "HG0MV <hg0mv@users.noreply.github.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native FT8 and FT4 weak-signal program for amateur radio")
set(CPACK_PACKAGE_DESCRIPTION "FT-8 Next is a native desktop program for the FT8 and FT4 digital modes, with its own decoder, PipeWire audio and Hamlib rig control.")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/hg0mv/ft8-next")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_STRIP_FILES ON)
# Name packages after the distribution they were built on, e.g. "ubuntu24.04".
set(FT8NEXT_DISTRO "" CACHE STRING "Distribution tag for package file names")
if(FT8NEXT_DISTRO)
  set(_suffix "_${FT8NEXT_DISTRO}")
endif()

# Package file names carry the architecture: amd64/arm64 (deb), x86_64/aarch64 (rpm).
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
  set(_deb_arch arm64)
  set(_rpm_arch aarch64)
else()
  set(_deb_arch amd64)
  set(_rpm_arch x86_64)
endif()

set(CPACK_DEBIAN_PACKAGE_SECTION "hamradio")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# Platform plugins (xcb) live outside the Qt libraries on Debian/Ubuntu.
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "pipewire, qt6-wayland")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "trustedqsl")
set(CPACK_DEBIAN_FILE_NAME "ft8next_${PROJECT_VERSION}${_suffix}_${_deb_arch}.deb")

set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Communications")
set(CPACK_RPM_PACKAGE_URL "https://github.com/hg0mv/ft8-next")
set(CPACK_RPM_PACKAGE_SUGGESTS "trustedqsl")
set(CPACK_RPM_PACKAGE_RECOMMENDS "qt6-qtwayland pipewire")
set(CPACK_RPM_FILE_NAME "ft8next-${PROJECT_VERSION}${_suffix}.${_rpm_arch}.rpm")
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications /usr/share/metainfo /usr/share/icons /usr/share/icons/hicolor
    /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps)
include(CPack)
