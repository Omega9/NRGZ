cmake_minimum_required(VERSION 3.21)
project(nobody-rocks-guitar-zero VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR})

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(Threads REQUIRED)

option(NRGZ_USE_RTMIDI "Use bundled RtMidi MIDI backend" OFF)
if(WIN32 OR APPLE)
  set(NRGZ_USE_RTMIDI ON CACHE BOOL "Use bundled RtMidi MIDI backend" FORCE)
endif()

set(NRGZ_SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/device.cpp
    src/tuninglibrary.cpp
    src/widgets.cpp
    mainwindow.ui
    resources.qrc
)

if(NRGZ_USE_RTMIDI)
  list(APPEND NRGZ_SOURCES third_party/rtmidi/RtMidi.cpp)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
endif()

add_executable(nobody-rocks-guitar-zero ${NRGZ_SOURCES})

target_include_directories(nobody-rocks-guitar-zero PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(nobody-rocks-guitar-zero PRIVATE APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(nobody-rocks-guitar-zero PRIVATE Qt6::Widgets Threads::Threads)

if(NRGZ_USE_RTMIDI)
  target_compile_definitions(nobody-rocks-guitar-zero PRIVATE NRGZ_USE_RTMIDI)
  target_include_directories(nobody-rocks-guitar-zero PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi)
  if(WIN32)
    target_compile_definitions(nobody-rocks-guitar-zero PRIVATE __WINDOWS_MM__)
    target_link_libraries(nobody-rocks-guitar-zero PRIVATE winmm)
  elseif(APPLE)
    target_compile_definitions(nobody-rocks-guitar-zero PRIVATE __MACOSX_CORE__)
    target_link_libraries(nobody-rocks-guitar-zero PRIVATE
        "-framework CoreMIDI"
        "-framework CoreFoundation"
        "-framework CoreAudio"
        "-framework CoreServices")
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
    target_compile_definitions(nobody-rocks-guitar-zero PRIVATE __LINUX_ALSA__)
    target_link_libraries(nobody-rocks-guitar-zero PRIVATE PkgConfig::ALSA)
  endif()
else()
  target_link_libraries(nobody-rocks-guitar-zero PRIVATE PkgConfig::ALSA)
endif()

if(WIN32)
  set_target_properties(nobody-rocks-guitar-zero PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if(APPLE)
  set_target_properties(nobody-rocks-guitar-zero PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_BUNDLE_NAME "Nobody Rocks Guitar Zero"
      MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.omega9.nobody-rocks-guitar-zero"
      MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
      MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
endif()

install(TARGETS nobody-rocks-guitar-zero
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .)
