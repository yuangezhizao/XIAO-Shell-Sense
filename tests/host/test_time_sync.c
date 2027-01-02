/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "time_sync.h"
#include "esp_event.h"
#include "esp_netif_sntp.h"
#include <assert.h>
#include <string.h>

static esp_event_handler_t on_sync;
static const char *scenario;
static bool allocated;
static int starts;
static time_t now = 1798761600; // 2027-01-01 00:00:00 UTC

time_t __wrap_time(time_t *out)
{
    if (out)
        *out = now;
    return now;
}

esp_err_t esp_event_handler_register(esp_event_base_t base, int32_t id, esp_event_handler_t fn,
                                     void *arg)
{
    assert(base == NETIF_SNTP_EVENT && id == NETIF_SNTP_TIME_SYNC && !arg);
    if (!strcmp(scenario, "event"))
        return ESP_FAIL;
    on_sync = fn;
    return ESP_OK;
}

esp_err_t esp_netif_sntp_init(const esp_sntp_config_t *config)
{
    assert(!allocated && !config->start && !config->wait_for_sync);
    if (!strcmp(scenario, "sntp"))
        return ESP_FAIL;
    allocated = true;
    return ESP_OK;
}

void esp_netif_sntp_deinit(void)
{
    assert(allocated);
    allocated = false;
}

esp_err_t esp_netif_sntp_start(void)
{
    assert(allocated);
    ++starts;
    return ESP_OK;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    scenario = argv[1];
    struct tm local;
    if (strcmp(scenario, "offline")) {
        const char *zone = !strcmp(scenario, "zone") ? "" : "UTC0";
        assert(time_sync_init(zone, NULL) != ESP_OK);
        assert(!allocated && !on_sync);
        assert(time_sync_set_zone("UTC0") == ESP_ERR_INVALID_STATE);
        assert(time_sync_network(true) == ESP_ERR_INVALID_STATE);
        assert(!time_sync_local(&local));
        return 0;
    }

    assert(time_sync_init("CST-8", NULL) == ESP_OK);
    assert(!time_sync_local(&local));
    assert(time_sync_network(true) == ESP_OK && starts == 1);
    assert(!time_sync_local(&local));
    esp_netif_sntp_time_sync_t event = {.tv.tv_sec = now};
    on_sync(NULL, NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC, &event);
    assert(time_sync_local(&local) && local.tm_hour == 8);
    assert(time_sync_network(false) == ESP_OK);
    now += 3600;
    assert(time_sync_local(&local) && local.tm_hour == 9);
    assert(time_sync_set_zone("UTC0") == ESP_OK);
    assert(time_sync_local(&local) && local.tm_hour == 1);
    assert(time_sync_network(true) == ESP_OK && starts == 2);
    now = 0;
    assert(!time_sync_local(&local));
}
