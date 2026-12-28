#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace tysk {
class BitWriter {
 public:
  void write_bit(bool bit);
  [[nodiscard]] std::vector<std::byte> finish();

 private:
  std::vector<std::byte> out_;
  std::uint8_t current_{0};
  int filled_{0};
};

class BitReader {
 public:
  explicit BitReader(std::span<const std::byte> data);

  [[nodiscard]] bool read_bit();

 private:
  std::span<const std::byte> data_;
  std::size_t pos_{0};
  int bit_{0};
};
}  // namespace tysk