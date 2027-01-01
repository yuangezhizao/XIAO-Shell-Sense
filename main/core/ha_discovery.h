/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    HA_SNAPSHOT, HA_PRESENCE, HA_TODAY_COUNT, HA_STORAGE, HA_DAILY_BRIEF,
    HA_CAPTURE, HA_BRIEF, HA_ENTITY_COUNT
} ha_entity_t;

typedef struct {
    uint8_t mac[6];
    const char *name;  // UTF-8，最多 32 字节
    const char *sw_version;
} ha_device_t;

// 所有容量均含结尾 NUL。返回 false 时不得使用输出。
bool ha_node_id(const ha_device_t *device, char *out, size_t capacity);
bool ha_discovery_topic(const ha_device_t *device, ha_entity_t entity, char *out, size_t capacity);
bool ha_discovery_json(const ha_device_t *device, ha_entity_t entity, char *out, size_t capacity);
// 图片发布原始 JPEG；状态发布文本（活动为 ON/OFF）；两个按钮订阅 PRESS。
bool ha_entity_topic(const ha_device_t *device, ha_entity_t entity, char *out, size_t capacity);
// 上线发 online，遗嘱发 offline。
bool ha_availability_topic(const ha_device_t *device, char *out, size_t capacity);
