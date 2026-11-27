#!/usr/bin/env python3
"""Build a small little-endian xv6 disk, without a RISC-V toolchain."""
import argparse
import struct
from pathlib import Path

BSIZE = 1024
NINODES = 64
LOGBLOCKS = 30


def make_image(blocks=128, native=False):
    if not 64 <= blocks <= 8192:
        raise ValueError("disk must contain 64..8192 blocks")
    image = bytearray(blocks * BSIZE)
    inode_start = 2 + LOGBLOCKS + 1
    bitmap_start = inode_start + (NINODES + 15) // 16
    data_start = bitmap_start + (blocks + 8191) // 8192
    struct.pack_into("<8I", image, BSIZE, 0x10203040, blocks,
                     blocks - data_start, NINODES, LOGBLOCKS + 1,
                     2, inode_start, bitmap_start)
    root_block, readme_block = data_start, data_start + 1
    readme = ("esp-xv6: native Xtensa LX6 filesystem bring-up\n"
              "Real xv6 inode, bitmap, cache and redo-log code runs above ESP-IDF.\n"
              "Files are in RAM and reset on reboot. No fork, MMU or user mode yet.\n"
              "Type help, ls, cat /README, selftest, tasks, mem.\n").encode()
    if native:
        readme = ("esp-xv6: native Xtensa LX6 scheduler\n"
                  "No FreeRTOS linked. CPU0 preemptive scheduler, call0 ABI, 100 Hz.\n"
                  "xv6 inode, bitmap, cache and redo log use native sleeping locks.\n"
                  "RAM disk changes are lost on reboot. No user mode or fork yet.\n"
                  "Type help, schedtest, selftest, tasks.\n").encode()
    entries = b"".join(struct.pack("<H14s", ino, name)
                       for ino, name in [(1, b"."), (1, b".."), (2, b"README")])
    for ino, kind, data, block in [(1, 1, entries, root_block), (2, 2, readme, readme_block)]:
        struct.pack_into("<4hI13I", image, inode_start * BSIZE + ino * 64,
                         kind, 0, 0, 1, len(data), block, *([0] * 12))
        image[block * BSIZE:block * BSIZE + len(data)] = data
    for block in range(data_start + 2):
        image[bitmap_start * BSIZE + block // 8] |= 1 << (block % 8)
    return image


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--blocks", type=int, default=128)
    parser.add_argument("--native", action="store_true")
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(make_image(args.blocks, native=args.native))
    print(f"xv6 image: {args.blocks} blocks ({args.blocks} KiB)")
