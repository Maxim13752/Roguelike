cmake_minimum_required(VERSION 3.16)
project(PixelRogue LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SFML 2.6 COMPONENTS graphics window system REQUIRED)

add_executable(pixel_rogue main.cpp)
target_link_libraries(pixel_rogue PRIVATE sfml-graphics sfml-window sfml-system)

if(MSVC)
  target_compile_options(pixel_rogue PRIVATE /utf-8 /W3)
else()
  target_compile_options(pixel_rogue PRIVATE -Wall -Wextra)
  # Release: -O3 и вырезание отладочных символов (-s) — раздел 6.3 ТЗ
  target_compile_options(pixel_rogue PRIVATE $<$<CONFIG:Release>:-O3 -fvisibility=hidden>)
  target_link_options(pixel_rogue PRIVATE $<$<CONFIG:Release>:-s>)
endif()

# Тесты модуля защиты (не требуют SFML):  cmake --build . --target security_test && ./security_test
add_executable(security_test security_test.cpp)
