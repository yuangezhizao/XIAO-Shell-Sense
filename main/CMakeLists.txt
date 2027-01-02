idf_component_register(
    SRCS "main.c" "core/roi_detector.c" "core/avi_writer.c"
         "core/storage_policy.c" "core/status_text.c"
         "core/ha_discovery.c" "core/daily_brief.c"
         "core/settings_policy.c" "net/settings.c"
         "core/wifi_policy.c" "net/wifi_mgr.c" "net/time_sync.c"
         "core/boot_policy.c" "hal/boot_key.c"
         "core/jpeg_frame.c" "hal/cam_hal.c" "hal/oled_hal.c" "hal/sd_storage.c"
    INCLUDE_DIRS "core" "hal"
    PRIV_REQUIRES codecraft_config esp_psram esp_timer espressif__esp32-camera espressif__esp_jpeg
                  espressif__cjson esp_driver_i2c esp_driver_sdspi esp_driver_spi fatfs nvs_flash mbedtls
                  esp_wifi esp_netif esp_event espressif__mdns esp_driver_gpio
)
