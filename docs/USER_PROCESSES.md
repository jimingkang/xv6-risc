# M3：用户程序、ELF exec 与无 MMU fork 实验

M3 在 M2 原生调度器上增加了独立编译的用户 ELF、`syscall` 入口、进程 PID/父子关系、`exit/wait`、文件描述符和快照式 `fork`。当前已编译通过，并通过主机 ELF/文件系统测试；实板状态见 [PROCESS_VALIDATION.md](PROCESS_VALIDATION.md)。

这里的“用户”表示独立程序和系统调用 ABI。**尚未建立硬件内存保护边界**。PS.UM 用来路由 UserExceptionVector，不等于已经配置安全隔离；不应运行不可信的机器码。

## 怎样在 ESP32 上保留 fork 的指针语义

经典 ESP32 没有 xv6 RISC-V 使用的 Sv39 地址空间，不能照搬页表、`satp`、trampoline 或写时复制。把父栈复制到另一个地址再调整 SP，会遗漏保存于寄存器、堆对象和栈内的指针。

本实现使用 CPU0 上的固定地址窗口：

1. 用户程序始终链接到相同的代码/数据/栈地址。
2. 每个进程有自己的代码、数据和栈快照。
3. 切换到另一个用户进程时，把快照恢复到该窗口，再恢复 CPU 上下文。
4. `fork` 复制父进程的完整快照和用户陷阱帧；父返回子 PID，子从同一用户 PC 返回 0。

因此，父子进程中同一个指针数值仍指向各自进程的数据。无需扫描或猜测哪些内存字是指针。代价是进程切换需要复制内存；这不是页表隔离，也不是 COW。

当前最多 **2 个用户进程**。每个程序代码最多 16 KiB、静态数据最多 8 KiB、用户栈约 8 KiB；没有用户堆/brk。所有用户程序由本项目源码以 call0 ABI 构建，不能执行 RISC-V ELF、普通 ESP-IDF 应用或默认 windowed ABI 程序。

## 地址布局

| 地址范围 | 用途 |
|---|---|
| `0x40080000–0x4008ffff` | 内核 IRAM，包括异常向量和调度器 |
| `0x40090000–0x40093fff` | 当前用户代码窗口 |
| `0x40094000–0x40097fff` | exec 代码暂存区 |
| `0x40098000–0x4009ffff` | 两个进程的代码快照 |
| 低 DRAM 的静态数组 | 两个 16 KiB 用户数据/栈快照、文件系统和进程元数据 |
| `0x3ffe8000–0x3fff8fff` | 内核任务栈和启动栈 |
| `0x3fff9000–0x3fffafff` | exec 数据暂存区 |
| `0x3fffb000–0x3fffbfff` | 独立 IRQ 栈 |
| `0x3fffc000–0x3fffdfff` | 当前用户数据窗口 |
| `0x3fffe000–0x3fffffff` | 当前用户栈窗口 |

IRAM 快照和代码装载只用 32 位对齐访问。为了给数据快照留空间，M3 的 RAM 文件系统从 128 KiB 调为 **96 KiB**；主机测试确认打包用户 ELF 后仍可通过文件系统自检。

## 系统调用和进程生命周期

用户 `syscall` 指令进入 UserExceptionVector。入口保存用户寄存器，切到当前进程自己的内核栈，再开启定时抢占。定时中断另用专用 IRQ 栈，避免在复制用户窗口时覆盖正在执行的中断栈。

已提供：

- `getpid/getppid`：独立用户 PID，不等于底层内核任务槽号。
- `exit/wait`：保留 zombie 和退出码到父进程回收；无子进程时返回 -1。
- `sleep`：单位为 100 Hz tick。
- `open/read/write/close`：路径需为绝对路径；fd 1/2 输出到 UART，fd 0 暂时返回 EOF。
- `exec`：从 xv6 文件系统读 ELF，替换当前进程镜像，PID 和打开的 fd 保留；成功不返回。
- `fork`：复制快照和寄存器，增加共享 open-file description 的引用计数，因此父子共享文件偏移。

系统调用对用户指针范围和必要的对齐进行检查。它们不阻止机器码直接读写其他物理内存。用户态常规非法指令会终止该进程并返回状态；坏栈、特权指令或主动破坏内核不属于可安全隔离的范围。

内核调试 shell 的 `exec PATH [ARGS]` 会启动一个用户进程并等待它和其遗留子进程结束。**用户系统调用 `u_exec` 才是替换调用者镜像**，两者不要混淆。没有后台用户作业、信号或终端 Ctrl-C 杀进程。

## ELF 装载检查

只接受 ELF32、小端、EM_XTENSA、ET_EXEC、固定地址的一个 RX 段和一个 RW 段；拒绝越界、溢出、重复段、RWX、错误 entry 和异常对齐。必须包含本项目 `XV6` ABI note（版本 1、call0）。

代码和数据先装入独立暂存区；读取、验证完成后，在短暂屏蔽中断的提交区替换快照和 argv。失败的 `exec` 保留原镜像、PC、PID 和 fd。代码段使用 32 位写入 IRAM，不能用普通逐字节 memcpy 写入。

当前是静态 ELF，未实现动态链接、重定位、共享库、环境变量或 Linux ELF ABI。用户入口由 `user/start.S` 通过 a2/a3 传 argc/argv，再调用 main。

## 构建与测试

```sh
. /Users/jimingkang/esp-idf/export.sh
cd /Users/jimingkang/esp-idf/esp-xv6
python baremetal/tools/build.py
python baremetal/tests/run_elf_tests.py
```

用户源码在 `baremetal/user/`；构建生成 `hello.elf`、`forktest.elf`、`execdemo.elf`、`fault.elf`，并打包到 RAM 镜像的 `/bin/`。

预期实板命令：

```text
exec /bin/hello argument-check
exec /bin/forktest
exec /bin/execdemo
proctest
tasks
selftest
```

- `hello` 检查 argc/argv、BSS、syscall 指针拒绝，普通运行退出 0。
- `forktest` 检查父/子返回值、指向栈和全局数据的指针、私有修改、共享文件偏移；子 exec 为 hello，父 wait 得到退出码 23。
- `execdemo` 检查失败加载保留当前进程，再成功替换为 hello，保持 PID，退出 23。
- `fault` 主动执行非法指令，预期仅结束该用户进程，shell 得到状态 128。
- `proctest` 汇总以上检查；重复执行用来检查 PID/槽和 fd 回收。

## 恢复及下一阶段

M2 恢复固件：`baremetal/build/recovery/esp_xv6_m2.bin`。M2 源码归档：`docs/archives/m2-source.tar.gz`。bootloader 和分区表保持原有版本。

后续可选择初始化 PSRAM 扩充快照数、实现更便宜的 spawn/vfork、用户堆、管道/重定向和信号。真正的隔离还需要研究 ESP32 的具体保护机制；不能把当前快照模型当作安全边界。硬件看门狗和 SD/Flash 持久化仍未接入。
