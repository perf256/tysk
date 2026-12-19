# tysk archive format, version 1

This document describes the on-disk layout of a `.tysk` archive.
Version 1 stores files **without compression**.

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
| File data        |  contents of all files, one after another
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

The contents of each file, unchanged, with no separators or padding.
Where each file starts and how long it is comes from the entry table.

## Entry table

`entry_count` entries, one right after another. Each entry describes
a file, a folder or a symbolic link:

| Field    | Type                | Meaning                                       |
|----------|---------------------|-----------------------------------------------|
| mtime    | `i64`               | last modification time, see below             |
| type     | `u8`                | `0` = file, `1` = folder, `2` = symlink       |
| offset   | `u64`               | where the entry's data starts                 |
| size     | `u64`               | size of the entry's data in bytes             |
| crc32    | `u32`               | CRC-32 (IEEE) of the entry's data             |
| path_len | `u16`               | length of `path` in bytes                     |
| path     | `path_len` bytes    | relative path, UTF-8, see below               |

An entry takes `31 + path_len` bytes. All fixed-size fields come first,
so a reader can read the first 31 bytes at once and then the path.

### Folders

- A folder entry has no data: its `offset`, `size` and `crc32` are `0`.
- Folders that contain files are created from the files' paths and need
  no entry. A writer must add an entry for every **empty** folder,
  otherwise it is lost on extraction.

### Symbolic links

- The link itself is stored, not the file or folder it points to.
- Its data is the link target: a path in UTF-8 with `/` as the separator,
  stored in the file data area like file contents, with `offset`, `size`
  and `crc32` describing it.
- The target must not be empty, so `size` is never `0`.

### Paths

- UTF-8, `/` as the separator on every OS (also on Windows).
- Relative to the archived folder, e.g. `photos/trip/a.jpg`.
- Must not be empty, must not start with `/` or a drive letter,
  and must not contain `.` or `..` components.

### Modification time

- Unix time: seconds since 1970-01-01 00:00:00 UTC.
- Signed, so dates before 1970 can be stored as negative numbers.
- Precision is one second; fractions of a second are dropped.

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
5. For each file entry: seek to `offset`, read `size` bytes, compute the
   CRC-32 and compare it with `crc32`.
6. For each symlink entry: read and check its target the same way, then
   create the link. Links are created **after** all files, so no file is
   ever written through a link from the same archive.
7. Set `mtime` on every extracted file and folder.

## Validation

The archive may be damaged or crafted on purpose. A reader must reject it if:

- either `magic` is wrong, or `version` is unknown;
- the archive is shorter than header + footer (21 bytes);
- the entry table does not fit between `table_offset` and the footer,
  or does not end exactly where the footer starts;
- an entry has a `type` other than `0`, `1` or `2`;
- a folder entry has a non-zero `offset`, `size` or `crc32`;
- for a file or symlink entry, `offset < 5` or
  `offset + size > table_offset` (check without integer overflow);
- a symlink entry has `size` `0`, or its target is absolute or points
  outside the target folder;
- `path_len` is 0, or a path breaks the rules above (protects against
  writing outside the target folder, a.k.a. "zip slip");
- a file's CRC-32 does not match.

## Example

An archive with a file `a.txt` that contains `hi` and an empty folder
`logs`, both modified at 2026-12-17 00:00:00 UTC (94 bytes in total):

```
0000: 54 59 53 4b 01 68 69 00 26 23 6b 00 00 00 00 00
0010: 05 00 00 00 00 00 00 00 02 00 00 00 00 00 00 00
0020: ac 2a 93 d8 05 00 61 2e 74 78 74 00 26 23 6b 00
0030: 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00
0040: 00 00 00 00 00 00 00 00 04 00 6c 6f 67 73 07 00
0050: 00 00 00 00 00 00 02 00 00 00 54 59 53 4b
```

| Bytes   | Field        | Value                     |
|---------|--------------|---------------------------|
| 0–3     | magic        | `TYSK`                    |
| 4       | version      | `1`                       |
| 5–6     | file data    | `hi`                      |
|         | **entry 1**  |                           |
| 7–14    | mtime        | `1797465600`              |
| 15      | type         | `0` (file)                |
| 16–23   | offset       | `5`                       |
| 24–31   | size         | `2`                       |
| 32–35   | crc32        | `0xD8932AAC`              |
| 36–37   | path_len     | `5`                       |
| 38–42   | path         | `a.txt`                   |
|         | **entry 2**  |                           |
| 43–50   | mtime        | `1797465600`              |
| 51      | type         | `1` (folder)              |
| 52–59   | offset       | `0`                       |
| 60–67   | size         | `0`                       |
| 68–71   | crc32        | `0`                       |
| 72–73   | path_len     | `4`                       |
| 74–77   | path         | `logs`                    |
|         | **footer**   |                           |
| 78–85   | table_offset | `7`                       |
| 86–89   | entry_count  | `2`                       |
| 90–93   | magic        | `TYSK`                    |

## Not supported in version 1

- compression (planned: per-file codec and stored vs. original size);
- permissions;
- modification time of folders that contain files (they have no entry).