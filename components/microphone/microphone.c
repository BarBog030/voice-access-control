#include "microphone.h"

#include <stdatomic.h>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "sdkconfig.h"

_Static_assert(ATOMIC_BOOL_LOCK_FREE == 2, "I2S overflow callback requires lock-free atomics");
static i2s_chan_handle_t rx_channel;
static DRAM_ATTR atomic_bool overflow;

static bool IRAM_ATTR on_overflow(i2s_chan_handle_t channel,
                                  i2s_event_data_t *event, void *context)
{
    (void)channel;
    (void)event;
    (void)context;
    atomic_store_explicit(&overflow, true, memory_order_relaxed);
    return false;
}

esp_err_t microphone_stop(void)
{
    if (rx_channel == NULL) return ESP_OK;
    esp_err_t err = i2s_channel_disable(rx_channel);
    if (atomic_load_explicit(&overflow, memory_order_relaxed) && err == ESP_OK) {
        err = ESP_ERR_INVALID_STATE;
    }
    const esp_err_t released = i2s_del_channel(rx_channel);
    rx_channel = NULL;
    return err == ESP_OK ? released : err;
}

esp_err_t microphone_start(uint32_t sample_rate_hz)
{
    if (rx_channel != NULL) return ESP_ERR_INVALID_STATE;
    if (!GPIO_IS_VALID_OUTPUT_GPIO(CONFIG_TTGO_MIC_BCLK_GPIO) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(CONFIG_TTGO_MIC_WS_GPIO) ||
        !GPIO_IS_VALID_GPIO(CONFIG_TTGO_MIC_DATA_GPIO) ||
        CONFIG_TTGO_MIC_BCLK_GPIO == CONFIG_TTGO_MIC_WS_GPIO ||
        CONFIG_TTGO_MIC_BCLK_GPIO == CONFIG_TTGO_MIC_DATA_GPIO ||
        CONFIG_TTGO_MIC_WS_GPIO == CONFIG_TTGO_MIC_DATA_GPIO) {
        return ESP_ERR_INVALID_ARG;
    }
    atomic_store(&overflow, false);
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = 8;
    channel.dma_frame_num = 256;
    esp_err_t err = i2s_new_channel(&channel, NULL, &rx_channel);
    if (err != ESP_OK) return err;

    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate_hz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                       I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = CONFIG_TTGO_MIC_BCLK_GPIO,
            .ws = CONFIG_TTGO_MIC_WS_GPIO,
            .dout = I2S_GPIO_UNUSED,
            .din = CONFIG_TTGO_MIC_DATA_GPIO,
        },
    };
#if CONFIG_TTGO_MIC_RIGHT_SLOT
    config.slot_cfg.slot_mask = I2S_STD_SLOT_RIGHT;
#endif
    err = i2s_channel_init_std_mode(rx_channel, &config);
    if (err == ESP_OK) {
        /* Discharge the tri-stated SD line; an external 100 kohm pull-down
         * remains the microphone datasheet's recommendation. */
        err = gpio_set_pull_mode(CONFIG_TTGO_MIC_DATA_GPIO, GPIO_PULLDOWN_ONLY);
    }
    const i2s_event_callbacks_t callbacks = {.on_recv_q_ovf = on_overflow};
    if (err == ESP_OK) err = i2s_channel_register_event_callback(rx_channel, &callbacks, NULL);
    if (err == ESP_OK) err = i2s_channel_enable(rx_channel);
    if (err != ESP_OK) {
        i2s_del_channel(rx_channel);
        rx_channel = NULL;
        return err;
    }
    ESP_LOGI("microphone", "RX: BCLK=%d WS=%d SD=%d; 32-bit mono, 8 x 256 DMA frames",
             CONFIG_TTGO_MIC_BCLK_GPIO, CONFIG_TTGO_MIC_WS_GPIO, CONFIG_TTGO_MIC_DATA_GPIO);
    return ESP_OK;
}

esp_err_t microphone_read(int32_t *slots, size_t capacity, size_t *count)
{
    if (rx_channel == NULL || slots == NULL || capacity == 0 || count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *count = 0;
    if (atomic_load(&overflow)) return ESP_ERR_INVALID_STATE;
    size_t bytes = 0;
    /* This API accepts milliseconds, unlike queue APIs which accept ticks. */
    esp_err_t err = i2s_channel_read(rx_channel, slots, capacity * sizeof(*slots), &bytes, 250);
    if (atomic_load(&overflow)) return ESP_ERR_INVALID_STATE;
    if (err != ESP_OK) return err;
    if (bytes == 0 || bytes % sizeof(*slots) != 0) return ESP_FAIL;
    *count = bytes / sizeof(*slots);
    return ESP_OK;
}
