#!/usr/bin/env python3
"""Create a WarpIN (.wpi) archive from a staged installation tree.

The format is implemented directly from the WarpIN sources
(include/wiarchive/wiarchive.h and src/wiarchive/wiarchiverw.cpp): a fixed
archive header, one header per package, then a WIFileHeader immediately
followed by the (bzip2-compressed or stored) file data for every file.  The
installation script is plain WIS text which is bzip2-compressed and stored in
the archive header area.  No OS/2 host tools (wic.exe) are required.

Usage:
  make_wpi.py --output FILE.wpi --root STAGING_DIR --script FILE.wis
              [--version 2.2.0] [--app-name "Vacuum Chat"]
"""

import argparse
import bz2
import os
import re
import struct
import sys
import time

# WIArcHeader: 4 magic bytes, short, 256+64+64+128 chars, five shorts/longs.
ARC_HEADER = struct.Struct("<4s h 256s 64s 64s 128s h h h H H i")
# WIPackHeader: two shorts, three longs, 32-byte package name.
PACK_HEADER = struct.Struct("<h h i i i 32s")
# WIFileHeader is stored with #pragma pack(1).
FILE_HEADER = struct.Struct("<H h h h i i I 256s I I B")

ARC_MAGIC = bytes((0x77, 0x04, 0x02, 0xBE))  # WI_VERIFY1..4
WIFH_MAGIC = 0xF012
WI_REVISION_NEEDED = 3
WI_OS_OS2 = 1
CRC_POLY = 0xEBD88320  # WarpIN's _crctable generator uses this value
CRC_INIT = 0xFFFFFFFF
PACKAGE_NUMBER = 1


def _crc_table():
    table = []
    for i in range(256):
        r = i
        for _ in range(8):
            r = (r >> 1) ^ CRC_POLY if r & 1 else r >> 1
        table.append(r)
    return table


CRC_TABLE = _crc_table()


def crc32_warpin(data):
    crc = CRC_INIT
    for byte in data:
        crc = CRC_TABLE[(crc ^ byte) & 0xFF] ^ (crc >> 8)
    return (crc ^ CRC_INIT) & 0xFFFFFFFF


def _fixed(text, size):
    """Encode a header string in the code page WarpIN expects (Latin-1)."""
    raw = text.encode("latin-1", "replace")[: size - 1]
    return raw + b"\0" * (size - len(raw))


def _archive_paths(root, exclude=()):
    """Yield (archive name, absolute path) pairs in a stable order."""
    result = []
    for base, dirs, files in os.walk(root):
        dirs.sort()
        for name in sorted(files):
            full = os.path.join(base, name)
            rel = os.path.relpath(full, root).replace(os.sep, "\\")
            if rel.split("\\", 1)[0] in exclude:
                continue
            result.append((rel, full))
    result.sort(key=lambda item: item[0].lower())
    return result


def _compress(data):
    """Return (method, payload) exactly as WIArchiveRW does (level 1)."""
    packed = bz2.compress(data, 1)
    if len(packed) >= len(data):
        return 0, data
    return 1, packed


def write_wpi(output, root, script, version, app_name, exclude=()):
    entries = _archive_paths(root, exclude)
    if not entries:
        raise RuntimeError("staging directory is empty: " + root)

    with open(script, "rb") as handle:
        # WarpIN includes the terminating NUL in usScriptOrig.
        script_data = handle.read().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
        if not script_data.endswith(b"\0"):
            script_data += b"\0"
    if len(script_data) > 0xFFFF:
        raise RuntimeError("WIS script exceeds 64 KiB")
    # WIC always stores the script compressed, even when that makes it larger.
    script_payload = bz2.compress(script_data, 1)

    numbers = [int(part) for part in re.findall(r"\d+", version)][:3]
    while len(numbers) < 3:
        numbers.append(0)

    header = ARC_HEADER.pack(
        ARC_MAGIC,
        WI_REVISION_NEEDED,
        _fixed("", 256),
        _fixed(app_name, 64),
        _fixed("Andreas Peters", 64),
        _fixed("https://github.com/andreaspeters/vacuum-chat", 128),
        numbers[0],
        WI_OS_OS2,
        1,  # one package
        len(script_data),
        len(script_payload),
        0,  # lExtended
    )
    assert len(header) == ARC_HEADER.size == 0x214

    os.makedirs(os.path.dirname(os.path.abspath(output)), exist_ok=True)
    with open(output, "wb") as out:
        out.write(header)
        # WarpIN reads the compressed script directly after the archive header.
        out.write(script_payload)
        pack_offset = out.tell()
        out.write(PACK_HEADER.pack(PACKAGE_NUMBER, 0, 0, 0, 0, b"Vacuum\0"))

        first_file_offset = out.tell()
        orig_total = 0
        comp_total = 0
        for name, path in entries:
            with open(path, "rb") as handle:
                data = handle.read()
            method, payload = _compress(data)
            stat = os.stat(path)
            stamp = int(stat.st_mtime) & 0xFFFFFFFF
            encoded_name = name.encode("latin-1", "replace")[:255]
            out.write(
                FILE_HEADER.pack(
                    WIFH_MAGIC,
                    0,  # checksum, unused by WarpIN
                    method,
                    PACKAGE_NUMBER,
                    len(data),
                    len(payload),
                    crc32_warpin(data),
                    encoded_name + b"\0" * (256 - len(encoded_name)),
                    stamp,
                    stamp,
                    0,  # extended information
                )
            )
            out.write(payload)
            orig_total += len(data)
            comp_total += len(payload)

        # The package header is rewritten once the file offsets are known.
        out.seek(pack_offset)
        out.write(
            PACK_HEADER.pack(
                PACKAGE_NUMBER,
                len(entries),
                first_file_offset,
                orig_total,
                comp_total,
                b"Vacuum\0",
            )
        )

    return len(entries), os.path.getsize(output), orig_total, comp_total


def verify_wpi(path, expected_count, script_text):
    """Read the archive back according to the WarpIN source and check it."""
    with open(path, "rb") as handle:
        raw = handle.read()
    magic, _revision, _path, _app, _dev, _url, _rev, _os, packages, script_orig, script_compr, _ext = (
        ARC_HEADER.unpack_from(raw, 0)
    )
    if magic != ARC_MAGIC:
        raise RuntimeError("bad WPI magic")
    if packages != 1:
        raise RuntimeError("unexpected package count")

    script_offset = ARC_HEADER.size
    script = bz2.decompress(raw[script_offset : script_offset + script_compr])
    if script_text.encode("latin-1", "replace") not in script:
        raise RuntimeError("installation script is missing from the archive")

    pack_offset = script_offset + script_compr
    number, files, pos, origsize, compsize, name = PACK_HEADER.unpack_from(raw, pack_offset)
    if number != PACKAGE_NUMBER or files != expected_count:
        raise RuntimeError("bad package header")
    if pos != pack_offset + PACK_HEADER.size:
        raise RuntimeError("bad first file offset")

    cursor = pos
    for _ in range(files):
        fields = FILE_HEADER.unpack_from(raw, cursor)
        (fh_magic, _checksum, method, package, size, compressed_size, crc, fh_name, _mtime, _ctime, _extended) = fields
        if fh_magic != WIFH_MAGIC or package != PACKAGE_NUMBER:
            raise RuntimeError("bad file header")
        payload = raw[cursor + FILE_HEADER.size : cursor + FILE_HEADER.size + compressed_size]
        data = bz2.decompress(payload) if method == 1 else payload
        if len(data) != size or crc32_warpin(data) != crc:
            raise RuntimeError("checksum mismatch for " + fh_name.split(b"\0")[0].decode("latin-1"))
        cursor += FILE_HEADER.size + compressed_size
    expected_end = script_offset + script_compr + PACK_HEADER.size + files * FILE_HEADER.size + compsize
    if cursor != expected_end:
        raise RuntimeError("inconsistent archive layout")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True)
    parser.add_argument("--root", required=True)
    parser.add_argument("--script", required=True)
    parser.add_argument("--version", default="0.0.0")
    parser.add_argument("--app-name", default="Vacuum Chat")
    parser.add_argument("--exclude", action="append", default=[],
                        help="top-level directory to leave out of the archive")
    args = parser.parse_args()

    count, total, orig, comp = write_wpi(
        args.output, args.root, args.script, args.version, args.app_name,
        args.exclude
    )
    verify_wpi(args.output, count, "WARPIN")
    print(
        "WPI {}: {} files, {:.1f} MiB -> {:.1f} MiB".format(
            args.output, count, orig / 1048576, comp / 1048576
        )
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
