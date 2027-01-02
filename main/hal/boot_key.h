/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "boot_policy.h"
#include "esp_err.h"

// 在任务中启动一次，GPIO 配置失败透传，缺少回调返回 ESP_ERR_INVALID_ARG，
// 建任务失败返回 ESP_ERR_NO_MEM。事件在专用按键任务（非中断）中串行回调，
// 只发 BOOT_SHORT/BOOT_LONG。短按只投递命令，长按可写 NVS 后重启；
// 回调返回前暂停采样。软件重启时仍按住不重复触发。
esp_err_t boot_key_start(void (*on_press)(boot_action_t action));
