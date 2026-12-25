cmake_minimum_required(VERSION 3.22)
project(rosway VERSION 2.2.0.1 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets PrintSupport Network DBus WaylandClient OpenGL)
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.10)   # od Qt 6.10 moduły prywatne trzeba wskazać osobno (Ubuntu 26.04)
  find_package(Qt6 REQUIRED COMPONENTS GuiPrivate WaylandClientPrivate)
endif()
find_package(LayerShellQt REQUIRED)
# blokada ekranu: własny klient Wayland (ext-session-lock-v1), klawiatura przez xkbcommon, hasło przez PAM
find_package(PkgConfig REQUIRED)
pkg_check_modules(WL REQUIRED IMPORTED_TARGET wayland-client wayland-cursor xkbcommon)
pkg_get_variable(WL_PROTOCOLS wayland-protocols pkgdatadir)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(LOCK_XML ${WL_PROTOCOLS}/staging/ext-session-lock/ext-session-lock-v1.xml)
add_custom_command(OUTPUT ext-session-lock-v1-client-protocol.h ext-session-lock-v1-protocol.c
  COMMAND ${WAYLAND_SCANNER} client-header ${LOCK_XML} ext-session-lock-v1-client-protocol.h
  COMMAND ${WAYLAND_SCANNER} private-code ${LOCK_XML} ext-session-lock-v1-protocol.c DEPENDS ${LOCK_XML})
set(GAMMA_XML ${CMAKE_SOURCE_DIR}/protocols/wlr-gamma-control-unstable-v1.xml)   # nocne światło
add_custom_command(OUTPUT wlr-gamma-control-unstable-v1-client-protocol.h wlr-gamma-control-unstable-v1-protocol.c
  COMMAND ${WAYLAND_SCANNER} client-header ${GAMMA_XML} wlr-gamma-control-unstable-v1-client-protocol.h
  COMMAND ${WAYLAND_SCANNER} private-code ${GAMMA_XML} wlr-gamma-control-unstable-v1-protocol.c DEPENDS ${GAMMA_XML})
# nagrywanie ekranu
foreach(x ext-image-copy-capture ext-image-capture-source ext-foreign-toplevel-list ext-workspace)
  set(X ${WL_PROTOCOLS}/staging/${x}/${x}-v1.xml)
  add_custom_command(OUTPUT ${x}-v1-client-protocol.h ${x}-v1-protocol.c
    COMMAND ${WAYLAND_SCANNER} client-header ${X} ${x}-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${X} ${x}-v1-protocol.c DEPENDS ${X})
  list(APPEND RECORD_SRC ${CMAKE_BINARY_DIR}/${x}-v1-client-protocol.h ${CMAKE_BINARY_DIR}/${x}-v1-protocol.c)
endforeach()
set(THUMB_XML ${CMAKE_SOURCE_DIR}/protocols/rosway-thumbnails-v1.xml)   # obrazy okien z labwc z łatką (Flip 3D)
add_custom_command(OUTPUT rosway-thumbnails-v1-client-protocol.h rosway-thumbnails-v1-protocol.c
  COMMAND ${WAYLAND_SCANNER} client-header ${THUMB_XML} rosway-thumbnails-v1-client-protocol.h
  COMMAND ${WAYLAND_SCANNER} private-code ${THUMB_XML} rosway-thumbnails-v1-protocol.c DEPENDS ${THUMB_XML})
add_executable(rosway src/main.cpp src/gpu.cpp src/res.cpp src/theme.cpp src/classic.cpp src/materia.cpp src/liber.cpp src/liber.h src/autostart.cpp src/rescale.cpp src/materia.h src/toplevels.cpp src/toplevels.h src/shell.cpp src/explorer.cpp src/disks.cpp src/disks.h src/secrets.cpp src/secrets.h src/update.cpp src/syssetup.cpp src/themefade.cpp src/flip3d.cpp src/desks.cpp src/sidepanel.cpp src/hass.cpp src/media.cpp src/wallvideo.cpp src/motionbgs.cpp ${CMAKE_BINARY_DIR}/rosway-thumbnails-v1-client-protocol.h ${CMAKE_BINARY_DIR}/rosway-thumbnails-v1-protocol.c src/shimgvw.cpp src/notepad.cpp src/calc.cpp src/mspaint.cpp src/winmine.cpp src/sndvol.cpp src/taskmgr.cpp src/control.cpp src/charmap.cpp src/logon.cpp src/screenshot.cpp src/recorder.cpp ${RECORD_SRC} src/lock.cpp src/power.cpp src/sni.cpp src/webapps.cpp src/notify.cpp src/bluetooth.cpp src/nightlight.cpp src/volume.cpp src/terminal.cpp src/openwith.cpp src/extract.cpp src/model3d.cpp src/model3d.h src/tabwin.h src/vt.h src/printers.cpp ${CMAKE_BINARY_DIR}/wlr-gamma-control-unstable-v1-client-protocol.h ${CMAKE_BINARY_DIR}/wlr-gamma-control-unstable-v1-protocol.c ${CMAKE_BINARY_DIR}/ext-session-lock-v1-client-protocol.h ${CMAKE_BINARY_DIR}/ext-session-lock-v1-protocol.c)
target_compile_definitions(rosway PRIVATE ROSWAY_VERSION="${PROJECT_VERSION}")
target_include_directories(rosway PRIVATE ${CMAKE_BINARY_DIR})
qt6_generate_wayland_protocol_client_sources(rosway FILES ${CMAKE_SOURCE_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml)
target_link_libraries(rosway PRIVATE Qt6::Widgets Qt6::OpenGL Qt6::PrintSupport Qt6::Network Qt6::DBus Qt6::WaylandClient Qt6::WaylandClientPrivate Qt6::GuiPrivate LayerShellQt::Interface PkgConfig::WL pam)
find_package(ZLIB QUIET)   # miniatury plików 3MF (archiwum ZIP); bez zlib pozostałe formaty modeli działają
if(ZLIB_FOUND)
  target_link_libraries(rosway PRIVATE ZLIB::ZLIB)
  target_compile_definitions(rosway PRIVATE ROSWAY_ZLIB)
endif()
install(TARGETS rosway DESTINATION bin)
foreach(p explorer notepad calc mspaint shimgvw winmine taskmgr control charmap winver screenshot sndvol32 wupdmgr cmd terminal)  # „rosway lock” i „rosway powerbutton” bez skrótów
  install(CODE "file(CREATE_LINK rosway \"\$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin/${p}\" SYMBOLIC)")
endforeach()
# okna programów internetowych (Microsoft 365, iCloud) na własnym silniku Chromium; bez Qt WebEngine ten program się nie buduje, reszta działa
find_package(Qt6 QUIET OPTIONAL_COMPONENTS WebEngineWidgets)
if(TARGET Qt6::WebEngineWidgets AND Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
  add_executable(rosway-web src/webhost.cpp)
  target_link_libraries(rosway-web PRIVATE Qt6::WebEngineWidgets Qt6::Network)
  install(TARGETS rosway-web DESTINATION bin)
endif()
