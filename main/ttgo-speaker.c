#include "audio_capture.h"
#include "esp_err.h"
#include "esp_log.h"
#include "recorder.h"

static const char *TAG = "recorder";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting TTGO voice recorder");

    esp_err_t err = recorder_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Recorder initialization failed: %s", esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "Requesting one synthetic recording");
    err = audio_capture_request();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Recording request failed: %s", esp_err_to_name(err));
    }
}
