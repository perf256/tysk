#include "tysk/lzss.hpp"

#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include "tysk/byte_io.hpp"

namespace tysk::lzss {
namespace {
constexpr std::size_t kWindowSize = std::numeric_limits<uint16_t>::max();
constexpr std::size_t kMinMatch = 3;
constexpr std::size_t kMaxMatch = std::numeric_limits<uint8_t>::max();
}  // namespace

std::vector<std::byte> decompress(std::span<const std::byte> compressed,
                                  std::size_t original_size) {
  std::vector<std::byte> out;
  out.reserve(original_size);

  std::size_t pos = 0;
  while (out.size() < original_size) {
    if (pos >= compressed.size()) {
      throw std::runtime_error("invalid lzss data: truncated");
    }

    const auto flags = read_u8(compressed.subspan(pos));
    ++pos;

    for (int bit = 0; bit < 8 && out.size() < original_size; ++bit) {
      const bool is_literal = ((flags >> bit) & 1u) == 0;
      if (is_literal) {
        if (pos >= compressed.size()) {
          throw std::runtime_error("invalid lzss data: truncated");
        }

        out.push_back(compressed[pos]);
        ++pos;
      } else {
        if (compressed.size() - pos < 3) {
          throw std::runtime_error("invalid lzss data: truncated");
        }

        const auto offset = read_u16(compressed.subspan(pos));
        pos += 2;
        const auto length = read_u8(compressed.subspan(pos));
        ++pos;

        if (offset == 0 || offset > out.size()) {
          throw std::runtime_error("invalid lzss data: bad offset");
        }
        if (length > original_size - out.size() || length < kMinMatch) {
          throw std::runtime_error("invalid lzss data: bad length");
        }

        for (std::size_t i = 0; i < length; ++i) {
          const std::byte value = out[out.size() - offset];
          out.push_back(value);
        }
      }
    }
  }
  return out;
}

std::vector<std::byte> compress(std::span<const std::byte> data) {
  std::vector<std::byte> out;

  std::size_t pos = 0;
  std::size_t flags_pos = 0;
  int bit = 0;

  while (pos < data.size()) {
    if (bit == 0) {
      flags_pos = out.size();
      out.push_back(std::byte{0});
    }

    std::size_t best_len = 0;
    std::size_t best_offset = 0;
    const std::size_t start = (pos > kWindowSize) ? pos - kWindowSize : 0;

    for (std::size_t candidate = start; candidate < pos; ++candidate) {
      std::size_t len = 0;

      while (pos + len < data.size() && len < kMaxMatch &&
             data[candidate + len] == data[pos + len]) {
        ++len;
      }

      if (len > best_len) {
        best_len = len;
        best_offset = pos - candidate;
      }
    }

    if (best_len >= kMinMatch) {
      out[flags_pos] |= std::byte{1} << bit;
      write_u16(out, static_cast<std::uint16_t>(best_offset));
      write_u8(out, static_cast<std::uint8_t>(best_len));
      pos += best_len;
    } else {
      out.push_back(data[pos]);
      ++pos;
    }

    bit = (bit + 1) % 8;
  }
  return out;
}
}  // namespace tysk::lzss