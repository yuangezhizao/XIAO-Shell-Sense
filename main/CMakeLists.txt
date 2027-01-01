idf_component_register(
    SRCS "main.c" "core/roi_detector.c" "core/avi_writer.c"
         "core/ha_discovery.c" "core/daily_brief.c"
    INCLUDE_DIRS "core"
    PRIV_REQUIRES codecraft_config esp_psram espressif__cjson
)
