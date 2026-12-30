# tysk

A cross-platform command-line file archiver written in C++20 from scratch:
its own archive format and its own compression codecs (LZSS and Huffman),
with no third-party compression libraries.

This is a learning project.

## Features

- Archives a single file or a whole folder tree, including empty folders
  and symbolic links.
- Compresses files with LZSS followed by Huffman coding. Files that would
  not get smaller (tiny files, JPEG, PDF, ZIP) are stored as is.
- Restores permissions and modification times of files and folders.
- Checks every file with CRC-32 on extraction.
- Rejects damaged or crafted archives, including paths and symlinks that
  point outside the destination folder ("zip slip").
- Works on Linux, Windows and macOS; CI builds and tests all three.

## Building

You need CMake and a C++20 compiler (GCC, Clang or MSVC).
GoogleTest is downloaded automatically for the tests.

```sh
cmake -S . -B build
cmake --build build
```

Run the tests:

```sh
cd build
ctest
```

## Usage

```
tysk c <source> [archive]         create an archive
tysk x <archive> [destination]    extract an archive
tysk help                         show this help
```

Examples:

```sh
tysk c photos                 # creates photos.tysk
tysk c photos backup.tysk     # creates backup.tysk
tysk x photos.tysk            # extracts into the current folder
tysk x photos.tysk out        # extracts into out/
```

The archive keeps the top-level folder, so `tysk x photos.tysk` recreates
`photos/` with everything inside it.

## How it works

An archive is a header, the data of all files one after another, a table
of entries describing them and a footer pointing to that table. Each file
is compressed on its own:

1. **LZSS** replaces repeated byte sequences with short back-references
   (offset, length), found with hash chains.
2. **Huffman coding** then gives frequent bytes short bit codes and rare
   bytes long ones, using canonical codes so that only code lengths are
   stored.

The full byte-level description is in [docs/format.md](docs/format.md).

## Project layout

```
include/tysk/   public headers
src/            implementation and the CLI (main.cpp)
tests/          GoogleTest tests
docs/           archive format specification
```

## Current limitations

- Each file and the whole archive are held in memory, so very large files
  are limited by the available RAM.
- Every compressed file carries its own 256-byte Huffman table, which costs
  a lot on many small files.
- Everything runs on a single thread.

## Roadmap

- Smaller Huffman tables and lazy matching in LZSS for better compression.
- A faster table-based Huffman decoder.
- Block-based streaming, so files of any size fit in a fixed amount of
  memory.
- Multithreaded compression of blocks with a custom thread pool.

## License

[MIT](LICENSE)