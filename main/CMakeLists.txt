idf_component_register(
    SRCS "ttgo-speaker.c" "recorder.c" "recorder_session.c"
         "record_button.c" "button_debounce.c"
         "recording_storage.c" "recording_file.c"
    PRIV_REQUIRES audio_capture audio_format network server_protocol display log esp_common freertos esp_driver_gpio joltwallet__littlefs heap esp_timer esp_wifi
)

# Fault injection is excluded from ordinary firmware.
if(CONFIG_TTGO_RECORDER_SELF_TEST)
    target_sources(${COMPONENT_LIB} PRIVATE "storage_self_test.c")
endif()
