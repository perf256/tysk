#include "tysk/archive.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include <version>

#include "tysk/byte_io.hpp"
#include "tysk/crc32.hpp"
#include "tysk/format.hpp"
#include "tysk/huffman.hpp"
#include "tysk/lzss.hpp"

namespace fs = std::filesystem;

namespace tysk {
namespace {
struct SourceFile {
  fs::path disk_path{};
  std::string archive_path{};
  EntryType type{};
};

std::vector<std::byte> read_file(const fs::path& path) {
  const auto size = fs::file_size(path);
  std::vector<std::byte> buf(size);

  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error("cannot open file: " + path.string());
  }

  in.read(reinterpret_cast<char*>(buf.data()),
          static_cast<std::streamsize>(size));
  in.close();
  if (!in) {
    throw std::runtime_error("cannot read file: " + path.string());
  }

  return buf;
}

void write_file(const fs::path& path, std::span<const std::byte> data) {
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    throw std::runtime_error("cannot create file: " + path.string());
  }

  out.write(reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
  out.close();
  if (!out) {
    throw std::runtime_error("cannot write file: " + path.string());
  }
}

[[nodiscard]] std::vector<std::byte> compress_data(
    std::span<const std::byte> data) {
  const auto lzss_data = lzss::compress(data);
  const auto huffman_data = huffman::compress(lzss_data);

  std::vector<std::byte> out;
  out.reserve(sizeof(std::uint64_t) + huffman_data.size());

  write_u64(out, lzss_data.size());
  out.insert(out.end(), huffman_data.begin(), huffman_data.end());

  return out;
}

[[nodiscard]] std::vector<std::byte> decompress_data(
    std::span<const std::byte> compressed, std::size_t original_size) {
  if (compressed.size() < sizeof(std::uint64_t)) {
    throw std::runtime_error("invalid tysk data: truncated");
  }

  const auto lzss_size = read_u64(compressed);
  const auto lzss_data =
      huffman::decompress(compressed.subspan(sizeof(std::uint64_t)), lzss_size);

  return lzss::decompress(lzss_data, original_size);
}

std::int64_t unix_mtime(const fs::path& path) {
  const auto time = fs::last_write_time(path);
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
  const auto sys_time =
      std::chrono::clock_cast<std::chrono::system_clock>(time);
#else
  const auto sys_time = std::chrono::file_clock::to_sys(time);
#endif
  return std::chrono::floor<std::chrono::seconds>(sys_time.time_since_epoch())
      .count();
}

fs::file_time_type to_file_time(std::int64_t seconds) {
  const std::chrono::sys_seconds sys{std::chrono::seconds{seconds}};
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
  return std::chrono::clock_cast<std::chrono::file_clock>(sys);
#else
  return std::chrono::file_clock::from_sys(sys);
#endif
}

std::uint16_t unix_mode(const fs::path& path) {
  const auto permissions = fs::symlink_status(path).permissions();
  return static_cast<std::uint16_t>(permissions & fs::perms::mask);
}

std::vector<std::byte> read_link_target(const fs::path& path) {
  const auto target = fs::read_symlink(path);
  std::vector<std::byte> buf;
  for (const auto c : target.generic_u8string()) {
    buf.push_back(static_cast<std::byte>(c));
  }
  return buf;
}

// Path relative to `base`, as UTF-8 with '/' separators.
std::string archive_path(const fs::path& path, const fs::path& base) {
  const std::u8string u8 = path.lexically_relative(base).generic_u8string();
  return {u8.begin(), u8.end()};
}

// Where an entry lands on disk inside `destination`.
fs::path entry_target(const fs::path& destination, const Entry& entry) {
  const std::u8string u8path(entry.path.begin(), entry.path.end());
  return destination / u8path;
}

bool is_safe_path(const std::string& path) {
  if (path.starts_with('/')) {
    return false;
  }
  if (path.find('\\') != std::string::npos) {
    return false;
  }
  if (path.find(':') != std::string::npos) {
    return false;
  }

  for (const auto part : std::views::split(path, '/')) {
    const std::string_view name(part.begin(), part.end());
    if (name.empty() || name == "." || name == "..") {
      return false;
    }
  }
  return true;
}

std::vector<SourceFile> collect_files(const fs::path& source) {
  std::vector<SourceFile> files{};
  const auto root = source.filename().empty() ? source.parent_path() : source;
  const auto base = root.parent_path();

  if (fs::is_regular_file(source)) {
    const std::u8string u8name = source.filename().generic_u8string();
    files.push_back(
        {source, std::string(u8name.begin(), u8name.end()), EntryType::kFile});
    return files;
  }

  for (const auto& item : fs::recursive_directory_iterator(source)) {
    const auto name = archive_path(item.path(), base);

    if (item.is_symlink()) {
      files.push_back({item.path(), name, EntryType::kSymlink});
    } else if (item.is_regular_file()) {
      files.push_back({item.path(), name, EntryType::kFile});
    } else if (item.is_directory()) {
      files.push_back({item.path(), name, EntryType::kFolder});
    }
  }
  return files;
}

std::vector<Entry> read_entry_table(std::span<const std::byte> bytes,
                                    const Footer& footer) {
  std::size_t pos = footer.table_offset;
  std::vector<Entry> entries{};

  for (std::uint32_t i = 0u; i < footer.entry_count; ++i) {
    auto parsed = read_entry(bytes.subspan(pos));
    const Entry& entry = parsed.entry;

    if (!is_safe_path(entry.path)) {
      throw std::runtime_error("invalid tysk entry: unsafe path");
    }
    if (entry.type != EntryType::kFolder &&
        (entry.offset < kHeaderSize || entry.offset > footer.table_offset ||
         entry.size > footer.table_offset - entry.offset)) {
      throw std::runtime_error("invalid tysk entry: data out of bounds");
    }

    pos += parsed.bytes_read;
    entries.push_back(std::move(parsed.entry));
  }

  if (pos != bytes.size() - kFooterSize) {
    throw std::runtime_error("invalid tysk archive: bad entry table");
  }
  return entries;
}

void extract_files(std::span<const std::byte> bytes,
                   const std::vector<Entry>& entries,
                   const fs::path& destination) {
  for (const auto& entry : entries) {
    const auto target = entry_target(destination, entry);

    if (entry.type == EntryType::kFolder) {
      fs::create_directories(target);
      continue;
    }

    fs::create_directories(target.parent_path());

    const auto stored = bytes.subspan(entry.offset, entry.size);
    if (entry.codec != Codec::kNone && entry.codec != Codec::kLzssHuffman) {
      throw std::runtime_error("invalid tysk entry: unsupported codec");
    }

    const auto data =
        entry.codec == Codec::kLzssHuffman
            ? decompress_data(stored, entry.original_size)
            : std::vector<std::byte>(stored.begin(), stored.end());
    if (entry.crc32 != crc32(data)) {
      throw std::runtime_error("invalid tysk entry: crc mismatch");
    }

    if (entry.type == EntryType::kFile) {
      write_file(target, data);
      fs::last_write_time(target, to_file_time(entry.mtime));
      fs::permissions(target, static_cast<fs::perms>(entry.mode));
    }
  }
}

// Links are created after all files, so no file is written through a link.
void create_symlinks(std::span<const std::byte> bytes,
                     const std::vector<Entry>& entries,
                     const fs::path& destination) {
  for (const auto& entry : entries) {
    if (entry.type != EntryType::kSymlink) {
      continue;
    }

    const auto data = bytes.subspan(entry.offset, entry.size);
    const std::string link_target(reinterpret_cast<const char*>(data.data()),
                                  data.size());
    if (!is_safe_path(link_target)) {
      throw std::runtime_error("invalid tysk entry: unsafe symlink target");
    }

    const std::u8string u8target(link_target.begin(), link_target.end());
    fs::create_symlink(u8target, entry_target(destination, entry));
  }
}

// Runs last: creating files or links inside a folder updates its time, and a
// folder without write permission would not let them be created at all.
// Entries are walked in reverse so nested folders go first.
void set_folder_attributes(const std::vector<Entry>& entries,
                           const fs::path& destination) {
  for (const auto& entry : entries | std::views::reverse) {
    if (entry.type != EntryType::kFolder) {
      continue;
    }

    const auto target = entry_target(destination, entry);
    std::error_code ec;
    fs::last_write_time(target, to_file_time(entry.mtime), ec);
    fs::permissions(target, static_cast<fs::perms>(entry.mode));
  }
}
}  // namespace

void create_archive(const fs::path& source, const fs::path& archive) {
  const auto files = collect_files(source);

  std::ofstream out(archive, std::ios::binary);
  if (!out) {
    throw std::runtime_error("cannot open archive: " + archive.string());
  }

  std::vector<std::byte> buf{};
  write_header(buf);

  std::vector<Entry> entries{};
  for (const auto& file : files) {
    if (file.type == EntryType::kFolder) {
      entries.push_back({.mtime = unix_mtime(file.disk_path),
                         .type = EntryType::kFolder,
                         .mode = unix_mode(file.disk_path),
                         .path = file.archive_path});
      continue;
    }

    const auto data = file.type == EntryType::kSymlink
                          ? read_link_target(file.disk_path)
                          : read_file(file.disk_path);
    const auto offset = buf.size();

    const auto compressed =
        file.type == EntryType::kFile ? compress_data(data) : data;

    const auto codec =
        compressed.size() < data.size() ? Codec::kLzssHuffman : Codec::kNone;
    const auto packed = codec == Codec::kLzssHuffman ? compressed : data;

    buf.insert(buf.end(), packed.begin(), packed.end());

    entries.push_back({.mtime = file.type == EntryType::kSymlink
                                    ? 0
                                    : unix_mtime(file.disk_path),
                       .type = file.type,
                       .mode = unix_mode(file.disk_path),
                       .offset = offset,
                       .size = packed.size(),
                       .codec = codec,
                       .original_size = data.size(),
                       .crc32 = crc32(data),
                       .path = file.archive_path});
  }

  if (entries.size() > std::numeric_limits<std::uint32_t>::max()) {
    throw std::runtime_error("unsupported count of files: " +
                             std::to_string(entries.size()));
  }

  const auto table_offset = buf.size();
  for (const auto& entry : entries) {
    write_entry(buf, entry);
  }
  write_footer(buf, table_offset, static_cast<std::uint32_t>(entries.size()));

  out.write(reinterpret_cast<const char*>(buf.data()),
            static_cast<std::streamsize>(buf.size()));
  out.close();
  if (!out) {
    throw std::runtime_error("cannot write archive: " + archive.string());
  }
}

void extract_archive(const fs::path& archive, const fs::path& destination) {
  const auto buf = read_file(archive);
  if (buf.size() < kHeaderSize + kFooterSize) {
    throw std::runtime_error("invalid tysk archive: too short");
  }

  const std::span<const std::byte> bytes{buf};
  validate_header(bytes);
  const auto footer = read_footer(bytes.last(kFooterSize));
  if (footer.table_offset < kHeaderSize ||
      footer.table_offset > bytes.size() - kFooterSize) {
    throw std::runtime_error("invalid tysk footer: bad table offset");
  }

  const auto entries = read_entry_table(bytes, footer);

  fs::create_directories(destination);
  extract_files(bytes, entries, destination);
  create_symlinks(bytes, entries, destination);
  set_folder_attributes(entries, destination);
}
}  // namespace tysk