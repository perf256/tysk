#include "tysk/format.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "tysk/byte_io.hpp"

namespace tysk {
namespace {
void write_magic(std::vector<std::byte>& out) {
  for (const auto b : kMagic) {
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
  if (read_u8(in.subspan(kMagic.size())) != kFormatVersion) {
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
  write_u8(out, static_cast<std::uint8_t>(entry.codec));
  write_u64(out, entry.original_size);
  write_u32(out, entry.crc32);
  write_u16(out, static_cast<std::uint16_t>(entry.path.size()));

  for (const auto c : entry.path) {
    write_u8(out, static_cast<std::uint8_t>(c));
  }
}

ParsedEntry read_entry(std::span<const std::byte> in) {
  if (in.size() < kEntryFixedSize) {
    throw std::runtime_error("invalid tysk entry: too short");
  }

  Entry entry{};
  std::size_t pos = 0;

  entry.mtime = read_i64(in.subspan(pos));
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

  const auto raw_codec = read_u8(in.subspan(pos));
  pos += sizeof(std::uint8_t);
  if (raw_codec > static_cast<std::uint8_t>(Codec::kLzssHuffman)) {
    throw std::runtime_error("invalid tysk entry: bad codec");
  }
  entry.codec = static_cast<Codec>(raw_codec);

  entry.original_size = read_u64(in.subspan(pos));
  pos += sizeof(std::uint64_t);

  entry.crc32 = read_u32(in.subspan(pos));
  pos += sizeof(std::uint32_t);

  if (entry.type == EntryType::kFolder &&
      (entry.offset != 0 || entry.size != 0 || entry.codec != Codec::kNone ||
       entry.original_size != 0 || entry.crc32 != 0)) {
    throw std::runtime_error("invalid tysk entry: folder with data");
  }
  if (entry.type == EntryType::kSymlink && entry.size == 0) {
    throw std::runtime_error("invalid tysk entry: symlink without size");
  }
  if (entry.type == EntryType::kSymlink && entry.codec != Codec::kNone) {
    throw std::runtime_error("invalid tysk entry: compressed symlink");
  }
  if (entry.codec == Codec::kNone && entry.size != entry.original_size) {
    throw std::runtime_error("invalid tysk entry: size mismatch");
  }

  const auto path_len = read_u16(in.subspan(pos));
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