# SPDX-License-Identifier: GPL-3.0-or-later
# Audio backend: PipeWire on Linux, Qt Multimedia (WASAPI) on Windows.
if(WIN32)
  set(_audio_default qt)
else()
  set(_audio_default pipewire)
endif()
set(FT8NEXT_AUDIO ${_audio_default} CACHE STRING "Audio backend: pipewire or qt")
set_property(CACHE FT8NEXT_AUDIO PROPERTY STRINGS pipewire qt)

set(_qt_components Widgets Network)
if(NOT WIN32)
  list(APPEND _qt_components DBus)
endif()
if(FT8NEXT_AUDIO STREQUAL "qt")
  list(APPEND _qt_components Multimedia)
endif()
find_package(Qt6 6.2 REQUIRED COMPONENTS ${_qt_components})
if(FT8NEXT_AUDIO STREQUAL "pipewire")
  pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
endif()
if(WIN32)
  # Windows: the official Hamlib build (hamlib-w64-x.y.z.zip), unpacked at HAMLIB_ROOT.
  set(HAMLIB_ROOT "" CACHE PATH "Unpacked hamlib-w64 release (Windows)")
  find_path(HAMLIB_INCLUDE_DIR hamlib/rig.h HINTS ${HAMLIB_ROOT}/include REQUIRED)
  find_library(HAMLIB_LIBRARY NAMES hamlib.dll hamlib libhamlib.dll.a HINTS ${HAMLIB_ROOT}/lib/gcc ${HAMLIB_ROOT}/lib REQUIRED)
  add_library(hamlib_win UNKNOWN IMPORTED)
  set_target_properties(hamlib_win PROPERTIES IMPORTED_LOCATION ${HAMLIB_LIBRARY}
                        INTERFACE_INCLUDE_DIRECTORIES ${HAMLIB_INCLUDE_DIR})
  add_library(PkgConfig::HAMLIB ALIAS hamlib_win)
  file(STRINGS ${HAMLIB_INCLUDE_DIR}/hamlib/rig.h _rigerror2 REGEX "rigerror2")
  if(_rigerror2)
    set(HAMLIB_VERSION 4.5)
  endif()
else()
  pkg_check_modules(HAMLIB REQUIRED IMPORTED_TARGET hamlib)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

add_executable(ft8next
  main.cpp
  MainWindow.cpp MainWindow.h
  Theme.cpp Theme.h
  WaterfallWidget.cpp WaterfallWidget.h
  DecodeTableModel.cpp DecodeTableModel.h
  SettingsDialog.cpp SettingsDialog.h
  AppSettings.cpp AppSettings.h
  AdifLogger.cpp AdifLogger.h
  WsjtxUdp.cpp WsjtxUdp.h
  TimeSync.cpp TimeSync.h
  TimeSyncWindow.cpp TimeSyncWindow.h
  TxLevelWizard.cpp TxLevelWizard.h
  PskReporter.cpp PskReporter.h
  QslUploader.cpp QslUploader.h
  MapWidget.cpp MapWidget.h
  MapWindow.cpp MapWindow.h
  BandWatch.cpp BandWatch.h
  LotwUserList.cpp LotwUserList.h
  BandWatchWindow.cpp BandWatchWindow.h
  LogModel.cpp LogModel.h
  LogWindow.cpp LogWindow.h
  CabrilloDialog.cpp CabrilloDialog.h
  WebServer.cpp WebServer.h
  WebAuth.cpp WebAuth.h
  web.qrc
  map.qrc
  ui.qrc
  cty.qrc
  i18n.qrc
  fonts.qrc
  Faceplate.cpp Faceplate.h
  Nixie.cpp Nixie.h
  Translator.cpp Translator.h
  Speech.cpp Speech.h
  DesktopNotify.cpp DesktopNotify.h
  UpdateCheck.cpp UpdateCheck.h
  ../audio/AudioEngine.cpp ../audio/AudioEngine.h
  ../rig/RigControl.cpp ../rig/RigControl.h
  ../platform/SerialLine.cpp ../platform/SerialLine.h
  ../platform/Devices.cpp ../platform/Devices.h
)
if(FT8NEXT_AUDIO STREQUAL "pipewire")
  target_sources(ft8next PRIVATE ../audio/PipeWireAudio.cpp ../audio/PipeWireAudio.h)
  target_compile_definitions(ft8next PRIVATE FT8NEXT_AUDIO_PIPEWIRE)
  target_link_libraries(ft8next PRIVATE PkgConfig::PIPEWIRE)
elseif(FT8NEXT_AUDIO STREQUAL "qt")
  target_sources(ft8next PRIVATE ../audio/QtAudioEngine.cpp ../audio/QtAudioEngine.h)
  target_compile_definitions(ft8next PRIVATE FT8NEXT_AUDIO_QT)
  target_link_libraries(ft8next PRIVATE Qt6::Multimedia)
else()
  message(FATAL_ERROR "FT8NEXT_AUDIO must be pipewire or qt")
endif()
if(WIN32)
  # GUI program (no console window), with the icon and version resource.
  set_target_properties(ft8next PROPERTIES WIN32_EXECUTABLE ON)
  configure_file(${CMAKE_SOURCE_DIR}/packaging/windows/ft8next.rc.in ${CMAKE_CURRENT_BINARY_DIR}/ft8next.rc @ONLY)
  target_sources(ft8next PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ft8next.rc)
  target_link_libraries(ft8next PRIVATE setupapi cfgmgr32 ole32)
  target_compile_definitions(ft8next PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
  target_link_libraries(ft8next PRIVATE Qt6::DBus)
  target_compile_definitions(ft8next PRIVATE FT8NEXT_HAVE_DBUS)
endif()
target_include_directories(ft8next PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ft8next PRIVATE ft8core Qt6::Widgets Qt6::Network PkgConfig::HAMLIB)
target_compile_definitions(ft8next PRIVATE FT8NEXT_VERSION="${PROJECT_VERSION}")
if(HAMLIB_VERSION VERSION_GREATER_EQUAL 4.5)
  target_compile_definitions(ft8next PRIVATE FT8NEXT_HAVE_RIGERROR2)
endif()

if(FT8NEXT_BUILD_TESTS)
  add_executable(ft8app-tests ${CMAKE_SOURCE_DIR}/tests/app_tests.cpp
    Speech.cpp Speech.h DecodeTableModel.cpp DecodeTableModel.h Faceplate.cpp Faceplate.h
    UpdateCheck.cpp UpdateCheck.h)
  target_include_directories(ft8app-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(ft8app-tests PRIVATE ft8core Qt6::Widgets Qt6::Network)
  add_test(NAME ft8app-tests COMMAND ft8app-tests)
endif()

include(GNUInstallDirs)
install(TARGETS ft8next RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(WIN32)
  return()   # packaging/windows/package.sh lays out the Windows folder
endif()
install(FILES ${CMAKE_SOURCE_DIR}/packaging/io.github.hg0mv.FT8Next.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/packaging/io.github.hg0mv.FT8Next.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES ${CMAKE_SOURCE_DIR}/data/icons/io.github.hg0mv.FT8Next.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
