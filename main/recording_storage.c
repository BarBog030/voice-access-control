#include "recording_storage.h"

#include "esp_log.h"
#include "esp_spiffs.h"
#include "sdkconfig.h"
#include <errno.h>
#include <stdio.h>
#include <stdint.h>

esp_err_t recording_storage_init(void)
{
    const esp_vfs_spiffs_conf_t config = {
        .base_path = "/spiffs",
        .partition_label = "audio",
        .max_files = 3,
#if CONFIG_TTGO_FORMAT_STORAGE_ON_MOUNT_FAILURE
        .format_if_mount_failed = true,
#else
        .format_if_mount_failed = false,
#endif
    };
    esp_err_t err = esp_vfs_spiffs_register(&config);
    if (err != ESP_OK) {
        ESP_LOGE("storage", "Mount failed: %s; formatting is %s",
                 esp_err_to_name(err), config.format_if_mount_failed ? "enabled" : "disabled");
        return err;
    }
    size_t total = 0, used = 0;
    err = esp_spiffs_info("audio", &total, &used);
    if (err == ESP_OK) {
        ESP_LOGI("storage", "SPIFFS: %zu / %zu bytes used", used, total);
    }
    return err;
}

esp_err_t recording_storage_prepare(size_t wav_bytes)
{
    /* A reset may leave the preceding .part. Delete it before reclaiming pages.
     * The last valid WAV is retained until its replacement has been closed. */
    if (remove(RECORDING_PATH ".part") != 0 && errno != ENOENT) {
        return ESP_FAIL;
    }
    if (wav_bytes > SIZE_MAX - 65536) return ESP_ERR_INVALID_SIZE;
    size_t total = 0, used = 0;
    const esp_err_t err = esp_spiffs_info("audio", &total, &used);
    if (err != ESP_OK) {
        ESP_LOGE("storage", "Could not check WAV space: %s", esp_err_to_name(err));
        return err;
    }
    if (used > total || wav_bytes + 65536 > total - used) {
        ESP_LOGE("storage", "Insufficient SPIFFS capacity for WAV and metadata reserve");
        return ESP_ERR_NOT_FINISHED;
    }
    /* Capacity includes deleted pages. Reclaim them before RX: hardware tests
     * without this pass lost DATA even with the 8 KiB file buffer. */
    const esp_err_t prepared = esp_spiffs_gc("audio", wav_bytes + 65536);
    if (prepared != ESP_OK) {
        ESP_LOGE("storage", "Could not prepare WAV pages: %s", esp_err_to_name(prepared));
    }
    return prepared;
}
