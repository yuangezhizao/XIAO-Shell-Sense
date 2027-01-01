idf_component_register(
    SRCS "main.c" "core/roi_detector.c" "core/avi_writer.c"
    INCLUDE_DIRS "core"
    PRIV_REQUIRES codecraft_config esp_psram
)
