# 移植边界和来源

## 参考版本

- 用户指定仓库：https://github.com/dm-vev/xv6-esp/
- 本次读取提交：`cb2dc6274a1f1ba6839100c509666d9c742b43cf`
- 复用文件：`kernel/fs/fs.c`、`kernel/fs/bio.c`、`kernel/fs/log.c` 的算法和 `kernel/fs/fs.h` 的磁盘格式。
- `kernel/xfs.c:create` 及链接/删除流程参考 xv6 的 inode/事务调用约定；平台、API 封装、shell、Python 镜像生成器和测试为本次移植新增。
- 保留上游 MIT [LICENSE](../LICENSE)。新增适配代码也按该许可提供。

参考仓库同时含有原始 RISC-V xv6 和 ESP32-S3 / ESP-IDF 托管路径。S3 本身是 Xtensa，不是 RISC-V。不能因为上游保留了 RISC-V 源码，就直接把其 RISC-V 启动、陷阱或上下文切换代码链接到经典 ESP32。

## 为什么没有直接复制整仓

经典 ESP32 是 Xtensa LX6，ESP32-S3 是 LX7。参考仓库的活动 ESP 路径还包含动态 ELF 装载、共享库、PTY、网络模块和大型运行时。直接沿用会把可执行内存访问、ABI、IRAM 容量、USB console、S3 的 PSRAM 配置等假设一起带过来。

本次只引入架构无关的 xv6 存储层，先取得一个可验证的原生固件。没有编译 `arch/riscv.h`、`entry.S`、`trampoline.S`、`swtch.S`、Sv39 页表或 VirtIO 驱动，也没有把 Unix `fork` 偷换成 FreeRTOS 创建任务。

## M1 结构

```text
ESP32 ROM -> ESP-IDF bootloader -> FreeRTOS -> app_main -> UART shell
                                                      |
                                                     xfs API
                                                      |
                                       fs.c + log.c + bio.c
                                                      |
                                     platform.c RAM block device
```

- 所有路径由 shell 规范化为绝对路径；文件系统 API 拒绝非绝对路径和超长名称。`myproc()` 只提供根目录上下文，不是已完成的 xv6 进程结构。
- 地址参数改用 `uintptr_t`，避免把 RISC-V 64 位地址假设带入 32 位 Xtensa。`either_copyin/out` 只允许内核地址；请求用户地址复制时明确失败，因为尚无用户地址空间。
- `spinlock` 和 `sleeplock` 的旧类型名保留以便对照上游，实际由 FreeRTOS mutex 实现，不会关闭中断，禁止在 ISR 中调用。
- 整个 xfs API 从事务开始到提交结束由一个互斥锁串行化。上游日志里的 `sleep/wakeup` 等待路径因此不可达；若误绕过 API 并发进入日志，明确 panic，而不是伪造 xv6 调度器。
- `virtio_disk_rw` 替换为有设备/块号边界检查的 RAM 块设备。
- 日志恢复新增 count 和回放目标范围检查。磁盘格式保持 xv6 little-endian：1024 字节块、64 字节 dinode、14 字节目录项名称、12 个直接块及 1 个单级间接块。
- 镜像包含 128 块、64 个 inode、31 个日志区块、根目录和 README；块缓存 34 项，避免 30 个日志数据块被 pin 时无空闲提交缓冲。
- 大文件写入分为最多 2 KiB 的独立事务；不能把整个文件写入声称为一个原子操作。文件系统 API 返回短写，调用方必须检查返回值。
- 可操作硬链接、目录和打开的 inode。没有系统调用 trap 层，没有独立用户程序地址空间。
- 文件系统调用不得从 `xfs_list` 回调里递归进入，API mutex 非递归。同一个 `xfs_file` 对象的生命周期由调用方管理，不能与另一任务并发 close。

## 后续阶段

1. **实板 M1 验证**：确认模块型号、实际 Flash/PSRAM、UART console、连续自检、复位恢复初始镜像、空闲等待与看门狗表现。
2. **M2 存储**：增加 SD 块设备，或有磨损管理/掉电原子性设计的 Flash 后端；用真正掉电注入验证日志恢复。不能简单把 1 KiB 块写入替换成 4 KiB Flash 擦写就认为事务可靠。
3. **M3 no-MMU 进程实验**：定义 Xtensa ABI、任务结构、内核调用边界和进程生命周期；先静态编译程序的 spawn/exit/wait，再评估 ELF 装载和 IRAM。不得直接加载 RISC-V ELF，也不把 spawn 宣称为 fork。
4. **独立内核研究分支**：若要脱离 ESP-IDF/FreeRTOS，需单独实现 Xtensa windowed ABI 上下文保存/恢复、异常入口、定时器中断和启动内存布局，并重新处理双核、ROM/Flash cache 和驱动。那是另一项内核移植工作，而非修改 `set-target`。

经典 ESP32 没有 xv6 RISC-V 使用的 Sv39 地址空间模型。不能照搬 `satp`/`sret`、用户页表、trampoline 和写时复制。PSRAM 对数据和可执行代码的用途也不同，尤其任务栈/Flash cache 关闭期间的访问必须遵循 ESP-IDF 约束。

参考资料：

- [参考仓库](https://github.com/dm-vev/xv6-esp/)
- [MIT xv6](https://github.com/mit-pdos/xv6-riscv)
- [ESP32 memory types](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/memory-types.html)
- [ESP32 external RAM](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/external-ram.html)

## M2 更新：独立调度器

已新增 `baremetal/` 路径，使用自定义链接脚本、call0 启动代码和异常向量，构建不链接 FreeRTOS 的独立应用镜像。实现了 CCOMPARE1 定时抢占、软件中断 yield、轮转就绪队列、sleep/wakeup、ZOMBIE 和原生 sleeping mutex，沿用上述文件系统。它复用 ESP-IDF bootloader 的镜像装载/Flash 映射，应用入口不经过 ESP-IDF startup。

当前限定 CPU0、80 MHz、内部 RAM、无浮点上下文；CPU1 不参与调度，PSRAM 和自己的看门狗服务尚未接回。具体状态请看 [NATIVE_VALIDATION.md](NATIVE_VALIDATION.md)，不要将 M1 的实板测试结果视为 M2 的证明。
