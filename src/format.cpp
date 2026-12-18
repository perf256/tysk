#include "tysk/format.hpp"

#include <cstddef>
#include <stdexcept>

#include "tysk/byte_io.hpp"

namespace tysk {
namespace {
void write_magic(std::vector<std::byte>& out) {
  for (auto b : kMagic) {
    write_u8(out, b);
  }
}

bool has_magic(std::span<const std::byte> in) {
  if (in.size() < kMagic.size()) {
    return false;
  }

  for (std::size_t i = 0; i < kMagic.size(); ++i) {
    if (kMagic[i] != std::to_integer<std::uint8_t>(in[i])) {
      return false;
    }
  }
  return true;
}
}  // namespace

void write_header(std::vector<std::byte>& out) {
  write_magic(out);
  write_u8(out, kFormatVersion);
}

void validate_header(std::span<const std::byte> in) {
  if (in.size() < kHeaderSize) {
    throw std::runtime_error("invalid tysk header: too short");
  }
  if (!has_magic(in)) {
    throw std::runtime_error("invalid tysk header: bad magic");
  }
  if (std::to_integer<std::uint8_t>(in[kMagic.size()]) != kFormatVersion) {
    throw std::runtime_error("invalid tysk header: unsupported version");
  }
}

void write_footer(std::vector<std::byte>& out, std::uint64_t table_offset,
                  std::uint32_t entry_count) {
  write_u64(out, table_offset);
  write_u32(out, entry_count);
  write_magic(out);
}

Footer read_footer(std::span<const std::byte> in) {
  if (in.size() != kFooterSize) {
    throw std::runtime_error("invalid tysk footer: wrong size");
  }
  if (!has_magic(in.subspan(kFooterSize - kMagic.size()))) {
    throw std::runtime_error("invalid tysk footer: bad magic");
  }
  return Footer{read_u64(in), read_u32(in.subspan(sizeof(std::uint64_t)))};
}
}  // namespace tysk