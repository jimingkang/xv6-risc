#!/usr/bin/env python3
"""Build a freestanding ESP32 application; only binutils/GCC/esptool are used."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys

BM = Path(__file__).resolve().parents[1]
PROJECT = BM.parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=BM / "build")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    cc = shutil.which("xtensa-esp32-elf-gcc")
    if not cc:
        raise SystemExit("Source ESP-IDF export.sh first (Xtensa compiler not on PATH).")
    prefix = str(Path(cc).parent / "xtensa-esp32-elf-")
    sources = [BM / p for p in ["arch/start.S", "arch/vectors.S", "arch/worker.S", "arch/usertrap.S",
               "kernel/sched.c", "kernel/board.c", "kernel/userproc.c", "kernel/elfcheck.c", "kernel/minilib.c", "kernel/platform.c", "kernel/main.c"]]
    sources += [PROJECT / p for p in ["kernel/fs/fs.c", "kernel/fs/bio.c", "kernel/fs/log.c",
                "kernel/xfs.c", "kernel/selftest.c", "main/shell_parse.c"]]
    user_flags = ["-Os", "-std=c11", "-mabi=call0", "-fno-branch-count-reg", "-mlongcalls",
                  "-mtext-section-literals", "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
                  "-fno-tree-loop-distribute-patterns", "-Wall", "-Wextra", "-Werror", "-nostdlib",
                  "-nostartfiles", "-nodefaultlibs", "-Wl,--build-id=none", "-Wl,-z,max-page-size=4",
                  "-Wl,-z,common-page-size=4", "-Wl,-s", "-T", str(BM / "user/user.ld")]
    programs = []
    for name in ["hello", "forktest", "execdemo", "fault"]:
        user_elf = out / (name + ".elf")
        subprocess.run([cc, *user_flags, str(BM / "user/start.S"), str(BM / ("user/" + name + ".c")),
                        "-o", str(user_elf)], check=True)
        programs += ["--program", name + "=" + str(user_elf)]
    subprocess.run([sys.executable, str(PROJECT / "tools/mkfs.py"), str(out / "rootfs.img"),
                    "--native", "--blocks", "96", *programs], check=True)
    rootfs = out / "rootfs.S"
    rootfs.write_text('.section .rodata.rootfs,"a"\n.balign 4\n.global rootfs_start, rootfs_end\n'
                      'rootfs_start:\n.incbin "' + str(out / "rootfs.img") + '"\nrootfs_end:\n')
    sources.append(rootfs)
    flags = ["-std=c11", "-Os", "-g", "-mabi=call0", "-fno-branch-count-reg", "-mlongcalls", "-mtext-section-literals",
             "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-fno-common",
             "-fno-tree-loop-distribute-patterns", "-ffunction-sections", "-fdata-sections",
             "-Wall", "-Wextra", "-Werror", "-Wno-sign-compare", "-DXV6_BAREMETAL=1",
             "-I" + str(BM / "include"), "-I" + str(PROJECT / "include")]
    objects = []
    for i, source in enumerate(sources):
        obj = out / (str(i) + "_" + source.stem + ".o")
        subprocess.run([cc, *flags, "-c", str(source), "-o", str(obj)], check=True)
        if source.suffix == ".c":
            assembly = obj.with_suffix(".s")
            subprocess.run([cc, *flags, "-S", str(source), "-o", str(assembly)], check=True)
            if re.search(r"(?m)^\s+loop(?:nez|gtz)?\s", assembly.read_text()):
                raise SystemExit(f"Unsafe hardware loop instruction in exception-capable build: {source}")
        objects.append(str(obj))
    elf = out / "esp_xv6_native.elf"
    subprocess.run([cc, "-mabi=call0", "-nostdlib", "-nostartfiles", "-nodefaultlibs",
                    "-Wl,--build-id=none", "-Wl,-Map=" + str(out / "esp_xv6_native.map"),
                    "-T", str(BM / "arch/linker.ld"), *objects, "-o", str(elf)], check=True)
    symbols = subprocess.check_output([prefix + "nm", str(elf)], text=True)
    forbidden = re.findall(r"\b(?:[xv]Task\w*|[xv]Port\w*|[xv]Queue\w*|[xv]Semaphore\w*|freertos\w*)\b", symbols, re.I)
    undefined = subprocess.check_output([prefix + "nm", "-u", str(elf)], text=True)
    if forbidden or undefined.strip():
        raise SystemExit(f"Bare-metal dependency audit failed: {forbidden}\n{undefined}")
    subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32", "elf2image",
                    "--flash-mode", "dio", "--flash-freq", "40m", "--flash-size", "4MB",
                    "-o", str(out / "esp_xv6_native.bin"), str(elf)], check=True)
    subprocess.run([prefix + "size", str(elf)], check=True)
    (out / "symbols.txt").write_text(symbols)
    print("BAREMETAL BUILD PASSED: no undefined symbols, FreeRTOS, newlib, or OS runtime linked.")
    print(out / "esp_xv6_native.bin")


if __name__ == "__main__":
    main()
