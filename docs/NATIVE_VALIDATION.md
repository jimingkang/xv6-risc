# M2 原生调度器验证：实板通过

M2 已按用户明确授权烧录到 `/dev/cu.usbserial-1130` 对应的 ESP32-CAM，并完成原生调度器及文件系统测试。当前板上运行 M2，不再运行 M1 的 FreeRTOS 应用。

## 最终构建与镜像

- Xtensa call0 freestanding 构建成功，`-Wall -Wextra -Werror`（上游符号比较例外）。
- `-fno-branch-count-reg` 禁止 GCC 生成零开销 `loop` 指令；逐个 C 文件生成汇编并审计，防止异常上下文再次出现不适用的硬件循环。
- 使用 `-nostdlib -nostartfiles -nodefaultlibs`，没有链接 FreeRTOS、ESP-IDF runtime、newlib 或 libgcc；`nm -u` 为空，FreeRTOS 符号审计通过。
- 应用 `baremetal/build/esp_xv6_native.bin`：196688 字节。
- SHA256：`4980088951f6f48ca4be997577c196622b8b768fe710d86d97738851da8edb52`。
- 镜像包含 DROM、DRAM、IRAM，以及兼容 bootloader 的 4 字节 IROM anchor 和填充段；ESP32 / 4 MB / DIO / 40 MHz，checksum / validation hash 有效。
- IRAM 从 `0x40080000` 开始，向量表对齐 1024 字节，所有实际内核/调度器代码位于 IRAM；IROM anchor 不调用。
- `_bss_end=0x3ffda420`，不跨入 ROM 保留数据区；`_boot_stack_top=0x3fff9000`，任务栈使用单独高 DRAM 区。
- bootloader 和分区表没有被修改，只替换 factory 应用 `0x10000`；保留 80 MHz CPU 配置。

## 实板结果

完整日志：[native-hardware.log](native-hardware.log)。烧录日志：[native-flash.log](native-flash.log)。

- M2 banner 显示 `FreeRTOS is NOT linked or started.`，到达 `xv6:/$`。
- `tasks` 显示自己的 idle / shell 任务、CPU0、100 Hz tick、RUNNING/RUNNABLE/ZOMBIE 状态，不是 FreeRTOS 任务表。
- `schedtest` 连续三次通过，软件重启后再通过一次。
- 两个汇编忙循环均不调用 yield/sleep：样本分别运行 475645 / 479824 次，各经历 15 次 timer 抢占、16 次调度，寄存器错误均为 0，随后进入 ZOMBIE。
- 原生互斥测试：两个任务在持锁期间 sleep，最终 `value=8 completed=2 channel-waits=4`，证实存在实际阻塞/唤醒。
- 原 xv6 文件系统自检通过：直接/间接块、硬链接、unlink-open、追加、截断、目录。
- 新建 `/hil`、覆盖写/追加、读取、创建硬链接、删除原路径后读取链接均成功，链接计数为 2。
- `sleep 1000` 后 shell 正常恢复。
- 同一串口会话空闲 12 秒无意外输出/复位，tick 从 406 增至 1620；这验证定时器和 idle 路径，不是硬件看门狗验证。
- `reboot` 返回 M2 shell，临时 RAM 目录 `/hil` 消失；随后调度器自检和文件系统自检再次通过。
- 结尾标记：`NATIVE HARDWARE TEST PASSED`。

## 定位并修复的启动/调度问题

1. **无 IROM 段时 bootloader 中止**：当前 ESP-IDF bootloader 无条件配置 DROM/IROM bus。原版全 IRAM 镜像缺少 IROM，导致 bootloader 的 `cache_ll_l1_get_bus` abort，尚未进入应用。补入一个不执行的 4 字节 IROM anchor 后启动成功。首次失败日志保留在 `native-firstboot-failed.log`。
2. **异常上下文中的零开销循环**：首个可启动版本的调度扫描只检查一个候选任务，轨迹显示 RUNNABLE 的忙任务被跳过，落入 idle。反汇编定位到 GCC `loop` 指令。改用 `-fno-branch-count-reg` 并审计所有 C 汇编后，两任务各获得 15 次抢占，sleep-channel 锁测试也通过。诊断轨迹保留在 `native-scheduler-trace.log`，内核保留有界失败轨迹缓冲。

复位/RTS 切换瞬间可能有乱码或零字节；完整正常启动和命令结果随后可读。所有测试结果取稳定启动后的输出。

## 主机回归

共用文件系统/解析代码，以及新 minilib，均通过 ASan + UBSan。minilib 包括 64 位整数格式化、有界 snprintf、UART 换行、重叠 memmove、memset/strncpy 等。

```sh
. /Users/jimingkang/esp-idf/export.sh
cd /Users/jimingkang/esp-idf/esp-xv6
python baremetal/tools/build.py
python tests/run_host_tests.py
python baremetal/tests/run_minilib_tests.py
# 已烧录 M2 时复现实板测试；会复位并丢弃 RAM 文件
python baremetal/tools/hil_smoke.py --port /dev/cu.usbserial-1130
```

## 边界与恢复

当前是单核、共享地址空间的内核任务调度器；用户态、fork/exec、SMP 未实现。M2 未初始化 PSRAM，也没有自己的硬件看门狗服务。文件仍在 RAM，未实现 Flash/SD 持久化。短期冒烟测试不代表长时间稳定性保证。

M1 恢复镜像保留在 `baremetal/build/recovery/esp_xv6_m1.bin`，SHA256 `d7e38d11ea2e764648b18bafc34924bb4d3e8c727d647ce43c84234e34f6b01c`。无需恢复，因为最终 M2 测试通过；仍可将它重新写入 `0x10000` 回退。
