#include "display.h"

#include <string.h>
#include <stdio.h>
#include "display_font.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

enum { WIDTH = 240, HEIGHT = 135, STRIPE_HEIGHT = 8 };
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint16_t *stripe;
static bool enabled;

#if CONFIG_TTGO_LCD_ENABLED
static bool transfer_completed(esp_lcd_panel_io_handle_t io,
                               esp_lcd_panel_io_event_data_t *event, void *context)
{
    (void)io; (void)event;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)context, &woken);
    return woken == pdTRUE;
}
#endif

static char next_character(const char **text)
{
    const unsigned char *p = (const unsigned char *)*text;
    unsigned value = *p++;
    if (value >= 0xc2 && value <= 0xdf && *p >= 0x80 && *p <= 0xbf) {
        value = ((value & 31) << 6) | (*p++ & 63);
    } else if (value >= 0x80) {
        while (*p >= 0x80 && *p <= 0xbf) ++p;
        value = '?';
    }
    *text = (const char *)p;
    switch (value) {
    case 0x104: case 0x105: return 'A';
    case 0x106: case 0x107: return 'C';
    case 0x118: case 0x119: return 'E';
    case 0x141: case 0x142: return 'L';
    case 0x143: case 0x144: return 'N';
    case 0xd3: case 0xf3: return 'O';
    case 0x15a: case 0x15b: return 'S';
    case 0x179: case 0x17a: case 0x17b: case 0x17c: return 'Z';
    default:
        if (value >= 'a' && value <= 'z') value -= 'a' - 'A';
        return value < 128 ? (char)value : '?';
    }
}

static uint8_t glyph_column(char character, int column)
{
    if (character >= 'A' && character <= 'Z') return letter_glyphs[character - 'A'][column];
    if (character >= '0' && character <= '9') return digit_glyphs[character - '0'][column];
    if (character == ' ') return 0;
    if (character == '-') return 0x08;
    if (character == '_') return 0x40;
    if (character == '.') return column == 2 ? 0x40 : 0;
    static const uint8_t question[] = {2,1,0x51,9,6};
    return question[column];
}

static void draw_text(int stripe_y, int start_y, const char *text, uint16_t color, bool wrap)
{
    int x = 12, y = start_y;
    while (*text && y < HEIGHT - 8) {
        const char character = next_character(&text);
        if (wrap && x + 10 >= WIDTH - 12) { x = 12; y += 18; }
        if (y + 14 > HEIGHT - 4) break;
        if (x + 10 >= WIDTH) break;
        for (int column = 0; column < 5; ++column) {
            const uint8_t bits = glyph_column(character, column);
            for (int row = 0; row < 7; ++row) {
                if (!(bits & (1u << row))) continue;
                for (int dy = 0; dy < 2; ++dy) {
                    const int py = y + row * 2 + dy;
                    if (py < stripe_y || py >= stripe_y + STRIPE_HEIGHT || py >= HEIGHT) continue;
                    stripe[(py - stripe_y) * WIDTH + x + column * 2] = color;
                    stripe[(py - stripe_y) * WIDTH + x + column * 2 + 1] = color;
                }
            }
        }
        x += 12;
    }
}

static void render(display_state_t state, const char *detail, const char *footer)
{
    if (!enabled) return;
    static const char *labels[] = {"STARTING", "READY", "PREPARING", "RECORDING",
        "FINALIZING", "SENDING", "AUTHENTICATED", "NOT RECOGNIZED", "SAVED", "ERROR"};
    if ((unsigned)state >= sizeof(labels) / sizeof(*labels)) return;
    uint16_t accent = state == DISPLAY_ACCEPTED ? 0x07e0 :
                      state == DISPLAY_ERROR ? 0xf800 : state == DISPLAY_REJECTED ? 0xffe0 : 0x07ff;
    accent = (uint16_t)((accent >> 8) | (accent << 8));
    char preview[55]; /* Results reserve the third detail line for SCORE. */
    const size_t limit = footer != NULL ? 36 : 54;
    size_t count = 0;
    if (detail == NULL) detail = "";
    while (*detail && count < limit) preview[count++] = next_character(&detail);
    preview[count] = '\0';
    if (*detail) memcpy(preview + limit - 3, "...", 3);
    for (int y = 0; y < HEIGHT; y += STRIPE_HEIGHT) {
        for (int i = 0; i < WIDTH * STRIPE_HEIGHT; ++i) stripe[i] = 0;
        if (y == 0) for (int i = 0; i < WIDTH * 3; ++i) stripe[i] = accent;
        draw_text(y, 14, "TTGO SPEAKER", 0xffff, false);
        draw_text(y, 44, labels[state], accent, false);
        draw_text(y, 76, preview, 0xffff, true);
        if (footer != NULL) draw_text(y, 116, footer, 0xffff, false);
        const int end = y + STRIPE_HEIGHT < HEIGHT ? y + STRIPE_HEIGHT : HEIGHT;
        esp_err_t err = esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH, end, stripe);
        if (err != ESP_OK || xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
            enabled = false; /* Retain DMA storage if an outstanding transfer timed out. */
            ESP_LOGE("display", "LCD transfer failed; recording can continue");
            return;
        }
    }
}

void display_show(display_state_t state, const char *detail)
{
    render(state, detail, NULL);
}

void display_show_result(display_state_t state, const char *detail, bool has_score, double score)
{
    char footer[24];
    if (has_score) snprintf(footer, sizeof(footer), "SCORE %.4f", score);
    else snprintf(footer, sizeof(footer), "SCORE --");
    render(state, detail, footer);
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
    enabled = true;
    display_show(DISPLAY_STARTING, "");
    gpio_set_level(4, enabled ? 1 : 0);
    return enabled ? ESP_OK : ESP_FAIL;
failed:
    if (panel != NULL) { esp_lcd_panel_del(panel); panel = NULL; }
    if (io != NULL) esp_lcd_panel_io_del(io);
    if (bus_created) spi_bus_free(SPI2_HOST);
    if (transfer_done != NULL) { vSemaphoreDelete(transfer_done); transfer_done = NULL; }
    heap_caps_free(stripe); stripe = NULL;
    return err;
#endif
}
