#include "tysk/format.hpp"

#include <cstddef>
#include <stdexcept>

#include "tysk/byte_io.hpp"

namespace tysk {
void write_header(std::vector<std::byte>& out) {
  for (auto b : kMagic) {
    write_u8(out, b);
  }
  write_u8(out, kFormatVersion);
}

void validate_header(std::span<const std::byte> in) {
  if (in.size() < kHeaderSize) {
    throw std::runtime_error("file too short to be a tysk archive");
  }
  for (std::size_t i = 0; i < kMagic.size(); ++i) {
    if (kMagic[i] != std::to_integer<std::uint8_t>(in[i])) {
      throw std::runtime_error("not a tysk archive");
    }
  }
  if (std::to_integer<std::uint8_t>(in[kMagic.size()]) != kFormatVersion) {
    throw std::runtime_error("unsupported format version");
  }
}
}  // namespace tysk