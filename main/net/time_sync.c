/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "time_sync.h"
#include "settings_policy.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdlib.h>
#include <string.h>

static SemaphoreHandle_t lock;
static bool online, synced, ready;
static void (*notify_change)(void);

static void on_sync(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_netif_sntp_time_sync_t *event = data;
    struct tm utc;
    bool valid = gmtime_r(&event->tv.tv_sec, &utc) && utc.tm_year >= 2027 - 1900;
    xSemaphoreTake(lock, portMAX_DELAY);
    synced = valid;
    xSemaphoreGive(lock);
    if (valid)
        ESP_LOGI("XIAO-Shell-Sense", "SNTP 校时成功，UTC 年份 %d", utc.tm_year + 1900);
    else
        ESP_LOGW("XIAO-Shell-Sense", "SNTP 时间无效");
    if (notify_change)
        notify_change();
}

esp_err_t time_sync_set_zone(const char *zone)
{
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    if (!zone || !settings_timezone_valid(zone))
        return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    const char *previous = getenv("TZ");
    bool changed = !previous || strcmp(previous, zone);
    esp_err_t err = ESP_OK;
    if (changed) {
        if (setenv("TZ", zone, 1) != 0)
            err = ESP_ERR_NO_MEM;
        else
            tzset();
    }
    xSemaphoreGive(lock);
    if (changed && err == ESP_OK && notify_change)
        notify_change();
    return err;
}

esp_err_t time_sync_init(const char *zone, void (*notify)(void))
{
    lock = xSemaphoreCreateMutex();
    if (!lock)
        return ESP_ERR_NO_MEM;
    esp_err_t err = time_sync_set_zone(zone);
    if (err != ESP_OK)
        goto fail;
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        2, ESP_SNTP_SERVER_LIST("ntp.aliyun.com", "pool.ntp.org"));
    config.start = false;
    config.wait_for_sync = false;
    err = esp_netif_sntp_init(&config);
    if (err != ESP_OK)
        goto fail;
    err = esp_event_handler_register(NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC, on_sync, NULL);
    if (err != ESP_OK) {
        esp_netif_sntp_deinit();
        goto fail;
    }
    notify_change = notify;
    ready = true;
    return ESP_OK;

fail:
    vSemaphoreDelete(lock);
    lock = NULL;
    return err;
}

esp_err_t time_sync_network(bool connected)
{
    if (!ready)
        return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool start = connected && !online;
    online = connected;
    xSemaphoreGive(lock);
    return start ? esp_netif_sntp_start() : ESP_OK;
}

struct tm *time_sync_local(struct tm *out)
{
    if (!ready || !out)
        return NULL;
    xSemaphoreTake(lock, portMAX_DELAY);
    time_t now = time(NULL);
    struct tm utc;
    bool valid = synced && gmtime_r(&now, &utc) && utc.tm_year >= 2027 - 1900;
    struct tm *result = valid ? localtime_r(&now, out) : NULL;
    xSemaphoreGive(lock);
    return result;
}
