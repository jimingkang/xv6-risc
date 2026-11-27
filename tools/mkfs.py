#!/usr/bin/env python3
"""Build a small little-endian xv6 disk, without a RISC-V toolchain."""
import argparse
import struct
from pathlib import Path

BSIZE = 1024
NINODES = 64
LOGBLOCKS = 30


def make_image(blocks=128, native=False, programs=None):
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
    if programs:
        readme = ("esp-xv6: native user process experiment\n"
                  "ELF exec, syscall traps and two snapshot-swapped fork processes.\n"
                  "No hardware memory isolation. RAM files reset on reboot.\n"
                  "Try proctest, exec /bin/hello, exec /bin/forktest.\n").encode()
    entries = b"".join(struct.pack("<H14s", ino, name)
                       for ino, name in [(1, b"."), (1, b".."), (2, b"README")])
    for ino, kind, data, block in [(1, 1, entries, root_block), (2, 2, readme, readme_block)]:
        struct.pack_into("<4hI13I", image, inode_start * BSIZE + ino * 64,
                         kind, 0, 0, 1, len(data), block, *([0] * 12))
        image[block * BSIZE:block * BSIZE + len(data)] = data
    used_blocks = data_start + 2
    if programs:
        next_inode = 4
        def allocate_block(payload):
            nonlocal used_blocks
            if used_blocks >= blocks or len(payload) > BSIZE:
                raise ValueError("filesystem image full")
            block = used_blocks
            used_blocks += 1
            image[block * BSIZE:block * BSIZE + len(payload)] = payload
            return block
        def put_inode(ino, kind, content, links=1):
            addresses = [0] * 13
            data_blocks = [allocate_block(content[i:i + BSIZE]) for i in range(0, len(content), BSIZE)]
            for i, block in enumerate(data_blocks[:12]):
                addresses[i] = block
            if len(data_blocks) > 12:
                if len(data_blocks) > 268:
                    raise ValueError("file exceeds xv6 single-indirect size")
                indirect = bytearray(BSIZE)
                for i, block in enumerate(data_blocks[12:]):
                    struct.pack_into("<I", indirect, i * 4, block)
                addresses[12] = allocate_block(indirect)
            struct.pack_into("<4hI13I", image, inode_start * BSIZE + ino * 64,
                             kind, 0, 0, links, len(content), *addresses)
        bin_entries = [(3, b"."), (1, b"..")]
        for name, source in sorted(programs.items()):
            encoded = name.encode("ascii")
            if not encoded or len(encoded) > 14 or b"/" in encoded or name in (".", ".."):
                raise ValueError("invalid program name")
            put_inode(next_inode, 2, Path(source).read_bytes())
            bin_entries.append((next_inode, encoded))
            next_inode += 1
        put_inode(3, 1, b"".join(struct.pack("<H14s", i, n) for i, n in bin_entries))
        put_inode(next_inode, 2, b"0123456789")
        entries += struct.pack("<H14s", 3, b"bin") + struct.pack("<H14s", next_inode, b"forkdata")
        image[root_block * BSIZE:root_block * BSIZE + len(entries)] = entries
        struct.pack_into("<I", image, inode_start * BSIZE + 64 + 8, len(entries))
        struct.pack_into("<h", image, inode_start * BSIZE + 64 + 6, 2)
    for block in range(used_blocks):
        image[bitmap_start * BSIZE + block // 8] |= 1 << (block % 8)
    return image


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--blocks", type=int, default=128)
    parser.add_argument("--native", action="store_true")
    parser.add_argument("--program", action="append", default=[], metavar="NAME=ELF")
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(make_image(args.blocks, native=args.native, programs=dict(item.split("=", 1) for item in args.program)))
    print(f"xv6 image: {args.blocks} blocks ({args.blocks} KiB)")
