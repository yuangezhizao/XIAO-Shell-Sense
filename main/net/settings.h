/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "esp_err.h"
#include "settings_policy.h"

// 启动时单任务调用一次，同时启动 CodeCraft 串口服务。基础初始化或读取失败时
// 只读默认值；若仅清理过期覆盖写回失败，仍用合并后的配置，下次写设置时重试。
// 两种情况均返回底层错误。表单在启动及网页写入前重新读取。
// 可选通知只在有效值变化后调用，在写调用者任务中、锁外执行，可能并发；
// 按 SETTINGS_* 位唤醒消费者重新读快照，勿递归写设置或执行耗时操作。
esp_err_t settings_init(void (*notify)(uint32_t changes));

// 以下仅供任务调用，可并发；可能等待 NVS。整份快照包含凭据，不可序列化给网页或记日志。
void settings_read(app_settings_t *out);

// 按表单键更新，未提供的字段不变；roi 可为 NULL，单改 ROI 传 NULL, 0。
// 成功提交后才发布。非法值、未知/只读/重复键返回 ESP_ERR_INVALID_ARG，
// 可选 bad 指向传入键或静态字段名；不可用返回 ESP_ERR_INVALID_STATE，
// 其他错误透传，失败不发布。OV5640 降温设置须重启才应用。
esp_err_t settings_update(const setting_change_t *items, size_t count,
                          const settings_roi_t *roi, const char **bad);
// 成对屏蔽当前表单 Wi-Fi，直到表单凭据变化或网页重新设置；成功后方可重启。
esp_err_t settings_clear_wifi(void);
