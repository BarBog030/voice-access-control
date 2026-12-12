#pragma once

#include <stdint.h>
#include "esp_err.h"

/** Start the SDK's STA service. Empty SSID selects recording without networking. */
esp_err_t wifi_connection_init(void);
/** Wait for an IP address with a bound; Wi-Fi retries remain owned by the SDK. */
esp_err_t wifi_connection_wait(uint32_t timeout_ms);
