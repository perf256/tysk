# tysk archive format, version 1

This document describes the on-disk layout of a `.tysk` archive.
Each file is stored either as is or compressed, see [Codecs](#codecs).

## Conventions

- All integers are **little-endian**.
- `u8`, `u16`, `u32`, `u64` are unsigned integers of 1, 2, 4 and 8 bytes.
  `i64` is a signed 8-byte integer (two's complement).
- Offsets are absolute: counted in bytes from the start of the archive.
- Anything of variable length is written as its length first, then its bytes.

## Layout

```
+------------------+  offset 0
| Header           |  5 bytes
+------------------+
| File data        |  stored data of all files, one after another
+------------------+  table_offset
| Entry table      |  entry_count entries
+------------------+
| Footer           |  16 bytes, always the last 16 bytes of the archive
+------------------+
```

The entry table is written at the end, after the data. This way the
archive can be written in one pass: the size and CRC of a file are known
only after the whole file has been read.

## Header

| Field   | Type     | Value                                 |
|---------|----------|---------------------------------------|
| magic   | 4 bytes  | `T` `Y` `S` `K` (`54 59 53 4B`)        |
| version | `u8`     | `1`                                   |

`magic` is stored as four bytes, not as a number, so it reads as `TYSK`
in a hex dump.

## File data

The stored data of each file, with no separators or padding. Depending on
the entry's `codec` it is the file contents unchanged or compressed.
Where each file's data starts and how long it is comes from the entry table.

## Entry table

`entry_count` entries, one right after another. Each entry describes
a file, a folder or a symbolic link:

| Field         | Type             | Meaning                                       |
|---------------|------------------|-----------------------------------------------|
| mtime         | `i64`            | last modification time, see below             |
| type          | `u8`             | `0` = file, `1` = folder, `2` = symlink       |
| mode          | `u16`            | permission bits, see below                    |
| offset        | `u64`            | where the entry's stored data starts          |
| size          | `u64`            | size of the stored data in bytes              |
| codec         | `u8`             | how the data is stored, see [Codecs](#codecs) |
| original_size | `u64`            | size of the data before compression           |
| crc32         | `u32`            | CRC-32 (IEEE) of the original data            |
| path_len      | `u16`            | length of `path` in bytes                     |
| path          | `path_len` bytes | relative path, UTF-8, see below               |

An entry takes `42 + path_len` bytes. All fixed-size fields come first,
so a reader can read the first 42 bytes at once and then the path.

`crc32` is computed over the **original** data, not the stored one, so it
also checks that decompression gave back exactly what was archived.

### Folders

- A folder entry has no data: its `offset`, `size`, `codec`,
  `original_size` and `crc32` are `0`.
- Every folder has an entry, including folders that contain files.
  This way its `mode` and `mtime` are restored on extraction.

### Symbolic links

- The link itself is stored, not the file or folder it points to.
- Its data is the link target: a path in UTF-8 with `/` as the separator,
  stored in the file data area like file contents, with `offset`, `size`
  and `crc32` describing it.
- The target is never compressed: `codec` is `0`.
- The target must not be empty, so `size` is never `0`.

### Paths

- UTF-8, `/` as the separator on every OS (also on Windows).
- Relative to the archived folder, e.g. `photos/trip/a.jpg`.
- Must not be empty, must not start with `/` or a drive letter,
  and must not contain `.` or `..` components.

### Permissions

- `mode` holds the Unix permission bits: `rwx` for owner, group and others
  plus setuid, setgid and sticky, e.g. `0644` or `0755` (octal).
- Only the lowest 12 bits are used (`07777`); the higher bits must be `0`.
- On Windows the writer stores what the standard library reports, and the
  reader applies it as far as the system allows.
- For symlinks `mode` is stored but ignored on extraction.

### Modification time

- Unix time: seconds since 1970-01-01 00:00:00 UTC.
- Signed, so dates before 1970 can be stored as negative numbers.
- Precision is one second; fractions of a second are dropped.

## Codecs

| Value | Name          | Stored data                                   |
|-------|---------------|-----------------------------------------------|
| `0`   | none          | the original data, unchanged                  |
| `1`   | LZSS          | an LZSS stream, see below                     |
| `2`   | Huffman       | a Huffman stream, see below                   |
| `3`   | LZSS+Huffman  | an LZSS stream, compressed again with Huffman |

- With codec `0`, `size` equals `original_size`.
- The writer compresses every file with codec `3`. If the result is not
  smaller than the original, the file is stored with codec `0` instead,
  so small or already compressed files (JPEG, PDF, ZIP) never grow.
- Codecs `1` and `2` are defined for completeness; the current reader
  supports only `0` and `3`.

### LZSS stream

The data is a sequence of tokens. Each token is either a **literal**
(one byte copied as is) or a **match** (a copy of bytes already output).

Tokens come in groups of up to 8, each group preceded by a **flags** byte:

```
[flags][token 0]...[token 7][flags][token 8]...
```

- Bit `i` of the flags byte (bit `0` is the lowest) describes token `i` of
  the group: `0` = literal, `1` = match.
- A literal is 1 byte.
- A match is 3 bytes: `offset` (`u16`) and `length` (`u8`).
  It copies `length` bytes starting `offset` bytes back from the current
  end of the output, one byte at a time, so a match may overlap the bytes
  it is producing (e.g. `a` + match(1, 5) gives `aaaaaa`).
- `offset` is `1`–`65535`, `length` is `3`–`255`.
- Decoding stops after `original_size` bytes, so the last flags byte may
  describe fewer than 8 tokens.

### Huffman stream

```
+------------------+
| Code lengths     |  256 bytes, one per byte value 0–255
+------------------+
| Bit stream       |  codes of all bytes, one after another
+------------------+
```

- Each code length is `0`–`64`. `0` means the byte value does not occur.
- Codes are **canonical**: they are derived from the lengths alone. Sort
  the byte values by code length, then by value; the first gets a code of
  all zeros, each next one of the same length the previous code `+ 1`;
  when the length grows, add `1` and shift left by the difference.
- If only one byte value occurs, its code length is `1`.
- Bits are packed into bytes starting from the most significant bit.
  The last byte is padded with `0` bits.
- Decoding stops after `original_size` bytes, so the padding is never read
  as a code.

### LZSS+Huffman data

```
+------------------+
| lzss_size        |  u64: size of the LZSS stream
+------------------+
| Huffman stream   |  decodes to lzss_size bytes of LZSS stream
+------------------+
```

To decompress: decode the Huffman stream into `lzss_size` bytes, then
decode those bytes as an LZSS stream into `original_size` bytes.

## Footer

| Field        | Type     | Meaning                              |
|--------------|----------|--------------------------------------|
| table_offset | `u64`    | where the entry table starts         |
| entry_count  | `u32`    | number of entries in the table       |
| magic        | 4 bytes  | `T` `Y` `S` `K`, same as the header  |

## Reading an archive

1. Read the header. Check `magic` and that `version` is supported.
2. Read the last 16 bytes (the footer). Check `magic`.
3. Seek to `table_offset` and read `entry_count` entries.
4. For each folder entry: create the folder.
5. For each file entry: seek to `offset`, read `size` bytes, decompress
   them according to `codec` into `original_size` bytes, compute the
   CRC-32 of the result and compare it with `crc32`.
6. For each symlink entry: read and check its target the same way, then
   create the link. Links are created **after** all files, so no file is
   ever written through a link from the same archive.
7. Set `mode` and `mtime` on every extracted file, and `mode` on every
   folder.
8. Set `mtime` on folders **last**, after all files and links, going from
   the deepest folders up: creating anything inside a folder updates its
   time.

## Validation

The archive may be damaged or crafted on purpose. A reader must reject it if:

- either `magic` is wrong, or `version` is unknown;
- the archive is shorter than header + footer (21 bytes);
- the entry table does not fit between `table_offset` and the footer,
  or does not end exactly where the footer starts;
- an entry has a `type` other than `0`, `1` or `2`;
- an entry has `mode` bits set above `07777`;
- an entry has a `codec` other than `0`–`3`, or one the reader
  does not support;
- an entry has `codec` `0` and `size` different from `original_size`;
- a folder entry has a non-zero `offset`, `size`, `codec`,
  `original_size` or `crc32`;
- for a file or symlink entry, `offset < 5` or
  `offset + size > table_offset` (check without integer overflow);
- a symlink entry has `size` `0`, a `codec` other than `0`, or its target
  is absolute or points outside the target folder;
- `path_len` is 0, or a path breaks the rules above (protects against
  writing outside the target folder, a.k.a. "zip slip");
- the stored data does not decompress into exactly `original_size` bytes:
  the stream ends too early, an LZSS match points before the start or past
  `original_size`, a Huffman code length is above `64`, or the bits do not
  form a valid code;
- a file's CRC-32 does not match.

## Example

An archive with a file `a.txt` that contains `hi` (mode `0644`) and an empty
folder `logs` (mode `0755`), both modified at 2026-12-17 00:00:00 UTC
(116 bytes in total). `hi` is too short to compress, so it is stored with
codec `0`:

```
0000: 54 59 53 4b 01 68 69 00 26 23 6b 00 00 00 00 00
0010: a4 01 05 00 00 00 00 00 00 00 02 00 00 00 00 00
0020: 00 00 00 02 00 00 00 00 00 00 00 ac 2a 93 d8 05
0030: 00 61 2e 74 78 74 00 26 23 6b 00 00 00 00 01 ed
0040: 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0050: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 04 00
0060: 6c 6f 67 73 07 00 00 00 00 00 00 00 02 00 00 00
0070: 54 59 53 4b
```

| Bytes    | Field         | Value                     |
|----------|---------------|---------------------------|
| 0–3      | magic         | `TYSK`                    |
| 4        | version       | `1`                       |
| 5–6      | file data     | `hi`                      |
|          | **entry 1**   |                           |
| 7–14     | mtime         | `1797465600`              |
| 15       | type          | `0` (file)                |
| 16–17    | mode          | `0644`                    |
| 18–25    | offset        | `5`                       |
| 26–33    | size          | `2`                       |
| 34       | codec         | `0` (none)                |
| 35–42    | original_size | `2`                       |
| 43–46    | crc32         | `0xD8932AAC`              |
| 47–48    | path_len      | `5`                       |
| 49–53    | path          | `a.txt`                   |
|          | **entry 2**   |                           |
| 54–61    | mtime         | `1797465600`              |
| 62       | type          | `1` (folder)              |
| 63–64    | mode          | `0755`                    |
| 65–72    | offset        | `0`                       |
| 73–80    | size          | `0`                       |
| 81       | codec         | `0`                       |
| 82–89    | original_size | `0`                       |
| 90–93    | crc32         | `0`                       |
| 94–95    | path_len      | `4`                       |
| 96–99    | path          | `logs`                    |
|          | **footer**    |                           |
| 100–107  | table_offset  | `7`                       |
| 108–111  | entry_count   | `2`                       |
| 112–115  | magic         | `TYSK`                    |