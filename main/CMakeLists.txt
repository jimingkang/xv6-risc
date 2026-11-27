idf_component_register(
    SRCS "app_main.c" "shell.c" "shell_parse.c" "../port/platform.c"
         "../kernel/fs/bio.c" "../kernel/fs/fs.c" "../kernel/fs/log.c"
         "../kernel/xfs.c" "../kernel/selftest.c"
    INCLUDE_DIRS "../include"
    PRIV_REQUIRES esp_driver_uart esp_timer esp_psram spi_flash vfs)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(fs_image "${CMAKE_CURRENT_BINARY_DIR}/rootfs.img")
    add_custom_command(OUTPUT "${fs_image}"
        COMMAND "${PYTHON}" "${PROJECT_DIR}/tools/mkfs.py" "${fs_image}" --blocks 128
        DEPENDS "${PROJECT_DIR}/tools/mkfs.py"
        VERBATIM)
    add_custom_target(xv6_rootfs DEPENDS "${fs_image}")
    add_dependencies(${COMPONENT_LIB} xv6_rootfs)
    target_add_binary_data(${COMPONENT_LIB} "${fs_image}" BINARY)
endif()
