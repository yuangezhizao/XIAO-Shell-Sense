/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct { int32_t x, y, w, h; } settings_roi_t;

typedef struct {
    char wifi_ssid[33], wifi_password[64];
    char mqtt_uri[129], mqtt_user[65], mqtt_password[65];
    char device_name[33], timezone[49];
    int32_t detect_sensitivity, clip_duration_s, cooldown_s, ov5640_low_heat, enable_sc_llm;
    settings_roi_t roi;
    // 以下只读自表单，不进入网页覆盖记录；超长的注入键按缺失处理，不截断。
    char api_origin[257], device_eui[129], device_key[257], org_id[129];
} app_settings_t;

enum {
    SETTINGS_WIFI = 1, SETTINGS_MQTT = 2, SETTINGS_NAME = 4, SETTINGS_TIME = 8,
    SETTINGS_VISION = 16, SETTINGS_CAMERA = 32, SETTINGS_LLM = 64
};

// 字符串传 text（允许空串），整数传 text = NULL 和未截断的 number。
typedef struct {
    const char *name;
    const char *text;
    int64_t number;
} setting_change_t;

typedef struct { uint8_t wifi[32], mqtt[32]; } settings_digests_t;

// 单个 NVS blob；前缀布局或字段顺序改变必须升级版本。密码基线槽只放 SHA-256。
typedef struct {
    uint32_t version, mask;
    unsigned char web[offsetof(app_settings_t, api_origin)];
    unsigned char base[offsetof(app_settings_t, api_origin)];
} settings_record_t;

// 以下纯函数不共享状态，调用者独占写入的对象；form 必须来自可信、有界的表单读取。
void settings_defaults(app_settings_t *out);
bool settings_timezone_valid(const char *zone);
uint32_t settings_diff(const app_settings_t *a, const app_settings_t *b);
// 丢弃过期覆盖或不兼容记录，再合并到 out；首次读取前将记录清零。
void settings_merge(settings_record_t *record, const app_settings_t *form,
                    const settings_digests_t *hashes, app_settings_t *out);
// 在已合并的记录上更新。成功返回 NULL，失败返回首个错误字段名且记录不变。
const char *settings_patch(settings_record_t *record, const app_settings_t *form,
                           const settings_digests_t *hashes, const setting_change_t *items,
                           size_t count, const settings_roi_t *roi);
void settings_forget(settings_record_t *record, const app_settings_t *form,
                     const settings_digests_t *hashes);
