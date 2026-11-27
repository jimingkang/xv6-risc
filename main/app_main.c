#include "xfs.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/uart_vfs.h"

extern const unsigned char rootfs_start[] asm("_binary_rootfs_img_start");
extern const unsigned char rootfs_end[] asm("_binary_rootfs_img_end");
void xv6_shell(void);

void app_main(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0;
    ESP_ERROR_CHECK(esp_flash_get_physical_size(NULL, &flash_size));
    printf("\nesp-xv6 M1 | Xtensa LX6 | ESP32-CAM bring-up\n");
    printf("CPU cores: %u, physical flash: %lu KiB, PSRAM heap: %u KiB\n",
           chip.cores, (unsigned long)(flash_size / 1024),
           (unsigned)(heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024));
    puts("ESP-IDF boot + FreeRTOS scheduling; no user mode/fork/ELF exec yet.");
    puts("xv6 filesystem uses a writable RAM disk; reboot restores the embedded image.");

    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
    uart_vfs_dev_use_driver(UART_NUM_0);
    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (xfs_mount(rootfs_start, rootfs_end - rootfs_start)) {
        ESP_LOGE("esp-xv6", "Cannot mount RAM disk. Check image and available RAM.");
        return;
    }
    puts("rootfs mounted: 128 KiB, 1024-byte blocks, 14-byte names");
    xv6_shell();
}
