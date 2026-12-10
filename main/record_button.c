#include "record_button.h"

#include "button_debounce.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "recorder.h"

enum {
    RECORD_BUTTON_GPIO = GPIO_NUM_35,
    RECORD_BUTTON_DEBOUNCE_MS = 50,
};

_Static_assert(sizeof(TickType_t) == sizeof(uint32_t), "Debounce expects 32-bit ticks");
_Static_assert(pdMS_TO_TICKS(RECORD_BUTTON_DEBOUNCE_MS) > 0,
               "Debounce must span at least one tick");

static button_debounce_t debounce;
static bool initialized;

static void record_button_isr(void *arg)
{
    (void)arg;
    const bool high = gpio_get_level(RECORD_BUTTON_GPIO) != 0;
    const uint32_t now = (uint32_t)xTaskGetTickCountFromISR();
    if (!button_debounce_edge(&debounce, high, now,
                              pdMS_TO_TICKS(RECORD_BUTTON_DEBOUNCE_MS))) {
        return;
    }
    BaseType_t higher_priority_task_woken = pdFALSE;
    /* Busy requests are rejected at the edge, never retained until IDLE. */
    (void)recorder_request_from_isr(&higher_priority_task_woken);
    if (higher_priority_task_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

esp_err_t record_button_init(void)
{
    if (initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << RECORD_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        /* ESP32 GPIO35 has no internal pull resistors. */
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&config);
    if (err != ESP_OK) {
        return err;
    }
    /* This application owns the ISR service. Flags 0 deliberately do not
     * promise IRAM safety; the handler and all callees may reside in flash. */
    err = gpio_install_isr_service(0);
    if (err != ESP_OK) {
        return err;
    }
    debounce = (button_debounce_t){
        .high_since = (uint32_t)xTaskGetTickCount(),
        .was_high = gpio_get_level(RECORD_BUTTON_GPIO) != 0,
    };
    err = gpio_isr_handler_add(RECORD_BUTTON_GPIO, record_button_isr, NULL);
    if (err == ESP_OK) {
        /* Track release as well, so release bounce cannot start a new session. */
        err = gpio_set_intr_type(RECORD_BUTTON_GPIO, GPIO_INTR_ANYEDGE);
    }
    if (err == ESP_OK) {
        err = gpio_intr_enable(RECORD_BUTTON_GPIO);
    }
    if (err != ESP_OK) {
        gpio_intr_disable(RECORD_BUTTON_GPIO);
        gpio_isr_handler_remove(RECORD_BUTTON_GPIO);
        gpio_uninstall_isr_service();
        return err;
    }
    initialized = true;
    ESP_LOGI("record_button", "Ready: GPIO%d active LOW, debounce %u ms, level=%d",
             RECORD_BUTTON_GPIO, (unsigned)RECORD_BUTTON_DEBOUNCE_MS,
             gpio_get_level(RECORD_BUTTON_GPIO));
    return ESP_OK;
}
