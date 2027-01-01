/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ha_discovery.h"
#include "json_output.h"
#include <stdio.h>

typedef struct {
    const char *component, *object, *name, *key, *suffix;
} entity_t;

static const entity_t entities[HA_ENTITY_COUNT] = {
    [HA_SNAPSHOT] = {"camera", "snapshot", "最新抓拍", "topic", "image"},
    [HA_PRESENCE] = {"binary_sensor", "presence", "检测到活动", "state_topic", "state"},
    [HA_TODAY_COUNT] = {"sensor", "today_count", "今日抓拍次数", "state_topic", "state"},
    [HA_STORAGE] = {"sensor", "storage", "存储状态", "state_topic", "state"},
    [HA_DAILY_BRIEF] = {"sensor", "daily_brief", "每日观察简报", "state_topic", "state"},
    [HA_CAPTURE] = {"button", "capture", "立即抓拍", "command_topic", "set"},
    [HA_BRIEF] = {"button", "brief", "生成今日简报", "command_topic", "set"},
};

enum { NODE_SIZE = sizeof "XIAO-Shell-Sense_000000" };

bool ha_node_id(const ha_device_t *device, char *out, size_t capacity)
{
    if (!device || !out || capacity < NODE_SIZE)
        return false;
    const uint8_t *mac = device->mac;
    return snprintf(out, capacity, "XIAO-Shell-Sense_%02x%02x%02x",
                    mac[3], mac[4], mac[5]) == NODE_SIZE - 1;
}

bool ha_discovery_topic(const ha_device_t *device, ha_entity_t entity, char *out, size_t capacity)
{
    char node[NODE_SIZE];
    if (!out || (unsigned)entity >= HA_ENTITY_COUNT || !ha_node_id(device, node, sizeof node))
        return false;
    const entity_t *e = &entities[entity];
    int n = snprintf(out, capacity, "homeassistant/%s/%s/%s/config", e->component, node, e->object);
    return n >= 0 && (size_t)n < capacity;
}

bool ha_entity_topic(const ha_device_t *device, ha_entity_t entity, char *out, size_t capacity)
{
    char node[NODE_SIZE];
    if (!out || (unsigned)entity >= HA_ENTITY_COUNT || !ha_node_id(device, node, sizeof node))
        return false;
    const entity_t *e = &entities[entity];
    int n = snprintf(out, capacity, "XIAO-Shell-Sense/%s/%s/%s", node, e->object, e->suffix);
    return n >= 0 && (size_t)n < capacity;
}

bool ha_availability_topic(const ha_device_t *device, char *out, size_t capacity)
{
    char node[NODE_SIZE];
    if (!out || !ha_node_id(device, node, sizeof node))
        return false;
    int n = snprintf(out, capacity, "XIAO-Shell-Sense/%s/availability", node);
    return n >= 0 && (size_t)n < capacity;
}

static bool add_device(cJSON *root, const ha_device_t *device, const char *node)
{
    cJSON *block = cJSON_AddObjectToObject(root, "device");
    if (!block)
        return false;
    cJSON *ids = cJSON_CreateStringArray(&node, 1);
    if (!ids || !cJSON_AddItemToObject(block, "identifiers", ids)) {
        cJSON_Delete(ids);
        return false;
    }
    return cJSON_AddStringToObject(block, "name", device->name) &&
           cJSON_AddStringToObject(block, "manufacturer", "XIAO-Shell-Sense") &&
           cJSON_AddStringToObject(block, "model", "XIAO ESP32S3 Sense") &&
           cJSON_AddStringToObject(block, "sw_version", device->sw_version);
}

bool ha_discovery_json(const ha_device_t *device, ha_entity_t entity, char *out, size_t capacity)
{
    char node[NODE_SIZE], topic[80], available[80], unique[48];
    if (!out || !ha_node_id(device, node, sizeof node) || !device->name ||
        strlen(device->name) > 32 || !device->sw_version ||
        !ha_entity_topic(device, entity, topic, sizeof topic) ||
        !ha_availability_topic(device, available, sizeof available))
        return false;
    const entity_t *e = &entities[entity];
    int n = snprintf(unique, sizeof unique, "%s_%s", node, e->object);
    if (n < 0 || (size_t)n >= sizeof unique)
        return false;

    cJSON *root = cJSON_CreateObject();
    bool ok = root && add_device(root, device, node) &&
              cJSON_AddStringToObject(root, "name", e->name) &&
              cJSON_AddStringToObject(root, "unique_id", unique) &&
              cJSON_AddStringToObject(root, "availability_topic", available) &&
              cJSON_AddStringToObject(root, "payload_available", "online") &&
              cJSON_AddStringToObject(root, "payload_not_available", "offline") &&
              cJSON_AddStringToObject(root, e->key, topic);
    if (ok && entity == HA_PRESENCE)
        ok = cJSON_AddStringToObject(root, "payload_on", "ON") &&
             cJSON_AddStringToObject(root, "payload_off", "OFF");
    if (ok && (entity == HA_CAPTURE || entity == HA_BRIEF))
        ok = cJSON_AddStringToObject(root, "payload_press", "PRESS");
    ok = ok && json_output(root, out, capacity);
    cJSON_Delete(root);
    return ok;
}
