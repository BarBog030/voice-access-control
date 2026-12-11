#include "esp_err.h"
#include "esp_log.h"
#include "recorder.h"
#include "record_button.h"
#include "sdkconfig.h"
#include "recording_storage.h"
#include "wifi_connection.h"
#include "display.h"

#if CONFIG_TTGO_BOOT_WIFI_CYCLE
#include "esp_wifi.h"
#endif

#if CONFIG_TTGO_BOOT_IDLE_CHECK_MS > 0
#include <inttypes.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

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
#if CONFIG_TTGO_BOOT_WIFI_CYCLE
        if (i == 1) {
            ESP_LOGI(TAG, "BOOT WIFI CHECK: stopping station for session 2");
            ESP_ERROR_CHECK(esp_wifi_stop());
        }
#endif
        ESP_ERROR_CHECK(recorder_request());
        ESP_ERROR_CHECK(recorder_wait_idle(90000));
#if CONFIG_TTGO_BOOT_WIFI_CYCLE
        if (i == 1) {
            ESP_LOGI(TAG, "BOOT WIFI CHECK: restarting station before session 3");
            ESP_ERROR_CHECK(esp_wifi_start());
        }
#endif
    }
    ESP_LOGI(TAG, "BOOT RECORDINGS: %u/%u returned to idle",
             CONFIG_TTGO_BOOT_RECORDING_COUNT, CONFIG_TTGO_BOOT_RECORDING_COUNT);
#if CONFIG_TTGO_BOOT_IDLE_CHECK_MS > 0
    /* Compare in the same startup-task lifetime, before enabling the button.
     * Returning from app_main would itself release the startup task's stack. */
    const size_t heap_before_idle = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    ESP_LOGI(TAG, "BOOT IDLE CHECK: waiting %u ms; heap=%zu",
             CONFIG_TTGO_BOOT_IDLE_CHECK_MS, heap_before_idle);
    vTaskDelay(pdMS_TO_TICKS(CONFIG_TTGO_BOOT_IDLE_CHECK_MS));
    const size_t heap_after_idle = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    ESP_LOGI(TAG, "BOOT IDLE CHECK: before=%zu after=%zu released=%" PRId64 " B",
             heap_before_idle, heap_after_idle,
             (int64_t)heap_after_idle - (int64_t)heap_before_idle);
#endif
#endif
    err = record_button_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Button initialization failed: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "Press and release GPIO35 button to record audio");
}
