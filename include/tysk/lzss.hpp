#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace tysk::lzss {
[[nodiscard]] std::vector<std::byte> compress(std::span<const std::byte> data);
[[nodiscard]] std::vector<std::byte> decompress(
    std::span<const std::byte> compressed, std::size_t original_size);
}  // namespace tysk::lzss