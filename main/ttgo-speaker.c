#include "esp_err.h"
#include "esp_log.h"
#include "recorder.h"
#include "record_button.h"
#include "sdkconfig.h"

static const char *TAG = "recorder";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting TTGO voice recorder");

    esp_err_t err = recorder_init();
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
    err = record_button_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Button initialization failed: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "Press and release GPIO35 button to record synthetic audio");
}
