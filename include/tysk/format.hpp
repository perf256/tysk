#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace tysk {
inline constexpr std::array<std::uint8_t, 4> kMagic = {'T', 'Y', 'S', 'K'};
inline constexpr std::uint8_t kFormatVersion = 1;
inline constexpr std::uint16_t kModeMask = 07777;

inline constexpr std::size_t kHeaderSize =
    kMagic.size() + sizeof(kFormatVersion);
inline constexpr std::size_t kFooterSize =
    sizeof(std::uint64_t) + sizeof(std::uint32_t) + kMagic.size();

// mtime, type, mode, offset, size, codec, original_size, crc32, path_len (the
// path itself follows).
inline constexpr std::size_t kEntryFixedSize =
    sizeof(std::int64_t) + sizeof(std::uint8_t) + sizeof(std::uint16_t) +
    sizeof(std::uint64_t) + sizeof(std::uint64_t) + sizeof(std::uint8_t) +
    sizeof(std::uint64_t) + sizeof(std::uint32_t) + sizeof(std::uint16_t);

struct Footer {
  std::uint64_t table_offset{};
  std::uint32_t entry_count{};
};

enum class EntryType : std::uint8_t { kFile = 0, kFolder = 1, kSymlink = 2 };

enum class Codec : std::uint8_t {
  kNone = 0,
  kLzss = 1,
  kHuffman = 2,
  kLzssHuffman = 3
};

struct Entry {
  std::int64_t mtime{};
  EntryType type{};
  std::uint16_t mode{};
  std::uint64_t offset{};
  std::uint64_t size{};
  Codec codec{};
  std::uint64_t original_size{};
  std::uint32_t crc32{};
  std::string path{};
};

struct ParsedEntry {
  Entry entry{};
  std::size_t bytes_read{};
};

void write_header(std::vector<std::byte>& out);
void validate_header(std::span<const std::byte> in);

void write_footer(std::vector<std::byte>& out, std::uint64_t table_offset,
                  std::uint32_t entry_count);
[[nodiscard]] Footer read_footer(std::span<const std::byte> in);

void write_entry(std::vector<std::byte>& out, const Entry& entry);
[[nodiscard]] ParsedEntry read_entry(std::span<const std::byte> in);
}  // namespace tysk