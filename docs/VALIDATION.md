# M1 验证记录

本记录区分编译/主机测试与实板启动，不把前两者当作硬件验证。

## 构建

- 目标：`esp32` / ELF32 little-endian / Tensilica Xtensa Processor。
- ESP-IDF：本机 `6.3-dev`，提交 `ad20ded62a2d67a26e501fdc1905f43ba7ad6c81`；框架本来已有本地修改。
- 工具链：`xtensa-esp-elf` / GCC 16.1.0。
- 结果：`idf.py build` 成功，最终构建日志无编译 warning/error。
- 应用：`build/esp_xv6.bin`，343008 字节；1 MiB 应用分区剩余约 67%。
- 应用 SHA256：`d7e38d11ea2e764648b18bafc34924bb4d3e8c727d647ce43c84234e34f6b01c`。
- 配置检查：4 MiB Flash、40 MHz PSRAM、8 KiB main 栈、任务 trace 与核心字段已启用；中断/任务看门狗启用。
- 没有修改 ESP-IDF 框架组件；新增内容均在 `esp-xv6/` 内。

首次构建中 ESP-IDF 组件管理器尝试读取系统进程列表，受到执行环境限制。本项目没有远程组件依赖，因此构建时使用 `IDF_COMPONENT_MANAGER=0 idf.py build`；这只是执行环境设置，没有修改框架或运行时行为。普通终端也可直接 `idf.py build`。

## 主机测试

执行 `python3 tests/run_host_tests.py`，Apple clang 21.0.0，ASan + UBSan，`-Wall -Wextra -Werror`（保留上游有符号/无符号比较例外）。测试编译与设备共用的 `kernel/fs/*`、`kernel/xfs.c`、`kernel/selftest.c`、`port/platform.c` 和 `main/shell_parse.c`，主机锁由 pthread 提供。

结果：`ALL HOST TESTS PASSED (ASan + UBSan)`。

- 文件系统自检重复执行，覆盖 12 个直接块边界后的单级间接块读写。
- 硬链接计数、unlink 后打开文件继续可读，最后 close 回收 inode/数据块。
- append、truncate、目录创建和非空目录拒删。
- 四个 pthread 并发调用串行化 API。
- 写满磁盘、返回短写/失败、删除大文件后重新自检成功。
- 路径规范化、14 字节文件名边界、引号/转义/参数上限。
- 已提交但未安装的日志重放成功，并清空日志头。
- 未提交日志不重放。
- 非法日志计数、超出磁盘的目标、指向日志自身的目标被拒绝。

## 实板验证：通过

用户确认 `/dev/cu.usbserial-1130` 为目标 ESP32-CAM 并授权后，已执行 `idf.py -p /dev/cu.usbserial-1130 flash`。bootloader、分区表、应用写入均成功，Flash hash 校验通过。

完整串口记录：[hardware-smoke.log](hardware-smoke.log)。可重复运行的工具：[tools/hil_smoke.py](../tools/hil_smoke.py)。此工具复位设备并在测试中再次 reboot，RAM 文件会丢失。

实际检测：

- ESP32-D0WD，silicon v3.0，双核，运行频率 160 MHz。
- 物理 Flash 4096 KiB；PSRAM 物理 8 MiB，40 MHz，当前映射 4 MiB；启动 PSRAM 内存测试通过。
- 128 KiB rootfs 挂载成功，进入 `xv6:/$`。
- `selftest` 连续三次通过，软件重启后再次通过。
- 新建目录、覆盖写/追加、读取内容、硬链接计数为 2、删除原路径后链接内容仍可读，均通过。
- `tasks` 成功显示 main、IDLE0、IDLE1、ipc0、ipc1 共 5 个 FreeRTOS 任务；名称/优先级/绑定/运行核心采样正常。
- `mem`：采样时内部可用约 252887 字节、PSRAM 可用约 4058640 字节（数值会随运行变化）。
- `sleep 100` 和 `uptime` 正常。
- 同一串口连接中空闲 12 秒，无额外输出/看门狗复位；uptime 从 209 ms 增至 12318 ms。串口重开会触发本板硬复位，因此先等待启动完成后再测量空闲期。
- `reboot` 后重新挂载初始镜像，临时目录 `/hil` 消失、README 可读，符合 RAM 磁盘设计。

首次串口复位附近捕获到少量不可解码字节，随后完整启动及命令会话正常。不要把复位瞬间乱码当作应用正常输出格式。

## 验证边界

- 当前安装的通用 QEMU Xtensa 不含 `esp32` machine；启动结果来自真实开发板，非 QEMU。
- RAM 磁盘没有断电持久化；日志恢复仍是主机内存镜像模拟测试。
- 摄像头、SD 卡、Wi-Fi、用户态及独立 xv6 调度器尚未实现/验证。
- 短期冒烟测试不等同于长时间稳定性验证。
