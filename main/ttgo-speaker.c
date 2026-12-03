#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_log.h"

typedef struct {
    uint32_t sample_rate_hz;
    uint32_t channels;
    uint32_t block_samples;
    uint32_t target_samples;
} audio_config_t;

static const char *TAG = "recorder";

static const audio_config_t audio_config = {
    .sample_rate_hz = 16000,
    .channels = 1,
    .block_samples = 1024,
    .target_samples = 80000,
};

static esp_err_t validate_audio_config(const audio_config_t *config)
{
    if (config == NULL || config->sample_rate_hz != 16000 ||
        config->channels != 1 || config->block_samples == 0 ||
        config->target_samples == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting TTGO voice recorder");

    const esp_err_t err = validate_audio_config(&audio_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Invalid audio configuration: %s", esp_err_to_name(err));
        return;
    }

    const size_t block_bytes = audio_config.block_samples * sizeof(int16_t);
    const size_t recording_bytes = audio_config.target_samples * sizeof(int16_t);

    ESP_LOGI(TAG, "Audio: %" PRIu32 " Hz, %" PRIu32 " channel, PCM16",
             audio_config.sample_rate_hz, audio_config.channels);
    ESP_LOGI(TAG, "Block: %" PRIu32 " samples, %zu bytes",
             audio_config.block_samples, block_bytes);
    ESP_LOGI(TAG, "Recording target: %" PRIu32 " samples, %zu bytes of PCM",
             audio_config.target_samples, recording_bytes);
}
