#!/usr/bin/env python3
"""v1.01 - Fetch the ready-made build kit once, check it and unpack it. Prints the kit folder.

A stopped download is continued at the next start. Nothing is unpacked before size and SHA-256 are right.
"""
import argparse
import errno
import fcntl
import hashlib
import http.client
import json
import os
from pathlib import Path
import shutil
import socket
import ssl
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.request

TRIES = 4  # in a row without any progress
TIMEOUT = float(os.environ.get("REMIX_KIT_TIMEOUT", 60))  # seconds without an answer


def say(text):
    print(text, file=sys.stderr, flush=True)


def stop(text):
    say(text)
    raise SystemExit(1)


def sha256_of(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        while chunk := handle.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


def plain(error):
    """Say what went wrong in words that help."""
    if isinstance(error, urllib.error.HTTPError):
        if error.code == 404:
            return "the server does not have this file (404). Look for a newer version of the game package."
        return f"the server answered with error {error.code}."
    reason = getattr(error, "reason", error)
    if isinstance(reason, ssl.SSLCertVerificationError):
        return "the secure connection could not be checked. Set the clock of this PC, and install the package ca-certificates."
    if isinstance(reason, socket.gaierror):
        return "the server was not found. Is this PC online?"
    if isinstance(reason, (TimeoutError, socket.timeout)):
        return "the server did not answer in time."
    if isinstance(reason, http.client.HTTPException):
        return "the connection ended too early."
    return f"{reason}."


def download(url, part, size):
    """Bring the file 'part' to 'size' bytes. Starts where an earlier download stopped."""
    shown, attempt = -1, 0
    while attempt < TRIES:
        attempt += 1
        done = start = part.stat().st_size if part.exists() else 0
        if done > size:
            part.unlink()
            done = start = 0
        if done == size:
            return
        request = urllib.request.Request(url, headers={"User-Agent": "remix-installer"})
        if done:
            request.add_header("Range", f"bytes={done}-")
        try:
            with urllib.request.urlopen(request, timeout=TIMEOUT) as reply:
                if done and reply.status == 206:
                    if not reply.headers.get("Content-Range", "").startswith(f"bytes {done}-"):
                        raise OSError("the server sent another part than asked for")
                    say(f"  Continuing at {done * 100 // size} %")
                elif done:
                    done = 0  # this server always starts from the beginning
                    start = size
                with open(part, "ab" if done else "wb") as out:
                    while chunk := reply.read(1 << 18):
                        done += len(chunk)
                        if done > size:
                            raise OSError("the file on the server is larger than expected")
                        out.write(chunk)
                        if done * 10 // size > shown:
                            shown = done * 10 // size
                            say(f"  {shown * 10} %")
            if done == size:
                return
            problem = f"the connection ended at {done * 100 // size} %."
        except urllib.error.HTTPError as error:
            problem = plain(error)
            if error.code == 416:  # the server cannot continue this file
                part.unlink(missing_ok=True)
            elif error.code < 500 and error.code not in (408, 429):
                stop(f"The build kit could not be downloaded: {problem}")
        except (OSError, http.client.HTTPException) as error:  # OSError includes URLError, ssl and socket errors
            if getattr(error, "errno", None) in (errno.ENOSPC, errno.EDQUOT):
                stop(f"The disk is full: {part.parent}. Make some room and start again.")
            problem = plain(error)
        if part.exists() and part.stat().st_size > start:
            attempt = 0  # it went on, so a weak connection gets as many tries as it needs
            say(f"  Interrupted: {problem}")
        else:
            say(f"  Try {attempt} of {TRIES} failed: {problem}")
        if attempt < TRIES:
            time.sleep(min(2 + attempt * 2, TIMEOUT))
    stop("The build kit could not be downloaded. Start the same command again later. It continues where it stopped.")


def damaged(kit):
    """Return the first file that is missing or changed, or None."""
    try:
        lines = (kit / "SHA256SUMS").read_text().splitlines()
    except (OSError, UnicodeDecodeError):
        return "SHA256SUMS"
    if not lines:
        return "SHA256SUMS"
    for line in lines:
        expected, _, name = line.partition("  ")
        try:
            if sha256_of(kit / name) != expected:
                return name
        except OSError:
            return name
    return None


def unpack(archive, folder, record):
    """Unpack only plain files and folders below the kit's own name, and never more than the record allows."""
    total = 0
    with tarfile.open(archive, "r:xz") as tar:
        if hasattr(tarfile, "data_filter"):
            tar.extraction_filter = tarfile.data_filter
        for item in tar:
            parts = item.name.split("/")
            if parts[0] != record["name"] or ".." in parts or not (item.isfile() or item.isdir()):
                stop(f"The build kit holds an unexpected entry: {item.name!r}. Nothing was installed.")
            total += item.size
            if total > record["unpacked_bytes"]:
                stop("The build kit is larger than expected. Nothing was installed.")
            tar.extract(item, folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--record", required=True, type=Path)
    parser.add_argument("--store", required=True, type=Path)
    parser.add_argument("--file", type=Path, help="use this copy of the archive instead of the download")
    args = parser.parse_args()
    record = json.loads(args.record.read_text())
    kit = args.store / record["name"]
    size = record["bytes"]
    try:
        args.store.mkdir(parents=True, exist_ok=True)
        lock = open(args.store / ".lock", "w")
    except OSError as error:
        stop(f"The folder for the build kit cannot be used: {args.store} ({error.strerror}).")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        say("Another installation is fetching the build kit. Waiting for it.")
        fcntl.flock(lock, fcntl.LOCK_EX)
    if kit.is_dir():
        bad = damaged(kit)
        if bad is None:
            say(f"Build kit {record['version']} is already here.")
            print(kit)
            return
        stop(f"The build kit on this PC is damaged ({bad}). Remove it and start again:\n  rm -r -- '{kit}'")
    part = args.store / f"{record['name']}.part"
    have = part.stat().st_size if part.exists() and not args.file else 0
    need = record["unpacked_bytes"] + max(0, size - have) + 50_000_000
    if shutil.disk_usage(args.store).free < need:
        stop(f"Not enough free disk space in {args.store}: the build kit needs {need / 1e9:.1f} GB.")
    if args.file:
        archive = args.file
        if not archive.is_file():
            stop(f"File not found: {archive}")
        if archive.stat().st_size != size or sha256_of(archive) != record["sha256"]:
            stop(f"This is not build kit {record['version']}, or the file is damaged: {archive}\n"
                 f"The right file has {size} bytes and comes from\n  {record['url']}")
    else:
        archive = part
        url = os.environ.get("REMIX_KIT_URL", record["url"])
        say(f"Fetching build kit {record['version']} ({size / 1e6:.0f} MB)")
        for again in (True, False):
            download(url, part, size)
            if sha256_of(part) == record["sha256"]:
                break
            part.unlink()
            if not again:
                stop("The downloaded build kit is not the right file, also after a second download. Nothing was installed.\n"
                     "Please report this at the page of the game.")
            say("  The download is damaged. Starting it once more from the beginning.")
    say("Unpacking the build kit")
    try:
        with tempfile.TemporaryDirectory(prefix=".new-", dir=args.store) as work:
            unpack(archive, work, record)
            new = Path(work) / record["name"]
            bad = damaged(new)
            if bad is not None:
                stop(f"The unpacked build kit is not complete ({bad}). Start again. If it happens twice, check the disk.")
            os.rename(new, kit)
    except OSError as error:
        if error.errno in (errno.ENOSPC, errno.EDQUOT):
            stop(f"The disk is full: {args.store}. Make some room and start again.")
        raise
    if not args.file:
        part.unlink()
    print(kit)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        stop("\nStopped. Start the same command again to continue the download.")
