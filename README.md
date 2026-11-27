# esp-xv6：经典 ESP32-CAM / Xtensa LX6 移植实验

**M3 用户进程、ELF exec 和快照 fork 已实现并编译，等待实板验证授权。** [实现说明](docs/USER_PROCESSES.md) · [验证状态](docs/PROCESS_VALIDATION.md)。当前 `make native` / `python baremetal/tools/build.py` 构建 M3；M2 恢复固件和源码已保留。

新增 **M2 原生抢占式调度器，已烧录并通过实板验证**，应用完全不链接 FreeRTOS。构建和架构说明见 [baremetal/README.md](baremetal/README.md)，验证状态见 [docs/NATIVE_VALIDATION.md](docs/NATIVE_VALIDATION.md)。根目录 `idf.py build` 仍保留下面的 M1 托管版本作为回退。

这是第一阶段（M1）的 **ESP-IDF 托管移植**：在经典 ESP32 上运行真正移植的 xv6 文件系统代码和原生串口 shell。它不是 RISC-V 模拟器，也还不是取代 FreeRTOS 的完整 xv6 内核。

## 已实现

- xv6 `bio.c` 块缓存、`fs.c` inode/位图/目录/路径、`log.c` redo 事务日志。
- 128 KiB 可写 RAM 块设备，优先放入 PSRAM；不足时尝试内部 RAM。
- 原生 Xtensa 固件，UART0 串口 shell、文件读写、硬链接、目录、任务列表和自检。
- 文件系统 API 串行化，可供多个 FreeRTOS 任务调用；锁和任务切换由 ESP-IDF 提供。
- 保留中断/任务看门狗；输入等待使用阻塞 UART 驱动，不忙等。

**尚未实现**：独立启动/调度器、用户态隔离、页表、`fork`、用户 ELF `exec`、Unix 进程/信号、管道、SD 卡/Flash 文件持久化、摄像头和 Wi-Fi。`tasks`/`ps` 显示的是 FreeRTOS 任务，不是 xv6 进程。

## 编译与烧录

在已启用 ESP-IDF 的 VS Code 终端中：

```sh
cd /Users/jimingkang/esp-idf/esp-xv6
idf.py build
idf.py -p /dev/cu.usbserial-1130 flash monitor
```

串口名只是本机当前检测到的端口，连接不同设备后应重新确认。首次自行配置时目标使用 `idf.py set-target esp32`，不是 `esp32s3`。

普通终端先执行：

```sh
. /Users/jimingkang/esp-idf/export.sh
```

编译生成 `build/esp_xv6.bin`。不要单独把应用镜像写到 0 地址，使用 `idf.py flash` 同时处理 bootloader、分区表和应用。退出 monitor 使用 Ctrl+]。

默认配置：4 MB Flash、DIO/40 MHz、PSRAM/40 MHz、UART0/115200、main 栈 8 KiB。PSRAM 未发现时允许继续启动，但 RAM 不足会报告挂载失败。块缓存、任务栈和 UART 缓冲保留在内部 RAM；磁盘数据才优先使用 PSRAM。

ESP32-CAM 通过 USB 转串口连接 UART0：模块 U0T/GPIO1 → 转串口 RX、U0R/GPIO3 → TX、GND 共地，串口信号使用 3.3 V 电平。进入下载模式通常需要 GPIO0 接地后复位；烧录后断开 GPIO0 与 GND 再复位。带自动下载底板时按底板方式操作。本项目没有配置摄像头/SD 卡 GPIO。

## 启动后操作

```text
xv6:/$ help
xv6:/$ ls
xv6:/$ cat /README
xv6:/$ mkdir /tmp
xv6:/$ write /tmp/hello "hello from Xtensa"
xv6:/$ append /tmp/hello "second line"
xv6:/$ cat /tmp/hello
xv6:/$ ln /tmp/hello /tmp/link
xv6:/$ stat /tmp/link
xv6:/$ tasks
xv6:/$ mem
xv6:/$ selftest
```

其他命令：`pwd`、`cd`、`rm`（文件或空目录）、`uptime`、`sleep MS`、`uname`、`reboot`。支持简单引号和反斜杠，不支持管道、重定向和后台程序。

文件名每段最多 14 **字节**，路径最多 127 字节。当前串口输入接受 ASCII。`write` 覆盖并添加换行，`append` 追加并添加换行。`selftest` 使用保留目录 `/.xv6test`，成功后清理；如果该目录已存在则拒绝覆盖。

**所有文件修改均在 RAM 中，复位/断电后丢失。** redo 日志目前用来验证 xv6 事务实现和模拟恢复，不构成实际断电持久性保证。启动镜像由 `tools/mkfs.py` 构建并嵌入固件；不依赖 RISC-V 工具链，不读写 SD 卡。

## 如何打印任务

`main/shell.c:print_tasks()` 使用 `uxTaskGetSystemState()` 读取名称、当前优先级、状态、核心绑定关系；`xTaskGetCurrentTaskHandleForCore()` 对每个核心采样当前任务。

- `Affinity=Any`：未固定核心，可以迁移。
- `CPU(sample)=0/1`：在采样时观察到它运行于对应核心；`-` 表示未观察到。
- 状态与核心采样不是跨核原子快照，不能据此断言任务一直在哪个核心运行。
- 本阶段没有动态创建/销毁应用任务；增加动态任务之后，任务名快照的生命周期也需要相应保护。

## 测试

```sh
python3 tests/run_host_tests.py
```

需本机 `clang`（macOS Xcode Command Line Tools 可提供）。测试直接编译与固件共用的 xv6 文件系统和适配层，开启 AddressSanitizer、UndefinedBehaviorSanitizer，覆盖直接/间接块、硬链接、unlink 后持有打开文件、追加/截断、非空目录拒删、写满与回收、并发调用、命令解析、已提交日志恢复、未提交日志不回放、异常日志头边界。

主机测试通过后，本机目标 ESP32-CAM 也已完成烧录和串口冒烟验证：文件系统自检、文件读写/硬链接、任务列表、内存信息和软件重启均通过。检测到 4 MiB Flash、8 MiB 物理 PSRAM（当前映射 4 MiB）。具体证据与限制见 [docs/VALIDATION.md](docs/VALIDATION.md)。

固件已烧录时，可在 ESP-IDF Python 环境中重复实板测试：

```sh
python tools/hil_smoke.py --port /dev/cu.usbserial-1130
```

该工具会复位设备并执行 reboot，RAM 文件会丢失；它不会烧录固件。

参考代码来源和后续路线见 [docs/PORTING.md](docs/PORTING.md)。
