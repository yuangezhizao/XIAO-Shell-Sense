/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "codecraft_config.h"
#include "esp_log.h"
#include "esp_psram.h"

static const char *TAG = "XIAO-Shell-Sense";

void app_main(void)
{
    // 参数服务不可用时设备仍应启动，只记录错误。
    esp_err_t err = codecraft_config_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "参数服务启动失败：%s", esp_err_to_name(err));
    }

    ESP_LOGI(TAG, "ShellSense 启动，PSRAM %u KB", (unsigned)(esp_psram_get_size() / 1024));
}
