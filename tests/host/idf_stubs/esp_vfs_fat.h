/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once
#include "esp_err.h"
#include <stdint.h>

typedef int sdmmc_card_t;
typedef struct { int format_if_mount_failed, max_files; } esp_vfs_fat_mount_config_t;
#define esp_vfs_fat_sdspi_mount(path, host, device, config, card) \
    ((void)(host), (void)(device), (void)(config), (void)(card), ESP_OK)
#define esp_vfs_fat_sdcard_unmount(path, card) ((void)(card))
esp_err_t esp_vfs_fat_info(const char *path, uint64_t *total, uint64_t *available);
