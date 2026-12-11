# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Network DBus)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(HAMLIB REQUIRED IMPORTED_TARGET hamlib)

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
  BandWatchWindow.cpp BandWatchWindow.h
  LogModel.cpp LogModel.h
  LogWindow.cpp LogWindow.h
  map.qrc
  ui.qrc
  cty.qrc
  i18n.qrc
  fonts.qrc
  Faceplate.cpp Faceplate.h
  Nixie.cpp Nixie.h
  Translator.cpp Translator.h
  ../audio/PipeWireAudio.cpp ../audio/PipeWireAudio.h
  ../rig/RigControl.cpp ../rig/RigControl.h
)
target_include_directories(ft8next PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ft8next PRIVATE ft8core Qt6::Widgets Qt6::Network Qt6::DBus PkgConfig::PIPEWIRE PkgConfig::HAMLIB)
target_compile_definitions(ft8next PRIVATE FT8NEXT_VERSION="${PROJECT_VERSION}")
if(HAMLIB_VERSION VERSION_GREATER_EQUAL 4.5)
  target_compile_definitions(ft8next PRIVATE FT8NEXT_HAVE_RIGERROR2)
endif()

include(GNUInstallDirs)
install(TARGETS ft8next RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_SOURCE_DIR}/packaging/io.github.hg0mv.FT8Next.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/packaging/io.github.hg0mv.FT8Next.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES ${CMAKE_SOURCE_DIR}/data/icons/io.github.hg0mv.FT8Next.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
