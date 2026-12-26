#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "tysk/lzss.hpp"

namespace {
std::vector<std::byte> bytes(std::initializer_list<std::uint8_t> values) {
  std::vector<std::byte> out;
  for (const auto v : values) {
    out.push_back(std::byte{v});
  }
  return out;
}

std::string to_string(std::span<const std::byte> data) {
  return {reinterpret_cast<const char*>(data.data()), data.size()};
}
}  // namespace

TEST(LzssDecompress, Empty) {
  EXPECT_TRUE(tysk::lzss::decompress({}, 0).empty());
}

TEST(LzssDecompress, LiteralsOnly) {
  const auto in = bytes({0x00, 'h', 'i'});

  EXPECT_EQ(to_string(tysk::lzss::decompress(in, 2)), "hi");
}

TEST(LzssDecompress, Match) {
  // a b c + (offset 3, length 6)
  const auto in = bytes({0x08, 'a', 'b', 'c', 3, 0, 6});

  EXPECT_EQ(to_string(tysk::lzss::decompress(in, 9)), "abcabcabc");
}

TEST(LzssDecompress, OverlappingMatch) {
  // a + (offset 1, length 5)
  const auto in = bytes({0x02, 'a', 1, 0, 5});

  EXPECT_EQ(to_string(tysk::lzss::decompress(in, 6)), "aaaaaa");
}

TEST(LzssDecompress, SecondFlagByte) {
  // 9 literals need two flag bytes.
  const auto in =
      bytes({0x00, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 0x00, 'i'});

  EXPECT_EQ(to_string(tysk::lzss::decompress(in, 9)), "abcdefghi");
}

TEST(LzssDecompress, MissingFlagByteThrows) {
  EXPECT_THROW(static_cast<void>(tysk::lzss::decompress({}, 1)),
               std::runtime_error);
}

TEST(LzssDecompress, MissingLiteralThrows) {
  const auto in = bytes({0x00, 'h'});

  EXPECT_THROW(static_cast<void>(tysk::lzss::decompress(in, 2)),
               std::runtime_error);
}

TEST(LzssDecompress, TruncatedMatchThrows) {
  const auto in = bytes({0x02, 'a', 1, 0});

  EXPECT_THROW(static_cast<void>(tysk::lzss::decompress(in, 6)),
               std::runtime_error);
}

TEST(LzssDecompress, ZeroOffsetThrows) {
  const auto in = bytes({0x02, 'a', 0, 0, 3});

  EXPECT_THROW(static_cast<void>(tysk::lzss::decompress(in, 4)),
               std::runtime_error);
}

TEST(LzssDecompress, OffsetBeforeStartThrows) {
  const auto in = bytes({0x02, 'a', 2, 0, 3});

  EXPECT_THROW(static_cast<void>(tysk::lzss::decompress(in, 4)),
               std::runtime_error);
}

TEST(LzssDecompress, TooLongMatchThrows) {
  const auto in = bytes({0x02, 'a', 1, 0, 200});

  EXPECT_THROW(static_cast<void>(tysk::lzss::decompress(in, 6)),
               std::runtime_error);
}

TEST(LzssCompress, RoundTripText) {
  const std::string_view text = "abcabcabc";
  const auto data = std::as_bytes(std::span{text});

  const auto compressed = tysk::lzss::compress(data);
  const auto decompressed = tysk::lzss::decompress(compressed, text.size());

  EXPECT_LT(compressed.size(), data.size());
  EXPECT_EQ(to_string(decompressed), text);
}

TEST(LzssCompress, RoundTripEmpty) {
  const auto compressed = tysk::lzss::compress({});
  const auto decompressed = tysk::lzss::decompress(compressed, 0);

  EXPECT_TRUE(compressed.empty());
  EXPECT_TRUE(decompressed.empty());
}

TEST(LzssCompress, RoundTripLongRun) {
  const std::string text(1000, 'a');
  const auto data = std::as_bytes(std::span{text});

  const auto compressed = tysk::lzss::compress(data);
  const auto decompressed = tysk::lzss::decompress(compressed, text.size());

  EXPECT_LT(compressed.size(), data.size());
  EXPECT_EQ(to_string(decompressed), text);
}

TEST(LzssCompress, RoundTripRandom) {
  std::mt19937 rng(67);
  std::vector<std::byte> data(1000);

  for (auto& b : data) {
    b = static_cast<std::byte>(rng());
  }

  const auto compressed = tysk::lzss::compress(data);
  const auto decompressed = tysk::lzss::decompress(compressed, data.size());

  EXPECT_EQ(decompressed, data);
}

TEST(LzssCompress, RoundTripLarge) {
  std::mt19937 rng{42};
  std::vector<std::byte> block(1000);
  for (auto& b : block) {
    b = static_cast<std::byte>(rng());
  }

  // ~1 MB of repeats, much larger than the window.
  std::vector<std::byte> data;
  while (data.size() < 1'000'000) {
    data.insert(data.end(), block.begin(), block.end());
    data.push_back(static_cast<std::byte>(rng()));
  }

  const auto compressed = tysk::lzss::compress(data);
  const auto decompressed = tysk::lzss::decompress(compressed, data.size());

  EXPECT_LT(compressed.size(), data.size());
  EXPECT_EQ(decompressed, data);
}
