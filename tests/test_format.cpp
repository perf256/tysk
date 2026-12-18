#include <gtest/gtest.h>

#include <cstddef>
#include <stdexcept>
#include <vector>

#include "tysk/format.hpp"

TEST(Header, WrittenHeaderIsValid) {
  std::vector<std::byte> buf;
  tysk::write_header(buf);

  EXPECT_NO_THROW(tysk::validate_header(buf));
}

TEST(Header, TooShortThrows) {
  std::vector<std::byte> buf(tysk::kHeaderSize - 1);

  EXPECT_THROW(tysk::validate_header(buf), std::runtime_error);
}

TEST(Header, WrongMagicThrows) {
  std::vector<std::byte> buf;
  tysk::write_header(buf);

  buf[tysk::kMagic.size() - 1] = std::byte{'X'};
  EXPECT_THROW(tysk::validate_header(buf), std::runtime_error);
}

TEST(Header, WrongVersionThrows) {
  std::vector<std::byte> buf;
  tysk::write_header(buf);

  buf[tysk::kMagic.size()] = std::byte{2};
  EXPECT_THROW(tysk::validate_header(buf), std::runtime_error);
}