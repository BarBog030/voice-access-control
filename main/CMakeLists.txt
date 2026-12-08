idf_component_register(
    SRCS "ttgo-speaker.c" "recorder.c"
    PRIV_REQUIRES audio_capture log esp_common freertos
)
