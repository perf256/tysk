#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace tysk {
inline constexpr std::array<std::uint8_t, 4> kMagic = {'T', 'Y', 'S', 'K'};
inline constexpr std::uint8_t kFormatVersion = 1;

inline constexpr std::size_t kHeaderSize =
    kMagic.size() + sizeof(kFormatVersion);
inline constexpr std::size_t kFooterSize =
    sizeof(std::uint64_t) + sizeof(std::uint32_t) + kMagic.size();

struct Footer {
  std::uint64_t table_offset{};
  std::uint32_t entry_count{};
};

void write_header(std::vector<std::byte>& out);
void validate_header(std::span<const std::byte> in);

void write_footer(std::vector<std::byte>& out, std::uint64_t table_offset,
                  std::uint32_t entry_count);
Footer read_footer(std::span<const std::byte> in);
}  // namespace tysk