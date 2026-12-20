#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace tysk {
inline void write_u8(std::vector<std::byte>& out, std::uint8_t value) {
  out.push_back(static_cast<std::byte>(value));
}

inline void write_u16(std::vector<std::byte>& out, std::uint16_t value) {
  out.push_back(static_cast<std::byte>(value & 0xFFu));
  out.push_back(static_cast<std::byte>((value >> 8) & 0xFFu));
}

inline void write_u32(std::vector<std::byte>& out, std::uint32_t value) {
  out.push_back(static_cast<std::byte>(value & 0xFFu));
  out.push_back(static_cast<std::byte>((value >> 8) & 0xFFu));
  out.push_back(static_cast<std::byte>((value >> 16) & 0xFFu));
  out.push_back(static_cast<std::byte>((value >> 24) & 0xFFu));
}

inline void write_u64(std::vector<std::byte>& out, std::uint64_t value) {
  for (int i = 0; i < 8; ++i) {
    out.push_back(static_cast<std::byte>((value >> (i * 8)) & 0xFFu));
  }
}

inline void write_i64(std::vector<std::byte>& out, std::int64_t value) {
  write_u64(out, static_cast<std::uint64_t>(value));
}

// The read functions do not check the size of `in`: the caller must make
// sure it holds enough bytes for the value being read.

[[nodiscard]] inline std::uint8_t read_u8(std::span<const std::byte> in) {
  return std::to_integer<std::uint8_t>(in[0]);
}

[[nodiscard]] inline std::uint16_t read_u16(std::span<const std::byte> in) {
  return static_cast<std::uint16_t>(std::to_integer<std::uint32_t>(in[0]) |
                                    std::to_integer<std::uint32_t>(in[1]) << 8);
}

[[nodiscard]] inline std::uint32_t read_u32(std::span<const std::byte> in) {
  return std::to_integer<std::uint32_t>(in[0]) |
         std::to_integer<std::uint32_t>(in[1]) << 8 |
         std::to_integer<std::uint32_t>(in[2]) << 16 |
         std::to_integer<std::uint32_t>(in[3]) << 24;
}

[[nodiscard]] inline std::uint64_t read_u64(std::span<const std::byte> in) {
  std::uint64_t result = 0;
  for (int i = 0; i < 8; ++i) {
    result |= std::to_integer<std::uint64_t>(in[i]) << (i * 8);
  }
  return result;
}

[[nodiscard]] inline std::int64_t read_i64(std::span<const std::byte> in) {
  return static_cast<std::int64_t>(read_u64(in));
}
}  // namespace tysk