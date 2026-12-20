#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "tysk/byte_io.hpp"

TEST(ByteIo, WriteU32LittleEndian) {
  std::vector<std::byte> out;
  tysk::write_u32(out, 0x12345678u);

  const std::vector<std::byte> expected = {std::byte{0x78}, std::byte{0x56},
                                           std::byte{0x34}, std::byte{0x12}};
  EXPECT_EQ(out, expected);
}

TEST(ByteIo, ReadU32LittleEndian) {
  const std::vector<std::byte> in = {std::byte{0x78}, std::byte{0x56},
                                     std::byte{0x34}, std::byte{0x12}};
  EXPECT_EQ(tysk::read_u32(in), 0x12345678u);
}

TEST(ByteIo, RoundTripI64) {
  std::vector<std::byte> buf;
  tysk::write_i64(buf, -1);

  EXPECT_EQ(tysk::read_i64(buf), -1);
}

TEST(ByteIo, RoundTripI64Min) {
  const std::int64_t min_val = std::numeric_limits<std::int64_t>::min();
  std::vector<std::byte> buf;
  tysk::write_i64(buf, min_val);

  EXPECT_EQ(tysk::read_i64(buf), min_val);
}

TEST(ByteIo, RoundTripU64Max) {
  const std::uint64_t max_val = std::numeric_limits<std::uint64_t>::max();
  std::vector<std::byte> buf;
  tysk::write_u64(buf, max_val);

  EXPECT_EQ(tysk::read_u64(buf), max_val);
}

TEST(ByteIo, RoundTripU16Max) {
  const std::uint16_t max_val = std::numeric_limits<std::uint16_t>::max();
  std::vector<std::byte> buf;
  tysk::write_u16(buf, max_val);

  EXPECT_EQ(tysk::read_u16(buf), max_val);
}
