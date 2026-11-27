# M2 原生调度器验证记录

## 已完成

- Xtensa call0 freestanding 构建成功，所有源文件以 `-Wall -Wextra -Werror` 编译（保留 xv6 有符号比较例外）。
- 应用 ELF 不链接 FreeRTOS、ESP-IDF runtime、newlib 或 libgcc；`nm -u` 为空，FreeRTOS 任务/队列/信号量符号审计通过。
- esptool 检查镜像有效：149552 字节，ESP32，入口 `0x40080410`，DROM/DRAM/IRAM 三段，4 MB / DIO / 40 MHz，checksum 和 validation hash 有效。
- DROM 包含合法 ESP 应用描述结构，项目名 `esp_xv6_native`，版本 `M2-baremetal`。
- 低 DRAM BSS 结束于 `0x3ffd9b20`，不跨入 ROM 的保留数据区；任务和启动栈位于独立高 DRAM 区，boot stack 顶为 `0x3fff9000`；IRAM 仅使用 `0x40080000` 起的约 15 KiB。
- 共用文件系统/解析代码的主机回归测试通过 ASan + UBSan。
- 新增裸机 minilib 测试通过 ASan + UBSan：64 位十进制格式化（含最大无符号数、最小有符号数）、有界 snprintf、UART 换行、重叠 memmove、memset/strncpy 等。
- 已校验并保留 M1 恢复镜像：`baremetal/build/recovery/esp_xv6_m1.bin`，SHA256 `d7e38d11ea2e764648b18bafc34924bb4d3e8c727d647ce43c84234e34f6b01c`。

## 尚未完成的实板验证

首次 M2 烧录命令在执行前被自动审批拒绝，尚未写入设备。系统要求对“用裸机实验镜像覆盖当前可工作的 M1 应用”取得明确确认；已向用户提出这一具体请求，等待答复。板上仍保留 M1。

编译和符号审计不能证明 CCOMPARE1 中断、`rfi 3` 恢复、初始任务栈或 native shell 在真实芯片上工作。待获得确认后，应执行：

1. 烧录 native 应用，保留现有 bootloader / 分区表；捕获完整上电日志。
2. 确认输出 M2 banner 并到达 `xv6:/$`。
3. 执行 `schedtest`：两个无 yield 的汇编忙任务都前进，有多个定时抢占，寄存器哨兵无错；原生 mutex 的睡眠/唤醒计数非零，最终共享值为 8。
4. 执行原有文件系统 `selftest`、文件写入/读取、链接、任务列表和 sleep。
5. 复位后确认可重新启动和恢复 RAM 镜像；如果启动失败，调试或恢复 M1，再如实记录结果。

## 可重现命令

```sh
. /Users/jimingkang/esp-idf/export.sh
cd /Users/jimingkang/esp-idf/esp-xv6
python baremetal/tools/build.py
python tests/run_host_tests.py
python baremetal/tests/run_minilib_tests.py
```

M2 没有自己的硬件看门狗服务，也尚未初始化 PSRAM；M1 的相应测试不能用于替代这些验证。
