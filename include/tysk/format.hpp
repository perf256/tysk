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

void write_header(std::vector<std::byte>& out);

void validate_header(std::span<const std::byte> in);
}  // namespace tysk