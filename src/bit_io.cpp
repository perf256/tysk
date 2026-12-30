#include "tysk/bit_io.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace tysk {
void BitWriter::write_bit(bool bit) {
  current_ = static_cast<std::uint8_t>((current_ << 1) | bit);
  ++filled_;

  if (filled_ == 8) {
    out_.push_back(std::byte{current_});
    current_ = 0;
    filled_ = 0;
  }
}

std::vector<std::byte> BitWriter::finish() {
  if (filled_ > 0) {
    current_ = static_cast<std::uint8_t>(current_ << (8 - filled_));
    out_.push_back(std::byte{current_});
  }
  return std::move(out_);
}

BitReader::BitReader(std::span<const std::byte> data) : data_(data) {}

bool BitReader::read_bit() {
  if (pos_ >= data_.size()) {
    throw std::runtime_error("invalid bit stream: truncated");
  }

  const int bit = (std::to_integer<int>(data_[pos_]) >> (7 - bit_)) & 1;
  ++bit_;

  if (bit_ == 8) {
    ++pos_;
    bit_ = 0;
  }
  return bit != 0;
}
}  // namespace tysk