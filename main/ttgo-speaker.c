#include "esp_err.h"
#include "esp_log.h"
#include "recorder.h"
#include "record_button.h"
#include "sdkconfig.h"
#include "recording_storage.h"
#include "wifi_connection.h"
#include "display.h"

static const char *TAG = "recorder";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting TTGO voice recorder");
    const esp_err_t display_error = display_init();
    if (display_error != ESP_OK) ESP_LOGW(TAG, "LCD initialization: %s", esp_err_to_name(display_error));

    esp_err_t network_error = wifi_connection_init();
    if (network_error != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi initialization: %s; upload unavailable", esp_err_to_name(network_error));
    }

    esp_err_t err = recording_storage_init();
    if (err != ESP_OK) {
        display_show(DISPLAY_ERROR, "STORAGE UNAVAILABLE");
        return;
    }
    err = recorder_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Recorder initialization failed: %s", esp_err_to_name(err));
        return;
    }

#if CONFIG_TTGO_RECORDER_SELF_TEST
    err = recorder_run_self_tests();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Self-test failed: %s", esp_err_to_name(err));
        return;
    }
#endif
#if CONFIG_TTGO_RECORD_ON_BOOT
    for (unsigned i = 0; i < CONFIG_TTGO_BOOT_RECORDING_COUNT; ++i) {
        ESP_ERROR_CHECK(recorder_request());
        ESP_ERROR_CHECK(recorder_wait_idle(90000));
    }
    ESP_LOGI(TAG, "BOOT RECORDINGS: %u/%u returned to idle",
             CONFIG_TTGO_BOOT_RECORDING_COUNT, CONFIG_TTGO_BOOT_RECORDING_COUNT);
#endif
    err = record_button_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Button initialization failed: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "Press and release GPIO35 button to record audio");
}
