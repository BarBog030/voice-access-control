idf_component_register(
    SRCS "wifi_connection.c" "audio_upload.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES nvs_flash esp_netif esp_event esp_wifi esp_http_client esp_timer esp_hw_support freertos log
)
