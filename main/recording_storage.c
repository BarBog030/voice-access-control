#include "recording_storage.h"

#include "esp_log.h"
#include "esp_littlefs.h"
#include "sdkconfig.h"
#include <errno.h>
#include <stdio.h>
#include <stdint.h>

esp_err_t recording_storage_init(void)
{
    const esp_vfs_littlefs_conf_t config = {
        .base_path = "/audio",
        .partition_label = "audio",
#if CONFIG_TTGO_FORMAT_STORAGE_ON_MOUNT_FAILURE
        .format_if_mount_failed = true,
#else
        .format_if_mount_failed = false,
#endif
    };
    esp_err_t err = esp_vfs_littlefs_register(&config);
    if (err != ESP_OK) {
        ESP_LOGE("storage", "Mount failed: %s; formatting is %s",
                 esp_err_to_name(err), config.format_if_mount_failed ? "enabled" : "disabled");
        return err;
    }
    size_t total = 0, used = 0;
    err = esp_littlefs_info("audio", &total, &used);
    if (err == ESP_OK) {
        ESP_LOGI("storage", "LittleFS: %zu / %zu bytes used", used, total);
    }
    return err;
}

esp_err_t recording_storage_prepare(size_t wav_bytes)
{
    /* A reset may leave the preceding .part. Delete it before opening a file.
     * The last valid WAV is retained until its replacement has been closed. */
    if (remove(RECORDING_PATH ".part") != 0 && errno != ENOENT) {
        return ESP_FAIL;
    }
    if (wav_bytes > SIZE_MAX - 65536) return ESP_ERR_INVALID_SIZE;
    size_t total = 0, used = 0;
    const esp_err_t err = esp_littlefs_info("audio", &total, &used);
    if (err != ESP_OK) {
        ESP_LOGE("storage", "Could not check WAV space: %s", esp_err_to_name(err));
        return err;
    }
    if (used > total || wav_bytes + 65536 > total - used) {
        ESP_LOGE("storage", "Insufficient LittleFS capacity for WAV and metadata reserve");
        return ESP_ERR_NOT_FINISHED;
    }
    /* LittleFS manages allocation/erase during writes; no whole-file GC pass.
     * The reserve is a preflight check, not a guarantee against I/O errors. */
    return ESP_OK;
}
