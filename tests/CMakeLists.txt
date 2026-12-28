include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.18.0
  GIT_SHALLOW TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(tysk_tests test_crc32.cpp
  test_byte_io.cpp
  test_format.cpp
  test_archive.cpp
  test_lzss.cpp
  test_bit_io.cpp
  test_huffman.cpp
)
target_link_libraries(tysk_tests PRIVATE tysk_core GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(tysk_tests)
