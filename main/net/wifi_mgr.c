/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "wifi_mgr.h"
#include "wifi_policy.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mdns.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "XIAO-Shell-Sense";
static const char hostname[] = "shellsense";

typedef struct {
    char ssid[33], password[64];
} credentials_t;

// 事件任务不等待扫描或调用驱动，只保留最新状态。驱动操作由管理任务与扫描方互斥。
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t radio;
static credentials_t requested;
static bool pending, started;
static wifi_link_t link_event;
static esp_ip4_addr_t address;
static wifi_mgr_status_t status;
static void (*notify_change)(const wifi_mgr_status_t *);
static wifi_mode_t mode;
static wifi_policy_t policy;

static void on_link(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    wifi_link_t event;
    if (base == WIFI_EVENT) {
        uint8_t reason = ((wifi_event_sta_disconnected_t *)data)->reason;
        ESP_LOGW(TAG, "Wi-Fi 断开，原因 %u", reason);
        event = reason == WIFI_REASON_ASSOC_LEAVE || reason == WIFI_REASON_STA_LEAVING ?
                WIFI_LINK_LEAVE : WIFI_LINK_DOWN;
    } else {
        event = id == IP_EVENT_STA_GOT_IP ? WIFI_LINK_GOT_IP : WIFI_LINK_LOST_IP;
    }
    portENTER_CRITICAL(&guard);
    // 延迟的失址通知不能覆盖同一轮已经收到的连接或断开事件。
    if (event != WIFI_LINK_LOST_IP || link_event == WIFI_LINK_NONE)
        link_event = event;
    if (event == WIFI_LINK_GOT_IP)
        address = ((ip_event_got_ip_t *)data)->ip_info.ip;
    portEXIT_CRITICAL(&guard);
}

void wifi_mgr_status(wifi_mgr_status_t *out)
{
    portENTER_CRITICAL(&guard);
    *out = started ? status : (wifi_mgr_status_t){0};
    portEXIT_CRITICAL(&guard);
}

static bool valid(const char *ssid, const char *password)
{
    return ssid && password && strlen(ssid) <= 32 && strlen(password) <= 63;
}

esp_err_t wifi_mgr_configure(const char *ssid, const char *password)
{
    if (!valid(ssid, password))
        return ESP_ERR_INVALID_ARG;
    credentials_t next = {0};
    strcpy(next.ssid, ssid);
    strcpy(next.password, password);
    portENTER_CRITICAL(&guard);
    bool active = started;
    if (active && memcmp(&next, &requested, sizeof next)) {
        requested = next;
        pending = true;
    }
    portEXIT_CRITICAL(&guard);
    return active ? ESP_OK : ESP_ERR_INVALID_STATE;
}

static wifi_mode_t desired_mode(int64_t now)
{
    if (!policy.configured)
        return WIFI_MODE_AP;
    return wifi_policy_ap(&policy, now) ? WIFI_MODE_APSTA : WIFI_MODE_STA;
}

static esp_err_t connect_sta(const credentials_t *credentials)
{
    wifi_config_t config = {0};
    // 驱动的 32 字节 SSID 可以没有结尾 NUL。
    memcpy(config.sta.ssid, credentials->ssid, sizeof config.sta.ssid);
    memcpy(config.sta.password, credentials->password, sizeof config.sta.password);
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    return err == ESP_OK ? esp_wifi_connect() : err;
}

static void manage(void *arg)
{
    wifi_mgr_status_t next;
    wifi_mgr_status(&next);
    bool first = true;
    for (;;) {
        xSemaphoreTake(radio, portMAX_DELAY);
        int64_t now = esp_timer_get_time() / 1000;
        portENTER_CRITICAL(&guard);
        credentials_t credentials = requested;
        bool changed = pending;
        wifi_link_t event = link_event;
        esp_ip4_addr_t ip = address;
        pending = false;
        link_event = WIFI_LINK_NONE;
        portEXIT_CRITICAL(&guard);

        bool disconnect = changed ?
            wifi_policy_configure(&policy, credentials.ssid[0] != 0, now) :
            wifi_policy_link(&policy, event, now);
        if (disconnect)
            esp_wifi_disconnect();
        if (!policy.online)
            next.ip[0] = 0;
        else if (event == WIFI_LINK_GOT_IP)
            snprintf(next.ip, sizeof next.ip, IPSTR, IP2STR(&ip));

        wifi_mode_t desired = desired_mode(now);
        if (desired != mode) {
            esp_err_t err = esp_wifi_set_mode(desired);
            if (err == ESP_OK)
                mode = desired;
            else
                ESP_LOGW(TAG, "切换 Wi-Fi 模式失败：%s", esp_err_to_name(err));
        }
        if (mode != WIFI_MODE_AP && wifi_policy_connect(&policy, now)) {
            esp_err_t err = connect_sta(&credentials);
            if (err == ESP_OK)
                wifi_policy_started(&policy, now);
            else {
                ESP_LOGW(TAG, "发起连接失败：%s", esp_err_to_name(err));
                wifi_policy_failed(&policy, now);
            }
        }
        next.online = policy.online;
        next.ap = mode != WIFI_MODE_STA;
        xSemaphoreGive(radio);

        portENTER_CRITICAL(&guard);
        bool publish = first || next.online != status.online || next.ap != status.ap ||
                       strcmp(next.ip, status.ip);
        status = next;
        portEXIT_CRITICAL(&guard);
        if (publish) {
            if (notify_change)
                notify_change(&next);
            ESP_LOGI(TAG, "STA %s，热点 %s，管理栈最小余量 %u 字节",
                     next.online ? next.ip : policy.configured ? "重连中" : "关闭",
                     next.ap ? next.ap_ssid : "关闭", (unsigned)uxTaskGetStackHighWaterMark(NULL));
            first = false;
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

esp_err_t wifi_mgr_init(const char *ssid, const char *password,
                        void (*notify)(const wifi_mgr_status_t *))
{
    if (!valid(ssid, password))
        return ESP_ERR_INVALID_ARG;
    if (started)
        return ESP_ERR_INVALID_STATE;
    radio = xSemaphoreCreateMutex();
    if (!radio)
        return ESP_ERR_NO_MEM;
    esp_err_t ret = ESP_ERR_NO_MEM;
    bool driver = false, mdns = false;
    // 默认创建助手在内存不足时直接 abort，拆开以便同一路径回滚。
    esp_netif_config_t sta_cfg = ESP_NETIF_DEFAULT_WIFI_STA();
    esp_netif_config_t ap_cfg = ESP_NETIF_DEFAULT_WIFI_AP();
    esp_netif_t *sta = esp_netif_new(&sta_cfg);
    esp_netif_t *ap_netif = esp_netif_new(&ap_cfg);
    if (!sta || !ap_netif)
        goto fail;
    ESP_GOTO_ON_ERROR(esp_netif_attach_wifi_station(sta), fail, TAG, "绑定 STA 失败");
    ESP_GOTO_ON_ERROR(esp_netif_attach_wifi_ap(ap_netif), fail, TAG, "绑定热点失败");
    ESP_GOTO_ON_ERROR(esp_wifi_set_default_wifi_sta_handlers(), fail, TAG, "注册 STA 事件失败");
    ESP_GOTO_ON_ERROR(esp_wifi_set_default_wifi_ap_handlers(), fail, TAG, "注册热点事件失败");
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;
    ESP_GOTO_ON_ERROR(esp_wifi_init(&init), fail, TAG, "Wi-Fi 初始化失败");
    driver = true;
    ESP_GOTO_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), fail, TAG, "切换 Wi-Fi 存储失败");
    ESP_GOTO_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                                  on_link, NULL), fail, TAG, "注册断线事件失败");
    ESP_GOTO_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                  on_link, NULL), fail, TAG, "注册地址事件失败");
    ESP_GOTO_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP,
                                                  on_link, NULL), fail, TAG, "注册失去地址事件失败");

    // 启动前先配置 WPA2，避免运行中启用 AP 时短暂广播默认的开放热点。
    uint8_t mac[6];
    ESP_GOTO_ON_ERROR(esp_read_mac(mac, ESP_MAC_WIFI_STA), fail, TAG, "读取 MAC 失败");
    wifi_config_t ap = {.ap = {.authmode = WIFI_AUTH_WPA2_PSK, .max_connection = 4, .channel = 1}};
    snprintf(status.ap_ssid, sizeof status.ap_ssid, "ShellSense-%02X%02X", mac[4], mac[5]);
    memcpy(ap.ap.ssid, status.ap_ssid, sizeof status.ap_ssid);
    memcpy(ap.ap.password, hostname, sizeof hostname);
    ESP_GOTO_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_APSTA), fail, TAG, "准备热点失败");
    ESP_GOTO_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &ap), fail, TAG, "配置热点失败");
    int64_t now = esp_timer_get_time() / 1000;
    wifi_policy_init(&policy, *ssid != 0, now, CONFIG_XIAO_SHELL_SENSE_AP_FALLBACK_S * 1000);
    mode = desired_mode(now);
    ESP_GOTO_ON_ERROR(esp_wifi_set_mode(mode), fail, TAG, "设置 Wi-Fi 模式失败");
    strcpy(requested.ssid, ssid);
    strcpy(requested.password, password);
    notify_change = notify;
    mdns = mdns_init() == ESP_OK;
    if (mdns && mdns_hostname_set(hostname) != ESP_OK) {
        mdns_free();
        mdns = false;
    }
    if (!mdns)
        ESP_LOGW(TAG, "mDNS 初始化失败，请使用 IP 地址");
    ESP_GOTO_ON_ERROR(esp_wifi_start(), fail, TAG, "Wi-Fi 启动失败");
    started = true;
    if (xTaskCreate(manage, "wifi_mgr", 4096, NULL, 4, NULL) != pdPASS) {
        ret = ESP_ERR_NO_MEM;
        goto fail;
    }
    return ESP_OK;

fail:
    if (started) {
        started = false;
        esp_wifi_stop();
    }
    if (mdns)
        mdns_free();
    if (driver) {
        esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_LOST_IP, on_link);
        esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, on_link);
        esp_event_handler_unregister(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_link);
        esp_wifi_deinit();
    }
    esp_netif_destroy_default_wifi(ap_netif);
    esp_netif_destroy_default_wifi(sta);
    vSemaphoreDelete(radio);
    radio = NULL;
    link_event = WIFI_LINK_NONE;
    notify_change = NULL;
    return ret;
}

esp_err_t wifi_mgr_scan(wifi_network_t *out, size_t *count)
{
    if (count)
        *count = 0;
    if (!out || !count)
        return ESP_ERR_INVALID_ARG;
    if (!started)
        return ESP_ERR_INVALID_STATE;
    if (!xSemaphoreTake(radio, 0))
        return ESP_ERR_WIFI_STATE;
    bool temporary = mode == WIFI_MODE_AP;
    esp_err_t err = temporary ? esp_wifi_set_mode(WIFI_MODE_APSTA) : ESP_OK;
    if (err == ESP_OK)
        err = esp_wifi_scan_start(NULL, true);
    if (err == ESP_OK) {
        uint16_t n = WIFI_SCAN_LIMIT;
        wifi_ap_record_t *records = calloc(n, sizeof *records);
        err = records ? esp_wifi_scan_get_ap_records(&n, records) : ESP_ERR_NO_MEM;
        if (err != ESP_OK)
            esp_wifi_clear_ap_list();
        else {
            for (size_t i = 0; i < n; ++i) {
                memcpy(out[i].ssid, records[i].ssid, 32);
                out[i].ssid[32] = 0;
                out[i].rssi = records[i].rssi;
                out[i].secured = records[i].authmode != WIFI_AUTH_OPEN;
            }
            *count = n;
        }
        free(records);
    }
    if (temporary && esp_wifi_set_mode(WIFI_MODE_AP) != ESP_OK)
        mode = WIFI_MODE_APSTA;  // 交给管理任务恢复
    xSemaphoreGive(radio);
    return err;
}
