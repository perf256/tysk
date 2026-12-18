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

TEST(Footer, RoundTrip) {
  std::vector<std::byte> buf;
  tysk::write_footer(buf, 0x0102030405060708u, 42u);

  const tysk::Footer footer = tysk::read_footer(buf);

  EXPECT_EQ(footer.table_offset, 0x0102030405060708u);
  EXPECT_EQ(footer.entry_count, 42u);
}

TEST(Footer, TooShortThrows) {
  std::vector<std::byte> buf(tysk::kFooterSize - 1);

  EXPECT_THROW(tysk::read_footer(buf), std::runtime_error);
}

TEST(Footer, TooLongThrows) {
  std::vector<std::byte> buf(tysk::kFooterSize + 1);

  EXPECT_THROW(tysk::read_footer(buf), std::runtime_error);
}

TEST(Footer, WrongMagicThrows) {
  std::vector<std::byte> buf;
  tysk::write_footer(buf, 0x0102030405060708u, 42u);

  buf[tysk::kFooterSize - 1] = std::byte{'X'};
  EXPECT_THROW(tysk::read_footer(buf), std::runtime_error);
}
