#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "tysk/format.hpp"

TEST(Header, WrittenHeaderIsValid) {
  std::vector<std::byte> buf;
  tysk::write_header(buf);

  EXPECT_NO_THROW(tysk::validate_header(buf));
}

TEST(Header, TooShortThrows) {
  std::vector<std::byte> buf(tysk::kHeaderSize - 1);

  EXPECT_THROW(tysk::validate_header(buf), std::runtime_error);
}

TEST(Header, WrongMagicThrows) {
  std::vector<std::byte> buf;
  tysk::write_header(buf);

  buf[tysk::kMagic.size() - 1] = std::byte{'X'};
  EXPECT_THROW(tysk::validate_header(buf), std::runtime_error);
}

TEST(Header, WrongVersionThrows) {
  std::vector<std::byte> buf;
  tysk::write_header(buf);

  buf[tysk::kMagic.size()] = std::byte{2};
  EXPECT_THROW(tysk::validate_header(buf), std::runtime_error);
}

TEST(Footer, RoundTrip) {
  std::vector<std::byte> buf;
  tysk::write_footer(buf, 0x0102030405060708u, 42u);

  const tysk::Footer footer = tysk::read_footer(buf);

  EXPECT_EQ(footer.table_offset, 0x0102030405060708u);
  EXPECT_EQ(footer.entry_count, 42u);
}

TEST(Footer, TooShortThrows) {
  std::vector<std::byte> buf(tysk::kFooterSize - 1);

  EXPECT_THROW(static_cast<void>(tysk::read_footer(buf)), std::runtime_error);
}

TEST(Footer, TooLongThrows) {
  std::vector<std::byte> buf(tysk::kFooterSize + 1);

  EXPECT_THROW(static_cast<void>(tysk::read_footer(buf)), std::runtime_error);
}

TEST(Footer, WrongMagicThrows) {
  std::vector<std::byte> buf;
  tysk::write_footer(buf, 0x0102030405060708u, 42u);

  buf[tysk::kFooterSize - 1] = std::byte{'X'};
  EXPECT_THROW(static_cast<void>(tysk::read_footer(buf)), std::runtime_error);
}

TEST(Entry, RoundTripFile) {
  std::vector<std::byte> buf;
  const tysk::Entry original{.mtime = 1797465600,
                             .type = tysk::EntryType::kFile,
                             .mode = 0644,
                             .offset = 0x1122334455667788u,
                             .size = 0x0102030405060708u,
                             .codec = tysk::Codec::kLzssHuffman,
                             .original_size = 0x1020304050607080u,
                             .crc32 = 0xDEADBEEFu,
                             .path = "docs/звіт.txt"};

  tysk::write_entry(buf, original);
  const auto parsed = tysk::read_entry(buf);

  EXPECT_EQ(parsed.entry.mtime, original.mtime);
  EXPECT_EQ(parsed.entry.type, original.type);
  EXPECT_EQ(parsed.entry.mode, original.mode);
  EXPECT_EQ(parsed.entry.offset, original.offset);
  EXPECT_EQ(parsed.entry.size, original.size);
  EXPECT_EQ(parsed.entry.codec, original.codec);
  EXPECT_EQ(parsed.entry.original_size, original.original_size);
  EXPECT_EQ(parsed.entry.crc32, original.crc32);
  EXPECT_EQ(parsed.entry.path, original.path);
  EXPECT_EQ(parsed.bytes_read, buf.size());
}

TEST(Entry, RoundTripFolder) {
  std::vector<std::byte> buf;
  const tysk::Entry original{
      .mtime = 1797465600, .type = tysk::EntryType::kFolder, .path = "logs"};

  tysk::write_entry(buf, original);
  const auto parsed = tysk::read_entry(buf);

  EXPECT_EQ(parsed.entry.type, original.type);
  EXPECT_EQ(parsed.entry.path, original.path);
  EXPECT_EQ(parsed.entry.offset, 0u);
  EXPECT_EQ(parsed.entry.size, 0u);
  EXPECT_EQ(parsed.entry.crc32, 0u);
  EXPECT_EQ(parsed.bytes_read, buf.size());
}

TEST(Entry, TooShortThrows) {
  const std::vector<std::byte> buf(tysk::kEntryFixedSize - 1);

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, BadTypeThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(
      buf, tysk::Entry{.type = tysk::EntryType::kFile, .path = "a.txt"});
  buf[sizeof(std::int64_t)] = std::byte{99};

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, FolderWithDataThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(
      buf, tysk::Entry{
               .type = tysk::EntryType::kFolder, .size = 1u, .path = "logs"});

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, EmptyPathThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(buf, tysk::Entry{.type = tysk::EntryType::kFile});

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, PathOutOfBoundsThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(
      buf, tysk::Entry{.type = tysk::EntryType::kFile, .path = "a.txt"});
  buf.pop_back();

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, WritePathTooLongThrows) {
  std::vector<std::byte> buf;
  const tysk::Entry entry{
      .type = tysk::EntryType::kFile,
      .path = std::string(std::numeric_limits<std::uint16_t>::max() + 1, 'a')};

  EXPECT_THROW(tysk::write_entry(buf, entry), std::runtime_error);
}

TEST(Entry, SymlinkWithoutSizeThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(buf, {.type = tysk::EntryType::kSymlink,
                          .offset = tysk::kHeaderSize,
                          .size = 0u,
                          .path = "link"});

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, CompressedSymlinkThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(buf, {.type = tysk::EntryType::kSymlink,
                          .offset = tysk::kHeaderSize,
                          .size = 5u,
                          .codec = tysk::Codec::kLzssHuffman,
                          .original_size = 5u,
                          .path = "link"});

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}

TEST(Entry, BadModeThrows) {
  std::vector<std::byte> buf;
  tysk::write_entry(buf, {.type = tysk::EntryType::kFile,
                          .mode = tysk::kModeMask + 1,
                          .path = "a.txt"});

  EXPECT_THROW(static_cast<void>(tysk::read_entry(buf)), std::runtime_error);
}