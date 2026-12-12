#include "storage_self_test.h"

#include <errno.h>
#include <stdio.h>
#include "esp_littlefs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "storage_test";
static const char *FILL_PATH = "/audio/self-test-fill.bin";

esp_err_t storage_self_test_cleanup(void)
{
    return remove(FILL_PATH) == 0 || errno == ENOENT ? ESP_OK : ESP_FAIL;
}

esp_err_t storage_self_test_fill(void)
{
    esp_err_t err = storage_self_test_cleanup();
    if (err != ESP_OK) return err;
    size_t total = 0, used = 0;
    err = esp_littlefs_info("audio", &total, &used);
    if (err != ESP_OK) return err;
    /* Leave some physical space, but less than one WAV plus the production
     * metadata reserve. Exercise the real check without exhausting every
     * block or touching the previous WAV. */
    const size_t required = 160044 + 65536;
    if (used > total || total - used <= required) return ESP_ERR_INVALID_STATE;
    size_t remaining = total - used - required + 4096;
    FILE *file = fopen(FILL_PATH, "wb");
    if (file == NULL) return ESP_FAIL;
    static const unsigned char zeros[8192] = {0};
    while (remaining > 0) {
        const size_t count = remaining < sizeof(zeros) ? remaining : sizeof(zeros);
        if (fwrite(zeros, 1, count, file) != count) {
            err = ESP_FAIL;
            break;
        }
        remaining -= count;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (fclose(file) != 0) err = ESP_FAIL;
    if (err == ESP_OK) err = esp_littlefs_info("audio", &total, &used);
    if (err == ESP_OK && (used > total || total - used >= required)) err = ESP_FAIL;
    if (err != ESP_OK) {
        (void)storage_self_test_cleanup();
        return err;
    }
    ESP_LOGI(TAG, "Capacity fixture ready: %zu bytes free; session requires %zu",
             total - used, required);
    return ESP_OK;
}
