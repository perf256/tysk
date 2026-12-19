#include "tysk/archive.hpp"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include <version>

#include "tysk/crc32.hpp"
#include "tysk/format.hpp"

namespace fs = std::filesystem;

namespace tysk {
namespace {
struct SourceFile {
  fs::path disk_path{};
  std::string archive_path;
  EntryType type;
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

std::int64_t unix_mtime(const fs::path& path) {
  const auto time = fs::last_write_time(path);
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
  const auto sys_time =
      std::chrono::clock_cast<std::chrono::system_clock>(time);
#else
  const auto sys_time = std::chrono::file_clock::to_sys(time);
#endif
  return std::chrono::duration_cast<std::chrono::seconds>(
             sys_time.time_since_epoch())
      .count();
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
}  // namespace

void create_archive(const fs::path& source, const fs::path& archive) {
  std::vector<SourceFile> files{};

  if (fs::is_regular_file(source)) {
    const std::u8string u8name = source.filename().generic_u8string();
    files.push_back(
        {source, std::string(u8name.begin(), u8name.end()), EntryType::kFile});
  } else {
    for (const auto& item : fs::recursive_directory_iterator(source)) {
      if (item.is_symlink()) {
        const std::u8string u8name =
            item.path().lexically_relative(source).generic_u8string();
        files.push_back({item.path(), std::string(u8name.begin(), u8name.end()),
                         EntryType::kSymlink});
      } else if (item.is_regular_file()) {
        const std::u8string u8name =
            item.path().lexically_relative(source).generic_u8string();
        files.push_back({item.path(), std::string(u8name.begin(), u8name.end()),
                         EntryType::kFile});
      } else if (item.is_directory() && fs::is_empty(item.path())) {
        const std::u8string u8name =
            item.path().lexically_relative(source).generic_u8string();
        files.push_back({item.path(), std::string(u8name.begin(), u8name.end()),
                         EntryType::kFolder});
      }
    }
  }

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
    auto offset = buf.size();
    buf.insert(buf.end(), data.begin(), data.end());

    const Entry entry{.mtime = file.type == EntryType::kSymlink
                                   ? 0
                                   : unix_mtime(file.disk_path),
                      .type = file.type,
                      .mode = unix_mode(file.disk_path),
                      .offset = offset,
                      .size = data.size(),
                      .crc32 = crc32(data),
                      .path = file.archive_path};
    entries.push_back(entry);
  }

  const auto table_offset = buf.size();

  for (const auto& entry : entries) {
    write_entry(buf, entry);
  }

  if (entries.size() > std::numeric_limits<std::uint32_t>::max()) {
    throw std::runtime_error("unsupported count of files: " +
                             std::to_string(entries.size()));
  }

  write_footer(buf, table_offset, static_cast<std::uint32_t>(entries.size()));

  out.write(reinterpret_cast<const char*>(buf.data()), buf.size());
  out.close();
  if (!out) {
    throw std::runtime_error("cannot write archive: " + archive.string());
  }
}
}  // namespace tysk