#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>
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

std::string read_text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_bytes(const fs::path& path, const std::vector<std::byte>& buf) {
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(buf.data()),
            static_cast<std::streamsize>(buf.size()));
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

  ASSERT_GE(buf.size(), tysk::kHeaderSize + tysk::kFooterSize);
  EXPECT_NO_THROW(tysk::validate_header(buf));

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  EXPECT_EQ(footer.entry_count, 1u);

  const auto entry = tysk::read_entry(bytes.subspan(footer.table_offset)).entry;
  EXPECT_EQ(entry.type, tysk::EntryType::kFile);
  EXPECT_EQ(entry.offset, tysk::kHeaderSize);
  EXPECT_EQ(entry.codec, tysk::Codec::kNone);
  EXPECT_EQ(entry.original_size, content.size());
  EXPECT_EQ(entry.crc32, tysk::crc32(std::as_bytes(std::span{content})));
  EXPECT_EQ(entry.path, name);

  EXPECT_EQ(footer.table_offset, tysk::kHeaderSize + entry.size);
  EXPECT_EQ(buf.size(), tysk::kHeaderSize + entry.size + tysk::kEntryFixedSize +
                            name.size() + tysk::kFooterSize);
}

TEST(Archive, CreateFolder) {
  const fs::path source = fs::temp_directory_path() / "tysk_folder";
  const fs::path archive = fs::temp_directory_path() / "tysk_folder.tysk";
  fs::remove_all(source);
  fs::create_directories(source / "sub");

  std::ofstream(source / "a.txt", std::ios::binary) << "aaa";
  std::ofstream(source / "sub" / "b.txt", std::ios::binary) << "bb";

  tysk::create_archive(source, archive);
  const auto buf = read_all(archive);
  fs::remove_all(source);
  fs::remove(archive);

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  ASSERT_EQ(footer.entry_count, 3u);

  std::vector<std::string> paths;
  std::size_t pos = footer.table_offset;
  for (std::uint32_t i = 0; i < footer.entry_count; ++i) {
    const auto parsed = tysk::read_entry(bytes.subspan(pos));
    paths.push_back(parsed.entry.path);
    pos += parsed.bytes_read;
  }
  std::sort(paths.begin(), paths.end());

  EXPECT_EQ(paths,
            (std::vector<std::string>{"tysk_folder/a.txt", "tysk_folder/sub",
                                      "tysk_folder/sub/b.txt"}));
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
      EXPECT_EQ(parsed.entry.path, "tysk_empty_sub/empty");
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
      EXPECT_EQ(parsed.entry.path, "tysk_symlink/link");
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

TEST(Archive, RoundTripFolder) {
  const fs::path tmp = fs::temp_directory_path();
  const fs::path source = tmp / "tysk_rt_src";
  const fs::path archive = tmp / "tysk_rt.tysk";
  const fs::path dest = tmp / "tysk_rt_dst";
  fs::remove_all(source);
  fs::remove_all(dest);
  fs::create_directories(source / "sub");
  fs::create_directories(source / "empty");
  std::ofstream(source / "a.txt", std::ios::binary) << "aaa";
  std::ofstream(source / "sub" / "b.txt", std::ios::binary) << "bb";

  const auto src_time = fs::last_write_time(source / "a.txt");
  const auto src_sub_time = fs::last_write_time(source / "sub");

  tysk::create_archive(source, archive);
  tysk::extract_archive(archive, dest);
  const fs::path out = dest / "tysk_rt_src";

  const auto dst_time = fs::last_write_time(out / "a.txt");
  EXPECT_EQ(
      std::chrono::floor<std::chrono::seconds>(src_time.time_since_epoch()),
      std::chrono::floor<std::chrono::seconds>(dst_time.time_since_epoch()));
  const auto dst_sub_time = fs::last_write_time(out / "sub");
  EXPECT_EQ(
      std::chrono::floor<std::chrono::seconds>(src_sub_time.time_since_epoch()),
      std::chrono::floor<std::chrono::seconds>(
          dst_sub_time.time_since_epoch()));
  EXPECT_EQ(read_text(out / "a.txt"), "aaa");
  EXPECT_EQ(read_text(out / "sub" / "b.txt"), "bb");
  EXPECT_TRUE(fs::is_directory(out / "empty"));
  EXPECT_TRUE(fs::is_empty(out / "empty"));

  fs::remove_all(source);
  fs::remove_all(dest);
  fs::remove(archive);
}

TEST(Archive, RejectsUnsafePath) {
  const fs::path tmp = fs::temp_directory_path();
  const fs::path archive = tmp / "tysk_evil.tysk";
  const fs::path dest = tmp / "tysk_evil_dst" / "inner";
  fs::remove_all(tmp / "tysk_evil_dst");

  const std::string content = "pwned";
  std::vector<std::byte> buf;
  tysk::write_header(buf);
  for (const char c : content) {
    buf.push_back(static_cast<std::byte>(c));
  }
  const auto table_offset = buf.size();
  tysk::write_entry(buf,
                    {.type = tysk::EntryType::kFile,
                     .offset = tysk::kHeaderSize,
                     .size = content.size(),
                     .crc32 = tysk::crc32(std::as_bytes(std::span{content})),
                     .path = "../evil.txt"});
  tysk::write_footer(buf, table_offset, 1u);
  write_bytes(archive, buf);

  EXPECT_THROW(tysk::extract_archive(archive, dest), std::runtime_error);
  EXPECT_FALSE(fs::exists(tmp / "tysk_evil_dst" / "evil.txt"));

  fs::remove_all(tmp / "tysk_evil_dst");
  fs::remove(archive);
}

TEST(Archive, RejectsCorruptedData) {
  const fs::path tmp = fs::temp_directory_path();
  const fs::path source = tmp / "tysk_crc.txt";
  const fs::path archive = tmp / "tysk_crc.tysk";
  const fs::path dest = tmp / "tysk_crc_dst";
  fs::remove_all(dest);
  std::ofstream(source, std::ios::binary) << "hello";

  tysk::create_archive(source, archive);
  {
    std::fstream file(archive, std::ios::binary | std::ios::in | std::ios::out);
    file.seekp(static_cast<std::streamoff>(tysk::kHeaderSize));
    file.put('X');
  }

  EXPECT_THROW(tysk::extract_archive(archive, dest), std::runtime_error);

  fs::remove(source);
  fs::remove(archive);
  fs::remove_all(dest);
}

TEST(Archive, RoundTripCompressedFile) {
  const fs::path tmp = fs::temp_directory_path();
  const fs::path source = tmp / "tysk_big.txt";
  const fs::path archive = tmp / "tysk_big.tysk";
  const fs::path dest = tmp / "tysk_big_dst";
  fs::remove_all(dest);

  std::string text;
  for (int i = 0; i < 2000; ++i) {
    text += "the quick brown fox jumps over the lazy dog " +
            std::to_string(i % 17) + "\n";
  }
  std::ofstream(source, std::ios::binary) << text;

  tysk::create_archive(source, archive);
  const auto buf = read_all(archive);
  tysk::extract_archive(archive, dest);
  const auto restored = read_text(dest / "tysk_big.txt");

  fs::remove(source);
  fs::remove(archive);
  fs::remove_all(dest);

  const std::span<const std::byte> bytes{buf};
  const auto footer = tysk::read_footer(bytes.last(tysk::kFooterSize));
  const auto entry = tysk::read_entry(bytes.subspan(footer.table_offset)).entry;

  EXPECT_EQ(entry.codec, tysk::Codec::kLzssHuffman);
  EXPECT_EQ(entry.original_size, text.size());
  EXPECT_LT(entry.size, text.size() / 4);
  EXPECT_EQ(restored, text);
}
