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
| mode     | `u16`               | permission bits, see below                    |
| offset   | `u64`               | where the entry's data starts                 |
| size     | `u64`               | size of the entry's data in bytes             |
| crc32    | `u32`               | CRC-32 (IEEE) of the entry's data             |
| path_len | `u16`               | length of `path` in bytes                     |
| path     | `path_len` bytes    | relative path, UTF-8, see below               |

An entry takes `33 + path_len` bytes. All fixed-size fields come first,
so a reader can read the first 33 bytes at once and then the path.

### Folders

- A folder entry has no data: its `offset`, `size` and `crc32` are `0`.
- Every folder has an entry, including folders that contain files.
  This way its `mode` and `mtime` are restored on extraction.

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
- a folder entry has a non-zero `offset`, `size` or `crc32`;
- for a file or symlink entry, `offset < 5` or
  `offset + size > table_offset` (check without integer overflow);
- a symlink entry has `size` `0`, or its target is absolute or points
  outside the target folder;
- `path_len` is 0, or a path breaks the rules above (protects against
  writing outside the target folder, a.k.a. "zip slip");
- a file's CRC-32 does not match.

## Example

An archive with a file `a.txt` that contains `hi` (mode `0644`) and an empty
folder `logs` (mode `0755`), both modified at 2026-12-17 00:00:00 UTC
(98 bytes in total):

```
0000: 54 59 53 4b 01 68 69 00 26 23 6b 00 00 00 00 00
0010: a4 01 05 00 00 00 00 00 00 00 02 00 00 00 00 00
0020: 00 00 ac 2a 93 d8 05 00 61 2e 74 78 74 00 26 23
0030: 6b 00 00 00 00 01 ed 01 00 00 00 00 00 00 00 00
0040: 00 00 00 00 00 00 00 00 00 00 00 00 04 00 6c 6f
0050: 67 73 07 00 00 00 00 00 00 00 02 00 00 00 54 59
0060: 53 4b
```

| Bytes   | Field        | Value                     |
|---------|--------------|---------------------------|
| 0–3     | magic        | `TYSK`                    |
| 4       | version      | `1`                       |
| 5–6     | file data    | `hi`                      |
|         | **entry 1**  |                           |
| 7–14    | mtime        | `1797465600`              |
| 15      | type         | `0` (file)                |
| 16–17   | mode         | `0644`                    |
| 18–25   | offset       | `5`                       |
| 26–33   | size         | `2`                       |
| 34–37   | crc32        | `0xD8932AAC`              |
| 38–39   | path_len     | `5`                       |
| 40–44   | path         | `a.txt`                   |
|         | **entry 2**  |                           |
| 45–52   | mtime        | `1797465600`              |
| 53      | type         | `1` (folder)              |
| 54–55   | mode         | `0755`                    |
| 56–63   | offset       | `0`                       |
| 64–71   | size         | `0`                       |
| 72–75   | crc32        | `0`                       |
| 76–77   | path_len     | `4`                       |
| 78–81   | path         | `logs`                    |
|         | **footer**   |                           |
| 82–89   | table_offset | `7`                       |
| 90–93   | entry_count  | `2`                       |
| 94–97   | magic        | `TYSK`                    |

## Not supported in version 1

- compression (planned: per-file codec and stored vs. original size).