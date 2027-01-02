/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings_policy.h"
#include <string.h>

typedef struct {
    const char *name;
    size_t offset, size;
    uint32_t category;
    int min, max;
} field_t;

#define FIELD(key, category, ...) \
    {#key, offsetof(app_settings_t, key), sizeof(((app_settings_t *)0)->key), category, __VA_ARGS__}
static const field_t fields[] = {
    FIELD(wifi_ssid, SETTINGS_WIFI, 0, 0),
    FIELD(wifi_password, SETTINGS_WIFI, 0, 0),
    FIELD(mqtt_uri, SETTINGS_MQTT, 0, 0),
    FIELD(mqtt_user, SETTINGS_MQTT, 0, 0),
    FIELD(mqtt_password, SETTINGS_MQTT, 0, 0),
    FIELD(device_name, SETTINGS_NAME, 0, 0),
    FIELD(timezone, SETTINGS_TIME, 0, 0),
    FIELD(detect_sensitivity, SETTINGS_VISION, 10, 95),
    FIELD(clip_duration_s, SETTINGS_VISION, 5, 30),
    FIELD(cooldown_s, SETTINGS_VISION, 5, 600),
    FIELD(ov5640_low_heat, SETTINGS_CAMERA, 0, 1),
    FIELD(enable_sc_llm, SETTINGS_LLM, 0, 1),
    FIELD(roi, SETTINGS_VISION, 0, 0),
};
enum { VERSION = 1, ROI = sizeof fields / sizeof fields[0] - 1, WIFI_PAIR = 3 };
#define FORGOTTEN (1u << 31)

void settings_defaults(app_settings_t *out)
{
    *out = (app_settings_t){
        .device_name = "ShellSense", .timezone = "CST-8", .detect_sensitivity = 50,
        .clip_duration_s = 10, .cooldown_s = 30, .ov5640_low_heat = 1,
        .roi = {100, 100, 800, 800},
    };
}

bool settings_timezone_valid(const char *zone)
{
    const char *letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    size_t n = strlen(zone);
    if (n < 3 || n >= sizeof(((app_settings_t *)0)->timezone))
        return false;
    if (zone[0] == '<') {
        const char *end = strchr(zone, '>');
        if (!end || end - zone < 4)
            return false;
    } else if (strspn(zone, letters) < 3) {
        return false;
    }
    return strspn(zone, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789<>+-:.,/") == n;
}

static bool valid_utf8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        unsigned c = *p++;
        if (c < 128)
            continue;
        if (c < 0xc2 || c > 0xf4 || (c == 0xe0 && *p < 0xa0) || (c == 0xed && *p >= 0xa0) ||
            (c == 0xf0 && *p < 0x90) || (c == 0xf4 && *p >= 0x90))
            return false;
        int n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        while (n--)
            if ((*p++ & 0xc0) != 0x80)
                return false;
    }
    return true;
}

static bool valid_roi(const settings_roi_t *r)
{
    return r->x >= 0 && r->y >= 0 && r->w > 0 && r->h > 0 &&
           r->x <= 1000 - r->w && r->y <= 1000 - r->h;
}

uint32_t settings_diff(const app_settings_t *a, const app_settings_t *b)
{
    uint32_t mask = 0;
    for (size_t i = 0; i <= ROI; ++i) {
        const field_t *f = &fields[i];
        const char *left = (const char *)a + f->offset, *right = (const char *)b + f->offset;
        if (f->max || i == ROI ? memcmp(left, right, f->size) : strcmp(left, right))
            mask |= f->category;
    }
    if (strcmp(a->api_origin, b->api_origin) || strcmp(a->device_eui, b->device_eui) ||
        strcmp(a->org_id, b->org_id) || strcmp(a->device_key, b->device_key))
        mask |= SETTINGS_LLM;
    return mask;
}

static void baseline(unsigned char *dest, const field_t *f, const app_settings_t *form,
                     const settings_digests_t *hashes)
{
    memset(dest, 0, f->size);
    if (f->offset == offsetof(app_settings_t, wifi_password))
        memcpy(dest, hashes->wifi, sizeof hashes->wifi);
    else if (f->offset == offsetof(app_settings_t, mqtt_password))
        memcpy(dest, hashes->mqtt, sizeof hashes->mqtt);
    else {
        const char *value = (const char *)form + f->offset;
        memcpy(dest, value, f->max ? f->size : strlen(value));
    }
}

static void discard(settings_record_t *r, size_t i)
{
    r->mask &= ~(1u << i);
    memset(r->web + fields[i].offset, 0, fields[i].size);
    memset(r->base + fields[i].offset, 0, fields[i].size);
}

void settings_merge(settings_record_t *r, const app_settings_t *form,
                    const settings_digests_t *hashes, app_settings_t *out)
{
    if (r->version != VERSION)
        *r = (settings_record_t){.version = VERSION};
    *out = *form;
    for (size_t i = 0; i < ROI; ++i) {
        if (!(r->mask & (1u << i)))
            continue;
        const field_t *f = &fields[i];
        unsigned char current[sizeof form->mqtt_uri];
        baseline(current, f, form, hashes);
        if (memcmp(current, r->base + f->offset, f->size)) {
            if (f->category == SETTINGS_WIFI && (r->mask & FORGOTTEN)) {
                discard(r, 0);
                discard(r, 1);
                r->mask &= ~FORGOTTEN;
            } else {
                discard(r, i);
            }
        }
    }
    for (size_t i = 0; i <= ROI; ++i) {
        const field_t *f = &fields[i];
        if (!(r->mask & (1u << i)))
            continue;
        const unsigned char *src = r->web + f->offset;
        if (i == ROI) {
            settings_roi_t roi;
            memcpy(&roi, src, sizeof roi);
            if (!valid_roi(&roi)) {
                discard(r, i);
                continue;
            }
        } else if (f->max) {
            int32_t value;
            memcpy(&value, src, sizeof value);
            if (value < f->min || value > f->max) {
                discard(r, i);
                continue;
            }
        } else if (!memchr(src, 0, f->size) || !valid_utf8((const char *)src) ||
                   (f->category == SETTINGS_TIME && !settings_timezone_valid((const char *)src))) {
            discard(r, i);
            continue;
        }
        memcpy((char *)out + f->offset, src, f->size);
    }
}

const char *settings_patch(settings_record_t *r, const app_settings_t *form,
                           const settings_digests_t *hashes, const setting_change_t *items,
                           size_t count, const settings_roi_t *roi)
{
    if (count && !items)
        return "fields";
    uint32_t seen = 0;
    size_t index[ROI];
    for (size_t j = 0; j < count; ++j) {
        const setting_change_t *item = &items[j];
        if (!item->name)
            return "fields";
        size_t i = 0;
        while (i < ROI && strcmp(fields[i].name, item->name))
            ++i;
        if (i == ROI || (seen & (1u << i)))
            return item->name;
        const field_t *f = &fields[i];
        if (f->max) {
            if (item->text || item->number < f->min || item->number > f->max)
                return f->name;
        } else if (!item->text || strlen(item->text) >= f->size || !valid_utf8(item->text) ||
                   (f->category == SETTINGS_TIME && !settings_timezone_valid(item->text))) {
            return f->name;
        }
        seen |= 1u << i;
        index[j] = i;
    }
    if (roi && !valid_roi(roi))
        return "roi";

    for (size_t j = 0; j < count; ++j) {
        size_t i = index[j];
        const field_t *f = &fields[i];
        if (f->category == SETTINGS_WIFI)
            r->mask &= ~FORGOTTEN;
        discard(r, i);
        int32_t number = f->max ? (int32_t)items[j].number : 0;
        const char *value = f->max ? (const char *)&number : items[j].text;
        size_t n = f->max ? sizeof number : strlen(value) + 1;
        if (!memcmp(value, (const char *)form + f->offset, n))
            continue;
        r->mask |= 1u << i;
        memcpy(r->web + f->offset, value, n);
        baseline(r->base + f->offset, f, form, hashes);
    }
    if (roi) {
        r->mask |= 1u << ROI;
        memcpy(r->web + fields[ROI].offset, roi, sizeof *roi);
    }
    return NULL;
}

void settings_forget(settings_record_t *r, const app_settings_t *form,
                     const settings_digests_t *hashes)
{
    for (size_t i = 0; i < 2; ++i) {
        discard(r, i);
        baseline(r->base + fields[i].offset, &fields[i], form, hashes);
    }
    r->mask |= FORGOTTEN | WIFI_PAIR;
}
