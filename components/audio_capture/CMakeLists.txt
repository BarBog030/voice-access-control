idf_component_register(
    SRCS "audio_capture.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES audio_format log freertos
)
