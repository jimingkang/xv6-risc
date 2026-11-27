# M3 用户进程验证状态

## 已完成的验证

- 裸机构建通过：Xtensa call0，FreeRTOS 符号审计、未解析符号审计、C 汇编硬件循环审计通过。
- 四个用户程序分别编译为小端 ELF32 / EM_XTENSA / ET_EXEC，拥有 RX、RW 和 XV6 ABI note。
- 主机 ASan/UBSan 检查实际生成的四个 ELF，并拒绝错误 class/endian/machine/type、段越界/溢出、RWX、坏 entry、异常对齐及 ABI note。
- 使用真正的 xv6 文件系统代码挂载最终 96 KiB rootfs，从 `/bin` 读出四个用户 ELF 并再次通过格式检查。
- `/forkdata` 文件内容正确，包含用户 ELF 的镜像能完成原有文件系统自检。
- 原有文件系统主机回归通过 ASan + UBSan。
- 实际目标固件 `baremetal/build/esp_xv6_native.bin` 编译成功，esptool 镜像检查通过。
- `_bss_end=0x3ffda620`，布局没有越过低 DRAM 限制；独立 IRQ 栈顶 `0x3fffbff0`。

## 尚未完成的实板验证

M3 烧录在执行前被自动审批拒绝；尚未覆盖板上的 M2。拒绝理由是系统要求对“新的 M3 用户进程/exec/fork 固件替换”取得明确授权。已向用户提出具体确认请求，等待答复。

编译和主机测试不能证明 syscall 异常入口、独立内核栈、IRAM 代码装载或用户窗口切换在芯片上正确。尚未声称 `exec` 或 `fork` 已在实板成功。

## 待执行的实板验收

1. M3 启动到 shell，M2 的 `schedtest` 和文件系统自检继续通过。
2. `exec /bin/hello argument-check`：参数和 BSS 正确、坏指针返回 -1、用户进程退出后 shell 继续运行。
3. `exec /bin/forktest`：父返回子 PID、子返回 0、父子栈/数据互不覆盖、指针无需重定位、共享 fd 偏移符合预期、子 exec 后父 wait 得到 23。
4. `exec /bin/execdemo`：失败 exec 不破坏原进程，成功 exec 不返回且保留 PID。
5. `exec /bin/fault`：非法指令结束当前用户进程，shell 仍可响应。
6. 重复 `proctest`，确认没有进程槽或 fd 泄漏；重启后重新通过。

## 恢复基线

M2 固件已备份，SHA256 为 `4980088951f6f48ca4be997577c196622b8b768fe710d86d97738851da8edb52`，路径 `baremetal/build/recovery/esp_xv6_m2.bin`。M1 恢复镜像也保留。bootloader 和分区表没有改动。
