# 原生内核：M3 用户进程 / M2 抢占式调度器

**当前构建目标已推进到 M3 用户进程 / ELF exec / 快照 fork，实板验证等待授权。** 请先阅读 [M3 说明](../docs/USER_PROCESSES.md) 和 [M3 验证状态](../docs/PROCESS_VALIDATION.md)。下面 M2 的已验证调度原理和启动约定仍适用；[M2 历史实板记录](../docs/NATIVE_VALIDATION.md) 不代表 M3 已验证。

本目录生成独立 ESP32 应用镜像：ESP32 ROM → 已验证的 ESP-IDF bootloader → `_start` → 原生 xv6 风格调度器。应用不链接 ESP-IDF runtime、FreeRTOS、newlib 或预编译 ROM 函数，也没有先启动 FreeRTOS 再停掉它。

## 构建

```sh
. /Users/jimingkang/esp-idf/export.sh
cd /Users/jimingkang/esp-idf/esp-xv6
python baremetal/tools/build.py
```

产物为 `baremetal/build/esp_xv6_native.bin`，ELF、map 和符号表在同一目录。脚本使用 Xtensa GCC 的 `-mabi=call0 -ffreestanding -nostdlib -nodefaultlibs`，所有应用代码为本项目源文件，链接结束后检查未定义符号和 FreeRTOS 符号。

本阶段继续沿用根项目生成的 bootloader / 分区表：CPU0 由 bootloader 留在 **80 MHz**，factory 应用偏移 **0x10000**，Flash 为 **4 MB / DIO / 40 MHz**。更换 bootloader 或分区表前必须重新检查这些约定。初次没有 bootloader 时，可用根项目 `idf.py bootloader partition-table` 生成；它不等于运行 FreeRTOS 应用。

根目录原来的 `idf.py build/flash` 仍是 M1 托管版本，用于回退；**构建 M2 必须用上述 native 命令**。

已有匹配的 bootloader 和分区表时，只更新应用：

```sh
python -m esptool --chip esp32 --port /dev/cu.usbserial-1130 --baud 460800 \
  write-flash --flash-mode dio --flash-freq 40m --flash-size 4MB \
  0x10000 baremetal/build/esp_xv6_native.bin
```

使用串口终端，115200 / 8N1。IDF monitor 也能连接，但应指定 native ELF 才能正确解析地址：

```sh
python -m esp_idf_monitor --port /dev/cu.usbserial-1130 --baud 115200 \
  --toolchain-prefix xtensa-esp32-elf- baremetal/build/esp_xv6_native.elf
```

## 调度机制

- CPU0 单核，CPU1 保持 stalled；每个任务有独立的 8 KiB 内部 RAM 栈。
- 中断级别 3 的 `CCOMPARE1`（IRQ15）产生 100 Hz 调度 tick，软件 IRQ29 处理主动 yield / 阻塞 / exit。
- `arch/vectors.S` 保存 a0–a15、PC、PS、SAR、LBEG/LEND/LCOUNT、THREADPTR，以 `rfi 3` 恢复另一个任务。
- 所有 C 文件通过 `-fno-branch-count-reg` 禁止零开销硬件循环，并在构建时检查汇编；当前 level-3 异常环境不能直接沿用 GCC 默认的 `loop` 循环。
- 所有 C 和汇编均用 call0 ABI；WOE 关闭，不共享/复制寄存器窗口。当前没有浮点任务上下文，禁止在任务中使用浮点或 MAC16 专用状态。
- `UNUSED → RUNNABLE → RUNNING → SLEEPING/ZOMBIE` 状态机；就绪任务轮转，idle 仅在没有其他就绪任务时运行。
- `sleep` 通过 tick deadline 唤醒；互斥锁通过 wait channel 阻塞和 wakeup。检查条件、标记睡眠和挂起调度在短暂中断屏蔽区内完成，避免丢失唤醒。
- 任务函数返回进入 exit；ZOMBIE 槽由后续 spawn 复用。这是内核任务生命周期，尚无 Unix 父子进程/wait 系统调用。
- 文件系统代码与 M1 共用；适配层换成自己的 sleeping mutex，不使用 FreeRTOS semaphore。

## 测试命令

```text
uname
tasks
schedtest
selftest
mkdir /tmp
write /tmp/hello "native scheduler"
cat /tmp/hello
sleep 1000
uptime
```

`schedtest` 启动两个**没有任何 yield/sleep 调用的汇编忙循环**，检查两者都获得 CPU、各自寄存器哨兵与计数器未被破坏、多个 timer 中断后仍能返回 shell。随后用两个任务在持锁期间 sleep，检查另一个任务经 wait channel 睡眠/唤醒并完成互斥更新。任务退出后检查 ZOMBIE 状态。

`selftest` 是 M1 的真实 xv6 文件系统测试，在新的锁和上下文环境中执行。

固件已烧录后，可自动复现实板冒烟测试（会复位并清空 RAM 文件）：

```sh
python baremetal/tools/hil_smoke.py --port /dev/cu.usbserial-1130
```

实际内核代码都放在 IRAM；镜像还包含一个不执行的 IROM anchor，满足现有 bootloader 同时配置 DROM/IROM 的约定。

## 这一阶段的边界

- 原生调度器已通过实板启动、定时抢占/寄存器/睡眠锁测试、文件系统自检及重启复测；记录见项目验证文档。
- 仍为共享地址空间内核任务，无用户态、内存隔离、fork、ELF exec 或 SMP。
- M2 使用 128 KiB **内部 RAM** 磁盘，暂不初始化 PSRAM。M1 的 PSRAM 支持仍保留在原构建路径。
- 引导遗留的 RTC/TIMG 看门狗在裸机入口关闭，尚未实现自己的硬件看门狗服务。不能把 M1 的看门狗验证套用于 M2。
- UART0 使用原始 FIFO，输入等待以 tick sleep 让出 CPU；尚无 UART RX 中断队列，大量连续粘贴可能溢出 FIFO。
- 定时器每次按当前 CCOUNT 重新装载；关中断的时间不做多 tick 补偿，tick 为本阶段调度时间基准，不是高精度墙钟。
- 异常会输出 `BAREMETAL TRAP` 并停机，栈边界/哨兵异常会 panic；串口下载仍可用于恢复。
- 所有 RAM 文件在复位后丢失，Flash/SD 持久化仍未实现。

## 回退

保留的 M1 `build/esp_xv6.bin` 可重新写入 `0x10000`。不需要擦除整片 Flash。当前 bootloader 和分区表也保留在根 `build/` 内。

硬件常量核对来源为本机 ESP-IDF：`xtensa/config/core-isa.h`、`soc/esp32/register/soc/{uart,rtc_cntl,timer_group,dport}_reg.h`、`heap/port/esp32/memory_layout.c`、`esp_app_desc.h`。代码没有引用它们的 FreeRTOS 封装。
