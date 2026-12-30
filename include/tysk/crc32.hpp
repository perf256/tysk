#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace tysk {
[[nodiscard]] std::uint32_t crc32(std::span<const std::byte> data,
                                  std::uint32_t crc = 0);
}  // namespace tysk
