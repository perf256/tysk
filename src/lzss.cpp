#include "tysk/lzss.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include "tysk/byte_io.hpp"

namespace tysk::lzss {
namespace {
constexpr std::size_t kWindowSize = std::numeric_limits<std::uint16_t>::max();
constexpr std::size_t kMinMatch = 3;
constexpr std::size_t kMaxMatch = std::numeric_limits<std::uint8_t>::max();

// Knuth's multiplicative hash: 2^32 divided by the golden ratio.
constexpr std::uint32_t kHashMultiplier = 2654435761u;
constexpr std::size_t kHashBits = 15;
constexpr std::size_t kHashSize = std::size_t{1} << kHashBits;
constexpr std::size_t kNoPos = std::numeric_limits<std::size_t>::max();
constexpr std::size_t kMatchSize = sizeof(std::uint16_t) + sizeof(std::uint8_t);

// Hashes the three bytes at `pos` into [0, 2^kHashBits). Does not check
// bounds: the caller must make sure that `pos + 2 < data.size()`.
std::uint32_t hash3(std::span<const std::byte> data, std::size_t pos) {
  std::uint32_t value = std::to_integer<std::uint32_t>(data[pos]) << 16 |
                        std::to_integer<std::uint32_t>(data[pos + 1]) << 8 |
                        std::to_integer<std::uint32_t>(data[pos + 2]);
  value *= kHashMultiplier;
  return value >> (32 - kHashBits);
}

void insert_position(std::span<const std::byte> data, std::size_t pos,
                     std::vector<std::size_t>& head,
                     std::vector<std::size_t>& prev) {
  if (pos + kMinMatch > data.size()) {
    return;
  }

  const auto h = hash3(data, pos);
  prev[pos & kWindowSize] = head[h];
  head[h] = pos;
}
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
        if (compressed.size() - pos < kMatchSize) {
          throw std::runtime_error("invalid lzss data: truncated");
        }

        const auto offset = read_u16(compressed.subspan(pos));
        pos += sizeof(std::uint16_t);
        const auto length = read_u8(compressed.subspan(pos));
        pos += sizeof(std::uint8_t);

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
  std::vector<std::size_t> head(kHashSize, kNoPos);
  std::vector<std::size_t> prev(kWindowSize + 1, kNoPos);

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

    if (pos + kMinMatch <= data.size()) {
      const auto h = hash3(data, pos);
      std::size_t candidate = head[h];

      while (candidate != kNoPos && pos - candidate <= kWindowSize) {
        std::size_t len = 0;
        while (pos + len < data.size() && len < kMaxMatch &&
               data[candidate + len] == data[pos + len]) {
          ++len;
        }

        if (len > best_len) {
          best_len = len;
          best_offset = pos - candidate;
        }

        const std::size_t next = prev[candidate & kWindowSize];
        if (next >= candidate) {
          break;
        }
        candidate = next;
      }
    }

    if (best_len >= kMinMatch) {
      out[flags_pos] |= std::byte{1} << bit;
      write_u16(out, static_cast<std::uint16_t>(best_offset));
      write_u8(out, static_cast<std::uint8_t>(best_len));

      for (std::size_t i = 0; i < best_len; ++i) {
        insert_position(data, pos + i, head, prev);
      }
      pos += best_len;
    } else {
      out.push_back(data[pos]);
      insert_position(data, pos, head, prev);
      ++pos;
    }

    bit = (bit + 1) % 8;
  }
  return out;
}
}  // namespace tysk::lzss