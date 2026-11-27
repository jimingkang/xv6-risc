#!/usr/bin/env python3
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="xv6-native-lib-") as tmp:
    tmp = Path(tmp)
    cc = os.environ.get("CC", "clang")
    flags = ["-std=c11", "-O1", "-g", "-ffreestanding", "-fno-builtin",
             "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-I" + str(root / "include")]
    symbols = ["printf", "snprintf", "puts", "putchar", "memcpy", "memmove", "memset", "memcmp",
               "strcmp", "strncmp", "strlen", "strcpy", "strncpy"]
    subprocess.run([cc, *flags, *[f"-D{s}=bm_{s}" for s in symbols],
                    "-c", str(root / "kernel/minilib.c"), "-o", str(tmp / "minilib.o")], check=True)
    exe = tmp / "minilib_test"
    subprocess.run([cc, *flags, str(root / "tests/minilib_test.c"), str(tmp / "minilib.o"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
