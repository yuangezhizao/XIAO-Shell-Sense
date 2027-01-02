/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <sys/time.h>

enum { NETIF_SNTP_EVENT, NETIF_SNTP_TIME_SYNC };
typedef struct { struct timeval tv; } esp_netif_sntp_time_sync_t;
typedef struct { bool start, wait_for_sync; } esp_sntp_config_t;
#define ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(count, servers) { true, true }

esp_err_t esp_netif_sntp_init(const esp_sntp_config_t *config);
esp_err_t esp_netif_sntp_start(void);
void esp_netif_sntp_deinit(void);
