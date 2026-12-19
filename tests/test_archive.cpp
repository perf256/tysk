#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "tysk/archive.hpp"
#include "tysk/crc32.hpp"
#include "tysk/format.hpp"

namespace fs = std::filesystem;

namespace {

std::vector<std::byte> read_all(const fs::path& path) {
  const auto size = fs::file_size(path);
  std::vector<std::byte> buf(size);
  std::ifstream in(path, std::ios::binary);
  in.read(reinterpret_cast<char*>(buf.data()),
          static_cast<std::streamsize>(size));
  return buf;
}

}  // namespace

TEST(Archive, CreateSingleFile) {
  const std::string_view content = "hello";
  const std::string name = "tysk_hello.txt";
  const fs::path source = fs::temp_directory_path() / name;
  const fs::path archive = fs::temp_directory_path() / "tysk_single.tysk";

  {
    std::ofstream out(source, std::ios::binary);
    out << content;
  }

  tysk::create_archive(source, archive);
  const auto buf = read_all(archive);
  fs::remove(source);
  fs::remove(archive);

  ASSERT_EQ(buf.size(), tysk::kHeaderSize + content.size() +
                            tysk::kEntryFixedSize + name.size() +
                            tysk::kFooterSize);
  EXPECT_NO_THROW(tysk::validate_header(buf));

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  EXPECT_EQ(footer.table_offset, tysk::kHeaderSize + content.size());
  EXPECT_EQ(footer.entry_count, 1u);

  const auto entry = tysk::read_entry(bytes.subspan(footer.table_offset)).entry;
  EXPECT_EQ(entry.type, tysk::EntryType::kFile);
  EXPECT_EQ(entry.offset, tysk::kHeaderSize);
  EXPECT_EQ(entry.size, content.size());
  EXPECT_EQ(entry.crc32, tysk::crc32(std::as_bytes(std::span{content})));
  EXPECT_EQ(entry.path, name);
}

TEST(Archive, CreateFolder) {
  const fs::path source = fs::temp_directory_path() / "tysk_folder";
  const fs::path archive = fs::temp_directory_path() / "tysk_folder.tysk";
  fs::remove_all(source);
  fs::create_directories(source / "sub");

  {
    std::ofstream(source / "a.txt", std::ios::binary) << "aaa";
    std::ofstream(source / "sub" / "b.txt", std::ios::binary) << "bb";
  }

  tysk::create_archive(source, archive);
  const auto buf = read_all(archive);
  fs::remove_all(source);
  fs::remove(archive);

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  ASSERT_EQ(footer.entry_count, 2u);

  std::vector<std::string> paths;
  std::size_t pos = footer.table_offset;
  for (std::uint32_t i = 0; i < footer.entry_count; ++i) {
    const auto parsed = tysk::read_entry(bytes.subspan(pos));
    paths.push_back(parsed.entry.path);
    pos += parsed.bytes_read;
  }
  std::sort(paths.begin(), paths.end());

  EXPECT_EQ(paths, (std::vector<std::string>{"a.txt", "sub/b.txt"}));
}

TEST(Archive, CreateFolderWithEmptySubfolder) {
  const fs::path source = fs::temp_directory_path() / "tysk_empty_sub";
  const fs::path archive = fs::temp_directory_path() / "tysk_empty_sub.tysk";
  fs::remove_all(source);
  fs::create_directories(source / "empty");
  std::ofstream(source / "a.txt", std::ios::binary) << "aaa";

  tysk::create_archive(source, archive);
  const auto buf = read_all(archive);
  fs::remove_all(source);
  fs::remove(archive);

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  ASSERT_EQ(footer.entry_count, 2u);

  bool found_folder = false;
  std::size_t pos = footer.table_offset;
  for (std::uint32_t i = 0; i < footer.entry_count; ++i) {
    const auto parsed = tysk::read_entry(bytes.subspan(pos));
    if (parsed.entry.type == tysk::EntryType::kFolder) {
      EXPECT_EQ(parsed.entry.path, "empty");
      found_folder = true;
    }
    pos += parsed.bytes_read;
  }
  EXPECT_TRUE(found_folder);
}

TEST(Archive, CreateFolderWithSymlink) {
  const fs::path source = fs::temp_directory_path() / "tysk_symlink";
  const fs::path archive = fs::temp_directory_path() / "tysk_symlink.tysk";
  fs::remove_all(source);
  fs::create_directories(source);
  std::ofstream(source / "a.txt", std::ios::binary) << "aaa";

  std::error_code ec;
  fs::create_symlink("a.txt", source / "link", ec);
  if (ec) {
    fs::remove_all(source);
    GTEST_SKIP() << "cannot create symlinks here: " << ec.message();
  }

  tysk::create_archive(source, archive);
  const auto buf = read_all(archive);
  fs::remove_all(source);
  fs::remove(archive);

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  ASSERT_EQ(footer.entry_count, 2u);

  bool found_link = false;
  std::size_t pos = footer.table_offset;
  for (std::uint32_t i = 0; i < footer.entry_count; ++i) {
    const auto parsed = tysk::read_entry(bytes.subspan(pos));
    if (parsed.entry.type == tysk::EntryType::kSymlink) {
      EXPECT_EQ(parsed.entry.path, "link");
      const auto target = bytes.subspan(parsed.entry.offset, parsed.entry.size);
      EXPECT_EQ(std::string(reinterpret_cast<const char*>(target.data()),
                            target.size()),
                "a.txt");
      found_link = true;
    }
    pos += parsed.bytes_read;
  }
  EXPECT_TRUE(found_link);
}