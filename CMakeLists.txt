cmake_minimum_required(VERSION 3.20)
project(tysk LANGUAGES CXX)

if(MSVC)
  add_compile_options(/utf-8)
endif()

add_library(tysk_core
  src/crc32.cpp
  src/format.cpp
  src/archive.cpp
  src/lzss.cpp
  src/bit_io.cpp
  src/huffman.cpp
)
target_include_directories(tysk_core PUBLIC include)
target_compile_features(tysk_core PUBLIC cxx_std_20)

if(MSVC)
  target_compile_options(tysk_core PRIVATE /W4)
else()
  target_compile_options(tysk_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(tysk src/main.cpp)
target_link_libraries(tysk PRIVATE tysk_core)

enable_testing()
add_subdirectory(tests)