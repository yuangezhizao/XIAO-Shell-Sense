/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ha_discovery.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *field(cJSON *obj, const char *key)
{
    char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, key));
    assert(value && *value);
    return value;
}

int main(void)
{
    const ha_device_t dev = {
        .mac = {1, 2, 3, 0x0a, 0xb4, 0xcd}, .name = "小\"龟\\缸", .sw_version = "1.2"
    };
    const char *node = "XIAO-Shell-Sense_0ab4cd";
    const char *available = "XIAO-Shell-Sense/XIAO-Shell-Sense_0ab4cd/availability";
    const struct {
        const char *component, *object, *key, *suffix;
    } expected[] = {
        [HA_SNAPSHOT] = {"camera", "snapshot", "topic", "snapshot/image"},
        [HA_PRESENCE] = {"binary_sensor", "presence", "state_topic", "presence/state"},
        [HA_TODAY_COUNT] = {"sensor", "today_count", "state_topic", "today_count/state"},
        [HA_STORAGE] = {"sensor", "storage", "state_topic", "storage/state"},
        [HA_DAILY_BRIEF] = {"sensor", "daily_brief", "state_topic", "daily_brief/state"},
        [HA_CAPTURE] = {"button", "capture", "command_topic", "capture/set"},
        [HA_BRIEF] = {"button", "brief", "command_topic", "brief/set"},
    };
    assert(HA_ENTITY_COUNT == 7);
    char topic[128], json[1024], want[128];
    assert(ha_node_id(&dev, topic, sizeof topic) && !strcmp(topic, node));
    assert(ha_availability_topic(&dev, topic, sizeof topic) && !strcmp(topic, available));
    cJSON *common = NULL;
    for (int i = 0; i < HA_ENTITY_COUNT; i++) {
        assert(ha_discovery_topic(&dev, i, topic, sizeof topic));
        snprintf(want, sizeof want, "homeassistant/%s/%s/%s/config",
                 expected[i].component, node, expected[i].object);
        assert(!strcmp(topic, want));
        assert(ha_entity_topic(&dev, i, topic, sizeof topic));
        snprintf(want, sizeof want, "XIAO-Shell-Sense/%s/%s", node, expected[i].suffix);
        assert(!strcmp(topic, want));
        assert(ha_discovery_json(&dev, i, json, sizeof json));
        cJSON *root = cJSON_Parse(json);
        assert(root && (unsigned char)field(root, "name")[0] >= 0x80);
        snprintf(want, sizeof want, "%s_%s", node, expected[i].object);
        assert(!strcmp(field(root, "unique_id"), want));
        assert(!strcmp(field(root, "availability_topic"), available));
        assert(!strcmp(field(root, "payload_available"), "online"));
        assert(!strcmp(field(root, "payload_not_available"), "offline"));
        assert(!strcmp(field(root, expected[i].key), topic));
        assert(!cJSON_HasObjectItem(root, "object_id"));
        if (i == HA_SNAPSHOT)
            assert(!cJSON_HasObjectItem(root, "image_encoding"));
        if (i == HA_CAPTURE || i == HA_BRIEF)
            assert(!strcmp(field(root, "payload_press"), "PRESS"));
        if (i == HA_PRESENCE) {
            assert(!strcmp(field(root, "payload_on"), "ON"));
            assert(!strcmp(field(root, "payload_off"), "OFF"));
        }
        cJSON *device = cJSON_GetObjectItemCaseSensitive(root, "device");
        if (!common)
            common = cJSON_Duplicate(device, true);
        assert(cJSON_Compare(common, device, true));
        cJSON *ids = cJSON_GetObjectItemCaseSensitive(device, "identifiers");
        assert(cJSON_IsArray(ids) && !strcmp(cJSON_GetStringValue(cJSON_GetArrayItem(ids, 0)), node));
        assert(!strcmp(field(device, "name"), dev.name));
        assert(!strcmp(field(device, "sw_version"), dev.sw_version));
        field(device, "manufacturer");
        field(device, "model");
        cJSON_Delete(root);
        size_t n = strlen(json);
        assert(ha_discovery_json(&dev, i, json, n + 1));
        assert(!ha_discovery_json(&dev, i, json, n));
    }
    cJSON_Delete(common);
    assert(!ha_entity_topic(&dev, HA_ENTITY_COUNT, topic, sizeof topic));
    assert(!ha_discovery_topic(&dev, (ha_entity_t)-1, topic, sizeof topic));
    assert(!ha_discovery_json(&dev, HA_ENTITY_COUNT, json, sizeof json));
    assert(!ha_node_id(&dev, topic, strlen(node)));
    assert(!ha_availability_topic(&dev, topic, 5));
    assert(!ha_entity_topic(&dev, HA_STORAGE, topic, 5));
    assert(!ha_discovery_topic(&dev, HA_BRIEF, topic, 5));
    ha_device_t other = dev;
    other.name = "12345678901234567890123456789012";
    assert(ha_discovery_json(&other, HA_STORAGE, json, sizeof json));
    other.name = "123456789012345678901234567890123";
    assert(!ha_discovery_json(&other, HA_STORAGE, json, sizeof json));
}
