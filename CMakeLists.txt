cmake_minimum_required(VERSION 3.16)
project(PixelRogue LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Игра написана под SFML 2.6 (SFML 3 несовместима по API).
# PIXEL_FETCH_SFML=ON -> скачать и собрать SFML 2.6.1 из исходников (статически).
option(PIXEL_FETCH_SFML "Download and build SFML 2.6.1 from source" OFF)
if(NOT PIXEL_FETCH_SFML)
  find_package(SFML 2.6 COMPONENTS graphics window system QUIET)
endif()
if(PIXEL_FETCH_SFML OR NOT SFML_FOUND)
  message(STATUS "Building SFML 2.6.1 from source")
  include(FetchContent)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(SFML_BUILD_AUDIO OFF CACHE BOOL "" FORCE)
  set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
  set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SFML_BUILD_DOC OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(sfml
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG 2.6.1
    GIT_SHALLOW ON)
  FetchContent_MakeAvailable(sfml)
endif()

add_executable(pixel_rogue main.cpp)
target_link_libraries(pixel_rogue PRIVATE sfml-graphics sfml-window sfml-system)

if(MSVC)
  target_compile_options(pixel_rogue PRIVATE /utf-8 /W3)
else()
  target_compile_options(pixel_rogue PRIVATE -Wall -Wextra)
  # Release: -O3 и вырезание отладочных символов (-s) — раздел 6.3 ТЗ
  target_compile_options(pixel_rogue PRIVATE $<$<CONFIG:Release>:-O3> $<$<CONFIG:Release>:-fvisibility=hidden>)
  target_link_options(pixel_rogue PRIVATE $<$<CONFIG:Release>:-s>)
endif()

# Тесты модуля защиты (не требуют SFML)
add_executable(security_test security_test.cpp)
if(MSVC)
  target_compile_options(security_test PRIVATE /utf-8)
endif()
