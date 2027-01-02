/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings.h"
#include "codecraft_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "psa/crypto.h"
#include <stdlib.h>
#include <string.h>

#define SETTINGS_NAMESPACE "shell_settings"
#define SETTINGS_KEY "overrides"

static SemaphoreHandle_t lock;
static nvs_handle_t store;
static void (*notify_change)(uint32_t);
static app_settings_t current;
static settings_record_t saved;
static bool cleanup_pending;

typedef struct {
    app_settings_t form, next;
    settings_digests_t hashes;
    settings_record_t record;
} transaction_t;

static bool digest(const char *value, uint8_t out[32])
{
    size_t size;
    return psa_hash_compute(PSA_ALG_SHA_256, (const uint8_t *)value, strlen(value),
                            out, 32, &size) == PSA_SUCCESS && size == 32;
}

static esp_err_t read_form(transaction_t *t)
{
    app_settings_t *form = &t->form;
    settings_defaults(form);
    // 旧版本的表单没有时区；未填的可选字段也可能没有键。
    esp_err_t err;
#define READ_STRING(key) do { \
    err = codecraft_config_get_string(#key, form->key, sizeof form->key); \
    if (err != ESP_OK && err != ESP_ERR_NOT_FOUND) return err; \
} while (0)
    READ_STRING(wifi_ssid);
    READ_STRING(wifi_password);
    READ_STRING(mqtt_uri);
    READ_STRING(mqtt_user);
    READ_STRING(mqtt_password);
    READ_STRING(device_name);
    READ_STRING(timezone);
#undef READ_STRING
    // 上游没有给注入键规定长度；超限时按缺失处理，不能截断密钥或影响联网。
    const struct { const char *name; char *value; size_t capacity; } keys[] = {
        {"api_origin", form->api_origin, sizeof form->api_origin},
        {"device_eui", form->device_eui, sizeof form->device_eui},
        {"device_key", form->device_key, sizeof form->device_key},
        {"org_id", form->org_id, sizeof form->org_id},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        err = codecraft_config_get_string(keys[i].name, keys[i].value, keys[i].capacity);
        if (err == ESP_ERR_INVALID_SIZE)
            keys[i].value[0] = 0;
        else if (err != ESP_OK && err != ESP_ERR_NOT_FOUND)
            return err;
    }
    if (!settings_timezone_valid(form->timezone))
        strcpy(form->timezone, "CST-8");
    int64_t value;
#define READ_INT(key) do { \
    err = codecraft_config_get_integer(#key, &value); \
    if (err == ESP_OK) form->key = (int32_t)value; \
    else if (err != ESP_ERR_NOT_FOUND) return err; \
} while (0)
    READ_INT(detect_sensitivity);
    READ_INT(clip_duration_s);
    READ_INT(cooldown_s);
    READ_INT(ov5640_low_heat);
    READ_INT(enable_sc_llm);
#undef READ_INT
    return digest(form->wifi_password, t->hashes.wifi) &&
           digest(form->mqtt_password, t->hashes.mqtt) ? ESP_OK : ESP_FAIL;
}

static esp_err_t publish(transaction_t *t, uint32_t *changes)
{
    if (cleanup_pending || memcmp(&saved, &t->record, sizeof saved)) {
        // 基线和覆盖值必须同生共灭，不能拆成两个 NVS 键。
        esp_err_t err = nvs_set_blob(store, SETTINGS_KEY, &t->record, sizeof saved);
        if (err == ESP_OK)
            err = nvs_commit(store);
        if (err != ESP_OK)
            return err;
        saved = t->record;
        cleanup_pending = false;
    }
    *changes = settings_diff(&current, &t->next);
    current = t->next;
    return ESP_OK;
}

esp_err_t settings_init(void (*notify)(uint32_t))
{
    settings_defaults(&current);
    notify_change = notify;
    cleanup_pending = false;
    store = 0;
    if (!lock)
        lock = xSemaphoreCreateMutex();
    if (!lock)
        return ESP_ERR_NO_MEM;
    esp_err_t err = codecraft_config_start();
    if (err != ESP_OK)
        return err;
    if (psa_crypto_init() != PSA_SUCCESS)
        return ESP_FAIL;
    transaction_t *t = malloc(sizeof *t);
    if (!t)
        return ESP_ERR_NO_MEM;
    err = read_form(t);
    if (err == ESP_OK)
        err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &store);
    if (err == ESP_OK) {
        size_t size = sizeof saved;
        err = nvs_get_blob(store, SETTINGS_KEY, &saved, &size);
        if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_INVALID_LENGTH ||
            (err == ESP_OK && size != sizeof saved)) {
            saved = (settings_record_t){0};
            settings_merge(&saved, &t->form, &t->hashes, &current);
            err = ESP_OK;
        } else if (err == ESP_OK) {
            uint32_t ignored;
            t->record = saved;
            settings_merge(&t->record, &t->form, &t->hashes, &t->next);
            err = publish(t, &ignored);
            if (err != ESP_OK) {
                // 只欠一次清理写回。内存中也要丢弃过期项，避免表单改回后复活。
                saved = t->record;
                current = t->next;
                cleanup_pending = true;
            }
        } else {
            nvs_close(store);
            store = 0;
        }
    }
    free(t);
    return err;
}

void settings_read(app_settings_t *out)
{
    if (!lock) {
        settings_defaults(out);
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    *out = current;
    xSemaphoreGive(lock);
}

static esp_err_t update(const setting_change_t *items, size_t count, const settings_roi_t *roi,
                        const char **bad, bool clear)
{
    if (bad)
        *bad = NULL;
    if (!store)
        return ESP_ERR_INVALID_STATE;
    transaction_t *t = malloc(sizeof *t);
    if (!t)
        return ESP_ERR_NO_MEM;
    uint32_t changes = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = read_form(t);
    if (err == ESP_OK) {
        t->record = saved;
        settings_merge(&t->record, &t->form, &t->hashes, &t->next);
        if (clear) {
            settings_forget(&t->record, &t->form, &t->hashes);
        } else {
            const char *field = settings_patch(&t->record, &t->form, &t->hashes, items, count, roi);
            if (field) {
                if (bad)
                    *bad = field;
                err = ESP_ERR_INVALID_ARG;
            }
        }
        if (err == ESP_OK) {
            settings_merge(&t->record, &t->form, &t->hashes, &t->next);
            err = publish(t, &changes);
        }
    }
    xSemaphoreGive(lock);
    free(t);
    if (changes && notify_change)
        notify_change(changes);
    return err;
}

esp_err_t settings_update(const setting_change_t *items, size_t count,
                          const settings_roi_t *roi, const char **bad)
{
    return update(items, count, roi, bad, false);
}

esp_err_t settings_clear_wifi(void)
{
    return update(NULL, 0, NULL, NULL, true);
}
