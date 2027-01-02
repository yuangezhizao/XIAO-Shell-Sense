/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings.h"
#include "codecraft_config.h"
#include "nvs.h"
#include "psa/crypto.h"
#include <assert.h>
#include <string.h>

static settings_record_t flash;
static int writes, notifications;
static uint32_t changed;
static bool unavailable, full;
static const char *ssid = "A";

int psa_hash_compute(int alg, const uint8_t *in, size_t n, uint8_t *out, size_t size, size_t *len)
{
    assert(alg == PSA_ALG_SHA_256 && size == 32);
    memset(out, n ? in[0] : 0, size);
    *len = size;
    return PSA_SUCCESS;
}

esp_err_t codecraft_config_start(void) { return ESP_OK; }

esp_err_t codecraft_config_get_string(const char *key, char *out, size_t capacity)
{
    if (unavailable)
        return ESP_ERR_INVALID_STATE;
    if (!strcmp(key, "device_key"))
        return ESP_ERR_INVALID_SIZE;
    const char *value = !strcmp(key, "wifi_ssid") ? ssid :
                        !strcmp(key, "org_id") ? "test" : NULL;
    if (!value)
        return ESP_ERR_NOT_FOUND;
    assert(strlen(value) < capacity);
    strcpy(out, value);
    return ESP_OK;
}

esp_err_t codecraft_config_get_integer(const char *key, int64_t *out)
{
    (void)key;
    (void)out;
    return ESP_ERR_NOT_FOUND;
}

esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *data, size_t len)
{
    assert(h && *key && len == sizeof flash);
    if (full)
        return ESP_FAIL;
    memcpy(&flash, data, len);
    ++writes;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *data, size_t *len)
{
    assert(h && *key && *len == sizeof flash);
    if (!writes)
        return ESP_ERR_NVS_NOT_FOUND;
    memcpy(data, &flash, *len);
    return ESP_OK;
}

static void notify(uint32_t mask)
{
    ++notifications;
    changed = mask;
}

int main(void)
{
    app_settings_t value;
    const char *bad;
    unavailable = true;
    assert(settings_init(notify) != ESP_OK);
    settings_read(&value);
    assert(!value.wifi_ssid[0] && value.clip_duration_s == 10);
    assert(settings_clear_wifi() == ESP_ERR_INVALID_STATE);
    unavailable = false;
    assert(settings_init(notify) == ESP_OK);
    setting_change_t list[] = {{.name = "wifi_ssid", .text = "B"},
                               {.name = "timezone", .text = "UTC0"}};
    settings_roi_t roi = {0, 0, 500, 500};
    assert(settings_update(list, 2, &roi, &bad) == ESP_OK);
    assert(!bad && writes == 1 && notifications == 1);
    assert(changed == (SETTINGS_WIFI | SETTINGS_TIME | SETTINGS_VISION));
    assert(settings_init(notify) == ESP_OK && writes == 1);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "B") && !strcmp(value.org_id, "test") && value.roi.w == 500);
    assert(!value.device_key[0]);
    list[1].text = " ";
    assert(settings_update(list, 2, NULL, &bad) == ESP_ERR_INVALID_ARG && !strcmp(bad, "timezone"));
    full = true;
    assert(settings_clear_wifi() == ESP_FAIL);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "B") && writes == 1 && notifications == 1);
    full = false;
    assert(settings_clear_wifi() == ESP_OK && writes == 2 && notifications == 2);
    assert(settings_init(notify) == ESP_OK);
    settings_read(&value);
    assert(!value.wifi_ssid[0] && !strcmp(value.timezone, "UTC0"));
    ssid = "C";
    assert(settings_init(notify) == ESP_OK && writes == 3);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "C"));
    ssid = "A";
    assert(settings_init(notify) == ESP_OK);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "A"));

    // 启动时清理失败也要保留新表单和无关的有效网页项，之后即使没有新改动也重试。
    assert(settings_update(list, 1, NULL, NULL) == ESP_OK);
    ssid = "D";
    full = true;
    int before = writes;
    assert(settings_init(notify) == ESP_FAIL);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "D") && !strcmp(value.timezone, "UTC0"));
    assert(settings_clear_wifi() == ESP_FAIL);
    full = false;
    // 补写之前表单改回旧基线，已判定过期的网页值不能复活。
    ssid = "A";
    assert(settings_update(NULL, 0, NULL, NULL) == ESP_OK && writes == before + 1);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "A"));
    assert(settings_init(notify) == ESP_OK);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "A"));

    // 接连修改不同字段，后一次不能丢掉前一次。
    const setting_change_t name = {"device_name", "One", 0}, level = {"detect_sensitivity", NULL, 70};
    assert(settings_update(&name, 1, NULL, NULL) == ESP_OK);
    assert(settings_update(&level, 1, NULL, NULL) == ESP_OK);
    assert(settings_init(notify) == ESP_OK);
    settings_read(&value);
    assert(!strcmp(value.device_name, "One") && value.detect_sensitivity == 70);

    ++flash.version;
    full = true;
    assert(settings_init(notify) == ESP_FAIL);
    settings_read(&value);
    assert(!strcmp(value.wifi_ssid, "A") && !strcmp(value.timezone, "CST-8"));
    full = false;
    assert(settings_clear_wifi() == ESP_OK);
    assert(settings_init(notify) == ESP_OK);
    settings_read(&value);
    assert(!value.wifi_ssid[0]);
}
