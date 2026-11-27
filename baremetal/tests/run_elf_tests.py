#!/usr/bin/env python3
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="xv6-elf-test-") as tmp:
    exe = Path(tmp) / "elf_test"
    subprocess.run([os.environ.get("CC", "clang"), "-std=c11", "-O1", "-g",
                    "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-omit-frame-pointer", "-I" + str(root / "include"),
                    str(root / "kernel/elfcheck.c"), str(root / "tests/elf_test.c"),
                    "-o", str(exe)], check=True)
    for name in ["hello", "forktest", "execdemo", "fault"]:
        subprocess.run([str(exe), str(root / "build" / (name + ".elf"))], check=True)
    project = root.parent
    fs_exe = Path(tmp) / "userfs_test"
    sources = [root / "tests/userfs_test.c", root / "kernel/elfcheck.c"]
    sources += [project / name for name in ["port/platform.c", "kernel/xfs.c", "kernel/selftest.c",
                                          "kernel/fs/fs.c", "kernel/fs/bio.c", "kernel/fs/log.c"]]
    subprocess.run([os.environ.get("CC", "clang"), "-std=c11", "-O1", "-g", "-pthread",
                    "-Wall", "-Wextra", "-Werror", "-Wno-sign-compare", "-fsanitize=address,undefined",
                    "-fno-omit-frame-pointer", "-I" + str(root / "include"),
                    "-I" + str(project / "include"), *[str(p) for p in sources], "-o", str(fs_exe)], check=True)
    subprocess.run([str(fs_exe), str(root / "build/rootfs.img")], check=True)
