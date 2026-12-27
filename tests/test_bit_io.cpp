#include <gtest/gtest.h>

#include <cstddef>

#include "tysk/bit_io.hpp"

TEST(BitWriter, PartialByte) {
  tysk::BitWriter w;

  w.write_bit(true);
  w.write_bit(false);
  w.write_bit(true);

  const auto out = w.finish();

  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0], std::byte{0b1010'0000});
}

TEST(BitWriter, FullByteThenPartial) {
  tysk::BitWriter w;

  for (int i = 0; i < 4; ++i) {
    w.write_bit(true);
  }
  for (int i = 0; i < 4; ++i) {
    w.write_bit(false);
  }
  w.write_bit(true);

  const auto out = w.finish();

  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0], std::byte{0b1111'0000});
  EXPECT_EQ(out[1], std::byte{0b1000'0000});
}

TEST(BitReader, MostSignificantFirst) {
  const std::vector<std::byte> data{std::byte{0b1010'0000}};
  tysk::BitReader r{data};

  EXPECT_TRUE(r.read_bit());
  EXPECT_FALSE(r.read_bit());
  EXPECT_TRUE(r.read_bit());
  for (int i = 0; i < 5; ++i) {
    EXPECT_FALSE(r.read_bit());
  }
}

TEST(BitReader, CrossesByteBoundary) {
  const std::vector<std::byte> data{std::byte{0b0000'0000},
                                    std::byte{0b1000'0000}};
  tysk::BitReader r{data};

  for (int i = 0; i < 8; ++i) {
    EXPECT_FALSE(r.read_bit());
  }
  EXPECT_TRUE(r.read_bit());
}

TEST(BitReader, EmptyThrows) {
  tysk::BitReader r{{}};

  EXPECT_THROW(static_cast<void>(r.read_bit()), std::runtime_error);
}

TEST(BitReader, ThrowsAfterLastByte) {
  const std::vector<std::byte> data{std::byte{0b1111'1111}};
  tysk::BitReader r{data};

  for (int i = 0; i < 8; ++i) {
    EXPECT_TRUE(r.read_bit());
  }
  EXPECT_THROW(static_cast<void>(r.read_bit()), std::runtime_error);
}

TEST(BitReader, RoundTripWithWriter) {
  const std::vector<bool> bits{true, false, true, true,  false, false,
                               true, false, true, false, true};
  tysk::BitWriter w;
  for (const bool bit : bits) {
    w.write_bit(bit);
  }
  const auto out = w.finish();

  tysk::BitReader r{out};
  for (const bool bit : bits) {
    EXPECT_EQ(r.read_bit(), bit);
  }
}