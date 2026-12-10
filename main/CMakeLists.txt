idf_component_register(
    SRCS "ttgo-speaker.c" "recorder.c" "recorder_session.c"
         "record_button.c" "button_debounce.c"
    PRIV_REQUIRES audio_capture log esp_common freertos esp_driver_gpio
)
