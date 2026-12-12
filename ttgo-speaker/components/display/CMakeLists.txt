idf_component_register(
    SRCS "display.c" "display_scene.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_lcd esp_driver_spi esp_driver_gpio freertos heap log esp_timer
    REQUIRES esp_common
)

# Pixel loops are CPU work even in an otherwise debug-friendly firmware build.
set_source_files_properties("display_scene.c" PROPERTIES COMPILE_OPTIONS "-O2")
