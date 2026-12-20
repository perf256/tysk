#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <string_view>

#include "tysk/crc32.hpp"

namespace {
std::span<const std::byte> bytes(std::string_view s) {
  return std::as_bytes(std::span{s});
}
}  // namespace

TEST(Crc32, CheckValue) {
  EXPECT_EQ(tysk::crc32(bytes("123456789")), 0xCBF43926u);
}

TEST(Crc32, EmptyData) { EXPECT_EQ(tysk::crc32({}), 0u); }

TEST(Crc32, ChunkedEqualsWhole) {
  const auto data = bytes("123456789");
  const auto first = tysk::crc32(data.first(4));
  EXPECT_EQ(tysk::crc32(data.subspan(4), first), tysk::crc32(data));
}