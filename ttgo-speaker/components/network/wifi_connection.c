#include "wifi_connection.h"

#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "wifi";
static EventGroupHandle_t network_events;
static bool started;
enum { IP_READY = BIT0 };

static void network_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        (void)esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(network_events, IP_READY);
        /* SDK connect performs the scan/association asynchronously. There is no
         * application task, delay, HTTP work or display access in this callback. */
        (void)esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_STOP) {
        xEventGroupClearBits(network_events, IP_READY);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        ESP_LOGI(TAG, "IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(network_events, IP_READY);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        xEventGroupClearBits(network_events, IP_READY);
    }
}

esp_err_t wifi_connection_init(void)
{
    if (started || network_events != NULL) return ESP_ERR_INVALID_STATE;
    if (CONFIG_TTGO_WIFI_SSID[0] == '\0') {
        ESP_LOGI(TAG, "No SSID configured; recording without upload");
        return ESP_OK;
    }
    const size_t ssid_length = strlen(CONFIG_TTGO_WIFI_SSID);
    const size_t password_length = strlen(CONFIG_TTGO_WIFI_PASSWORD);
    wifi_config_t station = {0};
    if (ssid_length > sizeof(station.sta.ssid) || password_length > sizeof(station.sta.password)) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) return err; /* Never silently erase NVS. */
    err = esp_netif_init();
    if (err != ESP_OK) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK) return err;
    network_events = xEventGroupCreate();
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    esp_event_handler_instance_t wifi_handler = NULL, ip_handler = NULL;
    bool wifi_initialized = false;
    if (network_events == NULL || netif == NULL) {
        err = ESP_ERR_NO_MEM;
        goto failed;
    }
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&config);
    if (err != ESP_OK) goto failed;
    wifi_initialized = true;
    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               network_event, NULL, &wifi_handler);
    if (err != ESP_OK) goto failed;
    err = esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID,
                                               network_event, NULL, &ip_handler);
    if (err != ESP_OK) goto failed;
    memcpy(station.sta.ssid, CONFIG_TTGO_WIFI_SSID, ssid_length);
    memcpy(station.sta.password, CONFIG_TTGO_WIFI_PASSWORD, password_length);
    if ((err = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK ||
        (err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK ||
        (err = esp_wifi_set_config(WIFI_IF_STA, &station)) != ESP_OK ||
        (err = esp_wifi_start()) != ESP_OK) goto failed;
    started = true;
    return ESP_OK;

failed:
    if (ip_handler != NULL) esp_event_handler_instance_unregister(IP_EVENT, ESP_EVENT_ANY_ID, ip_handler);
    if (wifi_handler != NULL) esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler);
    if (wifi_initialized) esp_wifi_deinit();
    if (netif != NULL) esp_netif_destroy_default_wifi(netif);
    if (network_events != NULL) vEventGroupDelete(network_events);
    network_events = NULL;
    esp_event_loop_delete_default();
    return err;
}

esp_err_t wifi_connection_wait(uint32_t timeout_ms)
{
    if (!started) return ESP_ERR_INVALID_STATE;
    const EventBits_t bits = xEventGroupWaitBits(network_events, IP_READY, pdFALSE, pdFALSE,
                                                pdMS_TO_TICKS(timeout_ms));
    return (bits & IP_READY) != 0 ? ESP_OK : ESP_ERR_TIMEOUT;
}
