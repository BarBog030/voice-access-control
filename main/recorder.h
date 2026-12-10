#pragma once
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

/** Create the audio message queue and both tasks. Call once at startup. */
esp_err_t recorder_init(void);
/** Startup diagnostics only, before enabling the button; blocks without spinning. */
esp_err_t recorder_wait_idle(uint32_t timeout_ms);

/** Request one session from task context. Returns ESP_ERR_INVALID_STATE before
 *  initialization or while a request/session is already in flight.
 *  Busy requests are rejected immediately, never queued for later execution. */
esp_err_t recorder_request(void);

/** ISR counterpart. Caller initializes *higher_priority_task_woken to pdFALSE
 *  and calls portYIELD_FROM_ISR() if this function wakes a higher-priority task. */
esp_err_t recorder_request_from_isr(BaseType_t *higher_priority_task_woken);

/** Optional boot diagnostics; call from app_main before enabling button IRQs.
 *  Returns ESP_ERR_NOT_SUPPORTED when disabled in Kconfig. */
esp_err_t recorder_run_self_tests(void);
