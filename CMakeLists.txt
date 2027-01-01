cmake_minimum_required(VERSION 3.21)
project(scratch-pad VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Concurrent Core Gui Qml Quick QuickControls2 DBus Network Test)

add_library(scratch_pad_core STATIC
  src/filepicker.h
  src/theme.h
  src/theme.cpp
  src/translator.h
  src/translator.cpp
  src/portalfilepicker.h
  src/portalfilepicker.cpp
  src/singleinstance.h
  src/singleinstance.cpp
  src/notestore.h
  src/notestore.cpp
  src/editorhelper.h
  src/editorhelper.cpp
  src/backend.h
  src/backend.cpp
  src/cli.h
  src/cli.cpp
  src/resources.qrc
)
target_include_directories(scratch_pad_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(scratch_pad_core PUBLIC
  Qt6::Core
  Qt6::Concurrent
  Qt6::Gui
  Qt6::Qml
  Qt6::Quick
  Qt6::QuickControls2
  Qt6::DBus
  Qt6::Network
)
target_compile_options(scratch_pad_core PUBLIC -Wall -Wextra)

add_executable(scratch-pad src/main.cpp)
target_link_libraries(scratch-pad PRIVATE scratch_pad_core)

include(CTest)
if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
  add_subdirectory(tests)
endif()

include(GNUInstallDirs)
install(TARGETS scratch-pad RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/scratch-pad.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/scratch-pad.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/scratch-pad)
