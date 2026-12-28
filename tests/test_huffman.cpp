#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "tysk/huffman.hpp"

namespace {
std::string to_string(std::span<const std::byte> data) {
  return {reinterpret_cast<const char*>(data.data()), data.size()};
}

std::string repeated_text() {
  std::string text;
  for (int i = 0; i < 50; ++i) {
    text += "the quick brown fox jumps over the lazy dog. ";
  }
  return text;
}
}  // namespace

TEST(HuffmanCompress, RoundTripEmpty) {
  const auto compressed = tysk::huffman::compress({});
  const auto decompressed = tysk::huffman::decompress(compressed, 0);

  EXPECT_EQ(compressed.size(), 256u);
  EXPECT_TRUE(decompressed.empty());
}

TEST(HuffmanCompress, RoundTripSingleSymbol) {
  const std::string text(1000, 'a');
  const auto data = std::as_bytes(std::span{text});

  const auto compressed = tysk::huffman::compress(data);
  const auto decompressed = tysk::huffman::decompress(compressed, text.size());

  // Table + 1 bit per byte.
  EXPECT_EQ(compressed.size(), 256u + 1000u / 8);
  EXPECT_EQ(to_string(decompressed), text);
}

TEST(HuffmanCompress, RoundTripText) {
  const std::string text = repeated_text();
  const auto data = std::as_bytes(std::span{text});

  const auto compressed = tysk::huffman::compress(data);
  const auto decompressed = tysk::huffman::decompress(compressed, text.size());

  EXPECT_LT(compressed.size(), data.size());
  EXPECT_EQ(to_string(decompressed), text);
}

TEST(HuffmanCompress, RoundTripRandom) {
  std::mt19937 rng{42};
  std::vector<std::byte> data(1000);
  for (auto& b : data) {
    b = static_cast<std::byte>(rng());
  }

  const auto compressed = tysk::huffman::compress(data);
  const auto decompressed = tysk::huffman::decompress(compressed, data.size());

  EXPECT_EQ(decompressed, data);
}

TEST(HuffmanCompress, RoundTripAllBytes) {
  // Every byte value, each a different number of times.
  std::vector<std::byte> data;
  for (int value = 0; value < 256; ++value) {
    for (int i = 0; i <= value % 7; ++i) {
      data.push_back(static_cast<std::byte>(value));
    }
  }

  const auto compressed = tysk::huffman::compress(data);
  const auto decompressed = tysk::huffman::decompress(compressed, data.size());

  EXPECT_EQ(decompressed, data);
}

TEST(HuffmanDecompress, TruncatedTableThrows) {
  const std::vector<std::byte> compressed(255);

  EXPECT_THROW(static_cast<void>(tysk::huffman::decompress(compressed, 0)),
               std::runtime_error);
}

TEST(HuffmanDecompress, CodeTooLongThrows) {
  std::vector<std::byte> compressed(256);
  compressed['a'] = std::byte{65};

  EXPECT_THROW(static_cast<void>(tysk::huffman::decompress(compressed, 1)),
               std::runtime_error);
}

TEST(HuffmanDecompress, NoCodesThrows) {
  // All lengths are 0, so no bit sequence can ever match a symbol.
  const std::vector<std::byte> compressed(256 + 16);

  EXPECT_THROW(static_cast<void>(tysk::huffman::decompress(compressed, 1)),
               std::runtime_error);
}

TEST(HuffmanDecompress, TruncatedBitsThrows) {
  const std::string text = repeated_text();
  auto compressed = tysk::huffman::compress(std::as_bytes(std::span{text}));
  compressed.resize(compressed.size() - 10);

  EXPECT_THROW(
      static_cast<void>(tysk::huffman::decompress(compressed, text.size())),
      std::runtime_error);
}