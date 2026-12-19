#include "tysk/format.hpp"

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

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

void write_entry(std::vector<std::byte>& out, const Entry& entry) {
  if (entry.path.size() > std::numeric_limits<std::uint16_t>::max()) {
    throw std::runtime_error("invalid tysk entry: path too long");
  }

  write_i64(out, entry.mtime);
  write_u8(out, static_cast<std::uint8_t>(entry.type));
  write_u16(out, entry.mode);
  write_u64(out, entry.offset);
  write_u64(out, entry.size);
  write_u32(out, entry.crc32);
  write_u16(out, static_cast<std::uint16_t>(entry.path.size()));

  for (auto c : entry.path) {
    write_u8(out, static_cast<std::uint8_t>(c));
  }
}

ParsedEntry read_entry(std::span<const std::byte> in) {
  if (in.size() < kEntryFixedSize) {
    throw std::runtime_error("invalid tysk entry: too short");
  }

  Entry entry{};
  std::size_t pos = 0;

  entry.mtime = read_i64(in);
  pos += sizeof(std::int64_t);

  const auto raw_type = read_u8(in.subspan(pos));
  pos += sizeof(std::uint8_t);
  if (raw_type > static_cast<std::uint8_t>(EntryType::kSymlink)) {
    throw std::runtime_error("invalid tysk entry: bad type");
  }
  entry.type = static_cast<EntryType>(raw_type);

  const auto mode = read_u16(in.subspan(pos));
  pos += sizeof(std::uint16_t);
  if (mode > kModeMask) {
    throw std::runtime_error("invalid tysk entry: bad mode");
  }
  entry.mode = mode;

  entry.offset = read_u64(in.subspan(pos));
  pos += sizeof(std::uint64_t);

  entry.size = read_u64(in.subspan(pos));
  pos += sizeof(std::uint64_t);

  entry.crc32 = read_u32(in.subspan(pos));
  pos += sizeof(std::uint32_t);

  if (entry.type == EntryType::kFolder &&
      (entry.offset != 0 || entry.size != 0 || entry.crc32 != 0)) {
    throw std::runtime_error("invalid tysk entry: folder with data");
  }
  if (entry.type == EntryType::kSymlink && entry.size == 0) {
    throw std::runtime_error("invalid tysk entry: symlink without size");
  }

  const std::uint16_t path_len = read_u16(in.subspan(pos));
  pos += sizeof(std::uint16_t);
  if (path_len == 0) {
    throw std::runtime_error("invalid tysk entry: empty path");
  }
  if (path_len > in.subspan(pos).size()) {
    throw std::runtime_error("invalid tysk entry: path out of bounds");
  }

  entry.path = std::string(
      reinterpret_cast<const char*>(in.subspan(pos).data()), path_len);
  pos += path_len;

  return ParsedEntry{std::move(entry), pos};
}
}  // namespace tysk