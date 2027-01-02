/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings_policy.h"
#include <assert.h>
#include <limits.h>
#include <string.h>

static settings_record_t record;
static app_settings_t form, actual;
static settings_digests_t hashes;

static const char *patch(const char *name, const char *text, int64_t number)
{
    setting_change_t item = {.name = name, .text = text, .number = number};
    return settings_patch(&record, &form, &hashes, &item, 1, NULL);
}

static void merge(void)
{
    settings_merge(&record, &form, &hashes, &actual);
}

static void precedence(void)
{
    settings_defaults(&form);
    strcpy(form.wifi_ssid, "A");
    memset(form.wifi_password, 'a', 17);
    memset(hashes.wifi, 42, sizeof hashes.wifi);
    merge();
    assert(actual.detect_sensitivity == 50 && actual.cooldown_s == 30);
    assert(!strcmp(actual.timezone, "CST-8") && actual.roi.x == 100 && actual.roi.h == 800);
    assert(!patch("wifi_ssid", "B", 0));
    assert(!patch("wifi_password", "web", 0));
    assert(!patch("cooldown_s", NULL, 80));
    for (size_t i = 0; i + 17 <= sizeof record; ++i)
        assert(memcmp((unsigned char *)&record + i, form.wifi_password, 17));
    merge();
    assert(!strcmp(actual.wifi_ssid, "B") && !strcmp(actual.wifi_password, "web"));
    // 只改输入的明文而保留桩摘要；证明比较确实只读摘要。
    form.wifi_password[0]++;
    merge();
    assert(!strcmp(actual.wifi_password, "web") && actual.cooldown_s == 80);
    hashes.wifi[31]++;
    form.cooldown_s = 60;
    merge();
    assert(!strcmp(actual.wifi_password, form.wifi_password) && actual.cooldown_s == 60);
    form.cooldown_s = 30;
    merge();
    assert(actual.cooldown_s == 30 && !strcmp(actual.wifi_ssid, "B"));
    settings_forget(&record, &form, &hashes);
    merge();
    assert(!actual.wifi_ssid[0] && !actual.wifi_password[0]);
    hashes.wifi[0]++;
    merge();
    assert(!strcmp(actual.wifi_ssid, "A") && !strcmp(actual.wifi_password, form.wifi_password));
    settings_forget(&record, &form, &hashes);
    strcpy(form.wifi_ssid, "C");
    merge();
    assert(!strcmp(actual.wifi_ssid, "C") && !strcmp(actual.wifi_password, form.wifi_password));
    assert(!patch("cooldown_s", NULL, 90));
    record.version++;
    merge();
    assert(actual.cooldown_s == 30 && !strcmp(actual.wifi_ssid, "C"));
}

static void corrupted_text(void)
{
    assert(!patch("device_name", "新名称", 0));
    assert(!patch("cooldown_s", NULL, 90));
    memcpy(record.web + offsetof(app_settings_t, device_name), "\xff\xfe", 3);
    merge();
    assert(!strcmp(actual.device_name, form.device_name));
    assert(actual.cooldown_s == 90);
    assert(!record.web[offsetof(app_settings_t, device_name)]);
}

static void validation(void)
{
    const char *names[] = {"detect_sensitivity", "clip_duration_s", "cooldown_s",
                           "ov5640_low_heat", "enable_sc_llm"};
    int low[] = {10, 5, 5, 0, 0}, high[] = {95, 30, 600, 1, 1};
    for (size_t i = 0; i < 5; ++i) {
        assert(!patch(names[i], NULL, low[i]) && !patch(names[i], NULL, high[i]));
        assert(patch(names[i], NULL, low[i] - 1) && patch(names[i], NULL, high[i] + 1));
        assert(patch(names[i], "1", 0) && patch(names[i], NULL, INT64_MAX));
    }
    const char *strings[] = {"wifi_ssid", "wifi_password", "mqtt_uri", "mqtt_user",
                             "mqtt_password", "device_name"};
    size_t lengths[] = {32, 63, 128, 64, 64, 32};
    for (size_t i = 0; i < 6; ++i) {
        char value[130] = {0};
        memset(value, 'x', lengths[i] + 1);
        assert(!patch(strings[i], value + 1, 0) && patch(strings[i], value, 0));
        assert(patch(strings[i], NULL, 0));
    }
    assert(!patch("device_name", "一二三四五六七八九十AB", 0));
    assert(patch("device_name", "一二三四五六七八九十壳", 0));
    assert(patch("device_name", "\xe5\x81", 0));
    assert(!patch("timezone", "EST5EDT,M3.2.0/2,M11.1.0/2", 0));
    assert(!patch("timezone", "<+08>-8", 0));
    assert(patch("timezone", "", 0) && patch("timezone", ":/etc/passwd", 0));
    assert(patch("timezone", "UTC0\n", 0) && patch("timezone", "UTC 0", 0));
    assert(patch("timezone", "UTC0000000000000000000000000000000000000000000000", 0));
    assert(patch("device_key", "x", 0) && patch("api_origin", "x", 0));
    settings_roi_t roi = {999, 0, 1, 1000};
    assert(!settings_patch(&record, &form, &hashes, NULL, 0, &roi));
    merge();
    assert(actual.roi.x == 999);
    settings_record_t before = record;
    setting_change_t items[] = {{.name = "wifi_ssid", .text = "D"},
                                {.name = "cooldown_s", .number = 4}};
    assert(!strcmp(settings_patch(&record, &form, &hashes, items, 2, NULL), "cooldown_s"));
    roi.w = INT_MAX;
    assert(!strcmp(settings_patch(&record, &form, &hashes, items, 1, &roi), "roi"));
    assert(!memcmp(&record, &before, sizeof record));
}

int main(void)
{
    precedence();
    corrupted_text();
    validation();
}
