#include "display.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "display_scene.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if CONFIG_TTGO_LCD_ENABLED
enum { WIDTH = DISPLAY_WIDTH, HEIGHT = DISPLAY_HEIGHT, STRIPE_HEIGHT = 8,
       UI_STACK_BYTES = 6144, FRAME_INTERVAL_MS = 80 };
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint16_t *stripe;
static QueueHandle_t updates;
static TaskHandle_t ui_task;
static bool enabled; /* After initialization, owned only by display_task. */

static bool transfer_completed(esp_lcd_panel_io_handle_t io,
                               esp_lcd_panel_io_event_data_t *event, void *context)
{
    (void)io; (void)event;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)context, &woken);
    return woken == pdTRUE;
}

static bool render_region(const display_scene_t *frame, uint32_t elapsed, int top, int bottom)
{
    for (int y = top; y < bottom; y += STRIPE_HEIGHT) {
        const int height = bottom - y < STRIPE_HEIGHT ? bottom - y : STRIPE_HEIGHT;
        display_scene_render(frame, elapsed, y, height, stripe);
        for (int i = 0; i < WIDTH * height; ++i) {
            stripe[i] = (uint16_t)((stripe[i] >> 8) | (stripe[i] << 8));
        }
        const esp_err_t err = esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH, y + height, stripe);
        if (err != ESP_OK || xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
            /* A timed-out DMA may still reference stripe: retain its memory. */
            ESP_LOGE("display", "LCD transfer failed; audio remains available");
            return false;
        }
    }
    return true;
}

static unsigned upload_phase(const display_scene_t *s)
{
    return s->total == 0 ? 0 : s->completed < s->total ? 1 : 2;
}

static void display_task(void *arg)
{
    (void)arg;
    display_scene_t current = {.state = DISPLAY_STARTING};
    display_scene_t incoming;
    uint8_t smoothed[DISPLAY_BARS] = {0};
    int64_t changed_at = esp_timer_get_time();
    TickType_t wake = xTaskGetTickCount();
    uint32_t frames = 0;
    int64_t maximum_frame_us = 0;
    while (enabled) {
        bool full = frames == 0;
        if (xQueueReceive(updates, &incoming, 0) == pdTRUE) {
            const bool new_screen = incoming.state != current.state ||
                strcmp(incoming.detail, current.detail) != 0 ||
                incoming.has_score != current.has_score ||
                (incoming.has_score && incoming.score != current.score) ||
                incoming.result_hold_ms != current.result_hold_ms;
            if (new_screen) {
                full = true;
                changed_at = esp_timer_get_time();
                memset(smoothed, 0, sizeof(smoothed));
                ESP_LOGI("display", "Screen=%d frames=%" PRIu32 " max_frame=%" PRId64
                         " ms stack_free=%u B", (int)incoming.state, frames,
                         maximum_frame_us / 1000, (unsigned)uxTaskGetStackHighWaterMark(NULL));
            }
            if (incoming.state == DISPLAY_UPLOADING && upload_phase(&incoming) != upload_phase(&current)) full = true;
            current = incoming;
        }
        display_scene_t frame = current;
        for (int i = 0; i < DISPLAY_BARS; ++i) {
            const int target = current.levels[i];
            const int previous = smoothed[i];
            smoothed[i] = (uint8_t)(target > previous ? (previous + 3 * target) / 4 :
                                                       (3 * previous + target) / 4);
            frame.levels[i] = smoothed[i];
        }
        const uint32_t elapsed = (uint32_t)((esp_timer_get_time() - changed_at) / 1000);
        const int64_t started = esp_timer_get_time();
        if (full) {
            enabled = render_region(&frame, elapsed, 0, HEIGHT);
        } else {
            /* Static headers and text stay in panel RAM. No full framebuffer. */
            size_t count = 0;
            const display_region_t *regions = display_scene_dynamic_regions(current.state, &count);
            for (size_t i = 0; i < count && enabled; ++i) {
                enabled = render_region(&frame, elapsed, regions[i].top, regions[i].bottom);
            }
        }
        const int64_t duration = esp_timer_get_time() - started;
        if (duration > maximum_frame_us) maximum_frame_us = duration;
        ++frames;
        if (xTaskDelayUntil(&wake, pdMS_TO_TICKS(FRAME_INTERVAL_MS)) == pdFALSE) {
            wake = xTaskGetTickCount(); /* Drop missed frames, never busy catch up. */
        }
    }
    vTaskDelete(NULL);
}

static void publish(const display_scene_t *scene)
{
    /* The queue is created before callers can publish and lives until reboot.
     * Complete snapshots allow dropping intermediate telemetry, never PCM. */
    if (updates != NULL) (void)xQueueOverwrite(updates, scene);
}

static display_scene_t screen(display_state_t state, const char *detail)
{
    display_scene_t scene = {.state = state, .result_hold_ms = CONFIG_TTGO_RESULT_HOLD_MS};
    if (detail != NULL) snprintf(scene.detail, sizeof(scene.detail), "%s", detail);
    return scene;
}
#endif

void display_show(display_state_t state, const char *detail)
{
#if CONFIG_TTGO_LCD_ENABLED
    const display_scene_t scene = screen(state, detail);
    publish(&scene);
#else
    (void)state; (void)detail;
#endif
}

void display_show_result(display_state_t state, const char *detail, bool has_score, double score)
{
#if CONFIG_TTGO_LCD_ENABLED
    display_scene_t scene = screen(state, detail);
    scene.has_score = has_score;
    scene.score = score;
    publish(&scene);
#else
    (void)state; (void)detail; (void)has_score; (void)score;
#endif
}

void display_recording_progress(const int16_t *samples, uint32_t count,
                                uint32_t received, uint32_t target)
{
#if CONFIG_TTGO_LCD_ENABLED
    display_scene_t scene = screen(DISPLAY_RECORDING, "");
    scene.completed = received;
    scene.total = target;
    display_audio_levels(samples, count, scene.levels);
    publish(&scene);
#else
    (void)samples; (void)count; (void)received; (void)target;
#endif
}

void display_upload_progress(uint32_t sent, uint32_t total)
{
#if CONFIG_TTGO_LCD_ENABLED
    display_scene_t scene = screen(DISPLAY_UPLOADING, "");
    scene.completed = sent;
    scene.total = total;
    publish(&scene);
#else
    (void)sent; (void)total;
#endif
}

esp_err_t display_init(void)
{
#if !CONFIG_TTGO_LCD_ENABLED
    return ESP_OK;
#else
    if (panel != NULL || stripe != NULL || enabled) return ESP_ERR_INVALID_STATE;
    const gpio_config_t backlight = {.pin_bit_mask = 1ULL << 4, .mode = GPIO_MODE_OUTPUT};
    esp_err_t err = gpio_config(&backlight);
    if (err != ESP_OK) return err;
    gpio_set_level(4, 0);
    transfer_done = xSemaphoreCreateBinary();
    stripe = heap_caps_malloc(WIDTH * STRIPE_HEIGHT * sizeof(*stripe), MALLOC_CAP_DMA);
    esp_lcd_panel_io_handle_t io = NULL;
    bool bus_created = false;
    if (transfer_done == NULL || stripe == NULL) { err = ESP_ERR_NO_MEM; goto failed; }
    const spi_bus_config_t bus = {.mosi_io_num = 19, .miso_io_num = -1,
        .sclk_io_num = 18, .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = WIDTH * STRIPE_HEIGHT * 2};
    err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) goto failed;
    bus_created = true;
    const esp_lcd_panel_io_spi_config_t io_config = {.dc_gpio_num = 16, .cs_gpio_num = 5,
        .pclk_hz = 20000000, .spi_mode = 0, .trans_queue_depth = 1,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8,
        .on_color_trans_done = transfer_completed, .user_ctx = transfer_done};
    err = esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &io);
    if (err != ESP_OK) goto failed;
    const esp_lcd_panel_dev_config_t panel_config = {.reset_gpio_num = 23,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16};
    err = esp_lcd_new_panel_st7789(io, &panel_config, &panel);
    if (err != ESP_OK) goto failed;
    if ((err = esp_lcd_panel_reset(panel)) != ESP_OK ||
        (err = esp_lcd_panel_init(panel)) != ESP_OK ||
        (err = esp_lcd_panel_invert_color(panel, true)) != ESP_OK ||
        (err = esp_lcd_panel_swap_xy(panel, true)) != ESP_OK ||
        (err = esp_lcd_panel_mirror(panel, true, false)) != ESP_OK ||
        (err = esp_lcd_panel_set_gap(panel, 40, 53)) != ESP_OK ||
        (err = esp_lcd_panel_disp_on_off(panel, true)) != ESP_OK) goto failed;
    updates = xQueueCreate(1, sizeof(display_scene_t));
    if (updates == NULL) { err = ESP_ERR_NO_MEM; goto failed; }
    enabled = true;
    display_show(DISPLAY_STARTING, "");
    if (xTaskCreate(display_task, "display", UI_STACK_BYTES, NULL, 1, &ui_task) != pdPASS) {
        enabled = false;
        err = ESP_ERR_NO_MEM;
        goto failed;
    }
    gpio_set_level(4, 1);
    ESP_LOGI("display", "UI task: %u B stack, priority 1; %zu B snapshot; %u B DMA stripe",
             UI_STACK_BYTES, sizeof(display_scene_t), WIDTH * STRIPE_HEIGHT * 2);
    return ESP_OK;
failed:
    if (updates != NULL) { vQueueDelete(updates); updates = NULL; }
    if (panel != NULL) { esp_lcd_panel_del(panel); panel = NULL; }
    if (io != NULL) esp_lcd_panel_io_del(io);
    if (bus_created) spi_bus_free(SPI2_HOST);
    if (transfer_done != NULL) { vSemaphoreDelete(transfer_done); transfer_done = NULL; }
    heap_caps_free(stripe); stripe = NULL;
    return err;
#endif
}
