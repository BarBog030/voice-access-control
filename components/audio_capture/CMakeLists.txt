idf_component_register(
    SRCS "audio_capture.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common freertos
    PRIV_REQUIRES audio_format microphone esp_timer log
)
