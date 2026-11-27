#!/usr/bin/env python3
"""Compile the actual ported filesystem with ASan/UBSan, then test redo replay."""
from pathlib import Path
import importlib.util
import os
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("mkfs", ROOT / "tools/mkfs.py")
mkfs = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mkfs)


def main():
    with tempfile.TemporaryDirectory(prefix="esp-xv6-test-") as tmp:
        tmp = Path(tmp)
        exe = tmp / "host_test"
        sources = ["tests/host_test.c", "port/platform.c", "kernel/xfs.c",
                   "kernel/selftest.c", "main/shell_parse.c",
                   "kernel/fs/bio.c", "kernel/fs/fs.c", "kernel/fs/log.c"]
        subprocess.run([os.environ.get("CC", "clang"), "-std=c11", "-g", "-O1",
                        "-Wall", "-Wextra", "-Werror", "-Wno-sign-compare",
                        "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-pthread",
                        "-I", str(ROOT / "include"), *[str(ROOT / s) for s in sources],
                        "-o", str(exe)], check=True)
        image = mkfs.make_image()
        clean = tmp / "clean.img"
        clean.write_bytes(image)
        subprocess.run([str(exe), str(clean)], check=True)
        sb = struct.unpack_from("<8I", image, 1024)
        log_start, inode_start = sb[5], sb[6]
        readme_block = struct.unpack_from("<I", image, inode_start * 1024 + 2 * 64 + 12)[0]
        # Simulate power loss after log commit, before installing the destination.
        recovery = bytearray(image)
        log_data = bytearray(image[readme_block * 1024:(readme_block + 1) * 1024])
        log_data[:9] = b"RECOVERED"
        recovery[(log_start + 1) * 1024:(log_start + 2) * 1024] = log_data
        struct.pack_into("<ii", recovery, log_start * 1024, 1, readme_block)
        replay = tmp / "replay.img"
        replay.write_bytes(recovery)
        subprocess.run([str(exe), str(replay), "replay"], check=True)
        # An uncommitted log must NOT change the destination.
        struct.pack_into("<i", recovery, log_start * 1024, 0)
        uncommitted = tmp / "uncommitted.img"
        uncommitted.write_bytes(recovery)
        subprocess.run([str(exe), str(uncommitted)], check=True)
        # Damaged log headers must stop before reading past the header array.
        for count, destination in [(31, readme_block), (1, len(image) // 1024 + 1), (1, log_start)]:
            damaged = bytearray(image)
            struct.pack_into("<ii", damaged, log_start * 1024, count, destination)
            bad = tmp / "damaged.img"
            bad.write_bytes(damaged)
            result = subprocess.run([str(exe), str(bad)], capture_output=True, text=True)
            assert result.returncode != 0 and "esp-xv6 panic: invalid log" in result.stderr, result.stderr
        print("ALL HOST TESTS PASSED (ASan + UBSan)")


if __name__ == "__main__":
    main()
