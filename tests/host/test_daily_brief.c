/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "daily_brief.h"
#include "cJSON.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void check_request(daily_stats_t stats)
{
    char json[1024];
    assert(daily_brief_request(&stats, json, sizeof json));
    cJSON *root = cJSON_Parse(json);
    assert(cJSON_IsObject(root) && cJSON_GetArraySize(root) == 2);
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root, "max_tokens")) == 120);
    cJSON *messages = cJSON_GetObjectItemCaseSensitive(root, "messages");
    assert(cJSON_IsArray(messages));
    bool rules = false, data = false;
    cJSON *m;
    cJSON_ArrayForEach(m, messages) {
        assert(cJSON_GetArraySize(m) == 2);
        const char *role = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(m, "role"));
        const char *p = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(m, "content"));
        assert(role && p);
        if (!strcmp(role, "system")) {
            assert(strstr(p, "一句") && strstr(p, "物种") && strstr(p, "健康") && strstr(p, "编造"));
            rules = true;
        } else {
            assert(!strcmp(role, "user") && strstr(p, stats.device_name));
            if (stats.captures) {
                assert(strstr(p, "12") && strstr(p, "95"));
                assert(strstr(p, stats.first_active));
                assert(strstr(p, stats.last_active ? stats.last_active : "未知"));
            } else {
                assert(strstr(p, "0") && strstr(p, "无抓拍"));
                assert(!strstr(p, "13:40"));
            }
            data = true;
        }
    }
    assert(rules && data);
    cJSON_Delete(root);
    size_t n = strlen(json);
    assert(daily_brief_request(&stats, json, n + 1));
    assert(!daily_brief_request(&stats, json, n));
}

#define RESPONSE(content, reason) \
    "{\"choices\":[{\"message\":{\"content\":" content "},\"finish_reason\":" reason "}]}"
#define GOOD RESPONSE("\"A龟\\ud840\\udc00。\"", "\"stop\"")

static void response(void)
{
    char text[64], reason[32];
    size_t n = strlen(GOOD);
    char *raw = malloc(n);
    assert(raw);
    memcpy(raw, GOOD, n);
    assert(daily_brief_parse(raw, n, text, sizeof text, reason, sizeof reason) == BRIEF_COMPLETE);
    assert(!strcmp(text, "A龟𠀀。") && !strcmp(reason, "stop"));
    free(raw);
    const char *prefix[] = {"", "A", "A", "A", "A龟", "A龟", "A龟", "A龟",
                            "A龟𠀀", "A龟𠀀", "A龟𠀀"};
    for (size_t i = 0; i < sizeof prefix / sizeof prefix[0]; i++) {
        assert(daily_brief_parse(GOOD, n, text, i + 1, reason, sizeof reason) == BRIEF_TRUNCATED);
        assert(!strcmp(text, prefix[i]));
    }
    assert(daily_brief_parse(GOOD, n, text, 12, reason, 5) == BRIEF_COMPLETE);
    assert(daily_brief_parse(GOOD, n, text, sizeof text, reason, 4) == BRIEF_TRUNCATED);
    assert(daily_brief_parse(GOOD, n, text, 0, reason, sizeof reason) == BRIEF_INVALID);
    const char *partial = RESPONSE("\"今天\"", "\"length\"");
    assert(daily_brief_parse(partial, strlen(partial), text, sizeof text, reason, sizeof reason)
           == BRIEF_INCOMPLETE);
    assert(!strcmp(text, "今天") && !strcmp(reason, "length"));
}

static void errors(void)
{
    const struct { const char *body; brief_status_t status; } cases[] = {
        {GOOD " \n", BRIEF_COMPLETE},
        {GOOD "garbage", BRIEF_BAD_JSON},
        {"{\"choices\":", BRIEF_BAD_JSON},
        {RESPONSE("\"a\\u0000b\"", "\"stop\""), BRIEF_BAD_JSON},
        {RESPONSE("\"a\\uX123\"", "\"stop\""), BRIEF_BAD_JSON},
        {RESPONSE("\"a\xe9\xbe\"", "\"stop\""), BRIEF_BAD_JSON},
        {RESPONSE("\"a\\u9f9f\"", "\"stop\""), BRIEF_COMPLETE},
        {RESPONSE("\"a\\\\u0000\"", "\"stop\""), BRIEF_COMPLETE},
        {RESPONSE("\"a\nb\"", "\"stop\""), BRIEF_BAD_JSON},
        {"{\"error\":{\"message\":\"拒绝\"}}", BRIEF_MISSING},
        {"[]", BRIEF_WRONG_TYPE},
        {"{\"choices\":[123]}", BRIEF_WRONG_TYPE},
        {"{\"choices\":[{\"message\":123,\"finish_reason\":\"stop\"}]}", BRIEF_WRONG_TYPE},
        {"{\"choices\":[]}", BRIEF_MISSING},
        {"{\"choices\":{}}", BRIEF_WRONG_TYPE},
        {"{\"choices\":[{\"finish_reason\":\"stop\"}]}", BRIEF_MISSING},
        {"{\"choices\":[{\"message\":{\"content\":\"完整吗\"}}]}", BRIEF_MISSING},
        {RESPONSE("null", "\"stop\""), BRIEF_WRONG_TYPE},
        {RESPONSE("123", "\"stop\""), BRIEF_WRONG_TYPE},
        {RESPONSE("\"ok\"", "true"), BRIEF_WRONG_TYPE},
        {RESPONSE("\"\"", "\"stop\""), BRIEF_INCOMPLETE},
        {RESPONSE("\"ok\"", "\"content_filter\""), BRIEF_INCOMPLETE},
        {RESPONSE("\"ok\"", "\"STOP\""), BRIEF_INCOMPLETE}
    };
    char text[64], reason[32];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const char *body = cases[i].body;
        assert(daily_brief_parse(body, strlen(body), text, sizeof text, reason, sizeof reason)
               == cases[i].status);
    }
}

int main(void)
{
    daily_stats_t stats = {"小\"龟\\缸\n", 12, "08:30", "13:40", 95};
    check_request(stats);
    stats.last_active = NULL;
    check_request(stats);
    stats.captures = stats.recorded_seconds = 0;
    stats.last_active = "13:40";
    check_request(stats);
    response();
    errors();
}
