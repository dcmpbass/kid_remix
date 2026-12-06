#!/usr/bin/env python3
"""v1.02 — Verify and copy a supported base disc without title updates. Author: dcmpbass."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import stat
import struct

BLOCK = 2048
SIGNATURE = b"MICROSOFT*XBOX*MEDIA"
GAME_OFFSETS = (0, 0x2080000, 0xFD90000, 0x18300000)
DIR_LIMIT = 16 * 1024 * 1024
ENTRY_LIMIT = 100_000
BUFFER = 1024 * 1024


def read_bytes(image, start, count, limit):
    if not 0 <= start <= start + count <= limit:
        raise ValueError("extent extends outside disc image")
    image.seek(start)
    data = image.read(count)
    if len(data) != count:
        raise ValueError("image ended inside an extent")
    return data


def transfer(source, count, output=None):
    digest = hashlib.sha256()
    while count:
        chunk = source.read(min(count, BUFFER))
        if not chunk:
            raise ValueError("input ended before its recorded size")
        count -= len(chunk)
        digest.update(chunk)
        if output is not None:
            output.write(chunk)
    return digest.hexdigest()


def require_digest(actual, expected, what):
    if actual not in expected:
        raise ValueError(f"unsupported {what} SHA-256 (got {actual})")


def safe_name(name):
    if (not name or name in {".", ".."} or any(c in "/\\:" for c in name)
            or any(ord(c) < 32 or ord(c) == 127 for c in name)):
        raise ValueError("unsafe directory entry name")
    return name


def xdvdfs_entries(image, size):
    for origin in GAME_OFFSETS:
        offset = origin + 32 * BLOCK
        if offset + 28 > size:
            continue
        descriptor = read_bytes(image, offset, 28, size)
        if descriptor[:20] == SIGNATURE:
            break
    else:
        raise ValueError("no Xbox disc filesystem descriptor found")
    sector, length = struct.unpack_from("<II", descriptor, 20)
    directories = [((), sector, length)]
    tables = set()
    entries = []
    while directories:
        parent, sector, length = directories.pop()
        if not length:
            continue
        table_start = origin + sector * BLOCK
        if len(parent) > 64 or length > DIR_LIMIT or table_start in tables:
            raise ValueError("invalid nesting, repeated directory or oversized directory")
        tables.add(table_start)
        table = read_bytes(image, table_start, length, size)
        nodes = [0]
        visited = set()
        names = set()
        while nodes:
            node = nodes.pop()
            if node in visited or node + 14 > len(table):
                raise ValueError("invalid or circular filename tree")
            visited.add(node)
            left, right, data_sector, data_size, flags, name_size = struct.unpack_from(
                "<HHIIBB", table, node
            )
            if (left, right, data_sector) == (0xFFFF, 0xFFFF, 0xFFFFFFFF):
                continue
            name_end = node + 14 + name_size
            if name_end > len(table):
                raise ValueError("filename extends outside its directory table")
            name = safe_name(table[node + 14:name_end].decode("ascii"))
            refuse_title_update(name)
            if name.casefold() in names or len(entries) == ENTRY_LIMIT:
                raise ValueError("duplicate filename or too many disc entries")
            names.add(name.casefold())
            parts = (*parent, name)
            start = origin + data_sector * BLOCK
            if start + data_size > size:
                raise ValueError("directory entry extends outside disc image")
            directory = bool(flags & 0x10)
            entries.append((parts, directory, start, data_size))
            if directory:
                directories.append((parts, data_sector, data_size))
            nodes.extend(child * 4 for child in (left, right) if child not in (0, 0xFFFF))
    return entries


def root_xex(names, xex_name):
    matches = [name for name in names if name.casefold() == xex_name.casefold()]
    if len(matches) != 1:
        raise ValueError("expected one title executable at the disc root")
    return matches[0]


def refuse_title_update(name):
    folded = name.casefold()
    if folded.endswith(".xexp") or folded.startswith("tu_") or folded == "$titleupdate":
        raise ValueError(f"title update or patch content found ({name!r})")


def folder_entries(source):
    pending = [()]
    while pending:
        parent = pending.pop()
        names = set()
        for item in source.joinpath(*parent).iterdir():
            name = safe_name(item.name)
            refuse_title_update(name)
            if name.casefold() in names:
                raise ValueError("duplicate case-insensitive directory entry")
            names.add(name.casefold())
            parts = (*parent, name)
            mode = item.lstat().st_mode
            if stat.S_ISDIR(mode):
                pending.append(parts)
            elif not stat.S_ISREG(mode):
                raise ValueError("extracted input contains a symlink or special file")
            yield parts, stat.S_ISDIR(mode)


def verify_and_copy_folder(source, target, xex_name, xex_digest):
    if not stat.S_ISDIR(source.lstat().st_mode):
        raise ValueError("input must be a real extracted directory")
    entries = list(folder_entries(source))
    xex = root_xex((parts[0] for parts, directory in entries if len(parts) == 1 and not directory),
                   xex_name)
    executable = source / xex
    with executable.open("rb") as stream:
        require_digest(transfer(stream, executable.stat().st_size), [xex_digest], "XEX")
    if target is None:
        return
    if target.resolve().is_relative_to(source.resolve()):
        raise ValueError("destination must be outside the extracted input directory")
    target.mkdir(mode=0o700)
    for parts, directory in entries:
        output = target.joinpath(*(parts if parts != (xex,) else (xex_name,)))
        if directory:
            output.mkdir(mode=0o700)
        else:
            with source.joinpath(*parts).open("rb") as src, output.open("xb") as dst:
                if parts == (xex,):
                    require_digest(transfer(src, executable.stat().st_size, dst), [xex_digest], "copied XEX")
                else:
                    shutil.copyfileobj(src, dst, BUFFER)


def verify_and_extract_iso(source, target, xex_name, xex_digest, iso_digest, iso_bytes):
    for sibling in source.parent.iterdir():
        refuse_title_update(sibling.name)
    info = source.lstat()
    if not stat.S_ISREG(info.st_mode):
        raise ValueError("ISO must be a regular file")
    if info.st_size != iso_bytes:
        raise ValueError(f"unsupported ISO size (expected {iso_bytes} bytes, got {info.st_size})")
    with source.open("rb") as image:
        require_digest(transfer(image, iso_bytes), [iso_digest], "ISO")
        entries = xdvdfs_entries(image, info.st_size)
        xex = root_xex((parts[0] for parts, _, _, _ in entries if len(parts) == 1), xex_name)
        item = next(entry for entry in entries if entry[0] == (xex,))
        _, is_directory, start, count = item
        if is_directory:
            raise ValueError("expected a regular XEX file")
        image.seek(start)
        require_digest(transfer(image, count), [xex_digest], "XEX")
        if target is None:
            return
        target.mkdir(mode=0o700)
        for parts, directory, start, count in entries:
            output = target.joinpath(*(parts if parts != (xex,) else (xex_name,)))
            if directory:
                output.mkdir(mode=0o700)
            else:
                image.seek(start)
                with output.open("xb") as stream:
                    actual = transfer(image, count, stream)
                if parts == (xex,):
                    require_digest(actual, [xex_digest], "copied XEX")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("allowlist", type=Path, help="full-image ISO catalog")
    parser.add_argument("title", choices=("captam_remix", "im2_remix", "kid_remix"))
    parser.add_argument("descriptor", type=Path, help="title's pinned XEX descriptor")
    parser.add_argument("input_type", choices=("iso", "disc-dir"))
    parser.add_argument("input", type=Path)
    parser.add_argument("destination", type=Path, nargs="?")
    args = parser.parse_args()
    expected_base = args.title
    try:
        descriptor = json.loads(args.descriptor.read_text())
        xex_name = safe_name(descriptor["xex_name"])
        xex_digest = descriptor["xex_sha256"]
        allowlist = json.loads(args.allowlist.read_text())
        if allowlist["version"] != "1.00" or descriptor["format"] != "v1.00":
            raise ValueError("unsupported disc catalog version")
        iso = allowlist[args.title]
        expected_base = (f'{iso["title"]}, media ID {descriptor["media_id"]}, '
                         f'base version {descriptor["title_version"]}, {xex_name} SHA-256 {xex_digest}')
        refuse_title_update(args.input.name)
        iso_digest, iso_bytes = iso["sha256"], iso["bytes"]
        if not all(isinstance(value, str) and re.fullmatch(r"[0-9a-f]{64}", value)
                   for value in (xex_digest, iso_digest)):
            raise ValueError("invalid SHA-256 allowlist")
        if type(iso_bytes) is not int or iso_bytes <= 0:
            raise ValueError("invalid approved ISO size")
        if args.input_type == "iso":
            verify_and_extract_iso(args.input, args.destination, xex_name, xex_digest, iso_digest, iso_bytes)
        else:
            verify_and_copy_folder(args.input, args.destination, xex_name, xex_digest)
    except (OSError, ValueError, KeyError, TypeError, struct.error) as error:
        parser.exit(1, f"Disc verification refused: {error}. Expected the unpatched base disc {expected_base}.\n")
    print(f"Verified {xex_name} SHA-256 {xex_digest}")


if __name__ == "__main__":
    main()
