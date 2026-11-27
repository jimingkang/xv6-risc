#include "sched.h"
#include <stdio.h>

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define UART_BASE 0x3ff40000u
#define UART_STATUS (UART_BASE + 0x1c)

void xv6_raw_putc(int c)
{
    while (((REG(UART_STATUS) >> 16) & 0xff) >= 126) {}
    REG(UART_BASE) = (unsigned char)c;
}
int xv6_raw_getc(void)
{
    if (!(REG(UART_STATUS) & 0xff)) return -1;
    return REG(UART_BASE) & 0xff;
}
void xv6_board_init(void)
{
    // CPU1 is not started; preserve a hard single-core scheduling boundary.
    REG(0x3ff00034) |= 1;
    // Bare-metal bring-up has no IDF watchdog service. Disable inherited watchdogs.
    REG(0x3ff480a4) = 0x50d83aa1;
    REG(0x3ff4808c) = 0;
    REG(0x3ff480a4) = 0;
    for (unsigned group = 0; group < 2; ++group) {
        uint32_t base = 0x3ff5f000 + group * 0x1000;
        REG(base + 0x64) = 0x50d83aa1;
        REG(base + 0x48) = 0;
        REG(base + 0x64) = 0;
    }
    __asm__ volatile("memw" ::: "memory");
}
void xv6_reboot(void)
{
    xv6_irq_save();
    REG(0x3ff48000) |= 1u << 31;
    for (;;) {}
}
void xv6_exception(unsigned cause, unsigned pc, unsigned addr)
{
    printf("\nBAREMETAL TRAP cause=%u pc=%x addr=%x\n", cause, pc, addr);
    for (;;) {}
}

// ESP-IDF image descriptor ABI only, not an IDF application/runtime dependency.
struct app_desc {
    uint32_t magic, secure, reserved[2];
    char version[32], project[32], time[16], date[16], idf[32];
    unsigned char sha[32];
    uint16_t min_rev, max_rev;
    uint8_t page_size, flash_mode, reserved2[2];
    uint32_t reserved3[18];
};
_Static_assert(sizeof(struct app_desc) == 256, "bootloader descriptor ABI");
const struct app_desc descriptor __attribute__((section(".rodata.app_desc"), used)) = {
    .magic = 0xabcd5432, .version = "M2-baremetal", .project = "esp_xv6_native",
    .time = __TIME__, .date = __DATE__, .idf = "standalone-call0-no-FreeRTOS",
    .max_rev = 0xffff, .page_size = 16, .flash_mode = 2,
};
