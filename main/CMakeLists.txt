idf_component_register(
    SRCS "ttgo-speaker.c" "recorder.c" "recorder_session.c"
         "record_button.c" "button_debounce.c"
         "recording_storage.c" "recording_file.c"
    PRIV_REQUIRES audio_capture audio_format network server_protocol display log esp_common freertos esp_driver_gpio joltwallet__littlefs heap esp_timer
)
