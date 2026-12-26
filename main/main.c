// JVC service remote for the M5Stack Cardputer (original and ADV).
// Type the two bytes from the service manual, press Enter to send.
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "font8x8_basic.h"
#include "jvc.h"

#define PIN_IR 44

// ---- infrared ---------------------------------------------------------------

static rmt_channel_handle_t ir;
static rmt_encoder_handle_t ir_copy;

static void ir_init(void)
{
    rmt_tx_channel_config_t channel = {
        .gpio_num = PIN_IR,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000,       // 1 tick = 1 us
        .mem_block_symbols = 96,
        .trans_queue_depth = 1,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&channel, &ir));
    rmt_carrier_config_t carrier = {.frequency_hz = JVC_CARRIER_HZ, .duty_cycle = 0.33f};
    ESP_ERROR_CHECK(rmt_apply_carrier(ir, &carrier));
    rmt_copy_encoder_config_t copy = {};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&copy, &ir_copy));
    ESP_ERROR_CHECK(rmt_enable(ir));
}

static void ir_send(uint8_t address, uint8_t command)
{
    static rmt_symbol_word_t symbols[JVC_MAX_SYMBOLS];
    size_t n = jvc_build(address, command, (uint32_t *)symbols);
    rmt_transmit_config_t once = {.loop_count = 0};
    ESP_ERROR_CHECK(rmt_transmit(ir, ir_copy, symbols, n * sizeof symbols[0], &once));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(ir, 1000));
}

// ---- screen -----------------------------------------------------------------

#define W 240
#define H 135
#define RGB(r, g, b) __builtin_bswap16(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3)
#define BLACK 0
#define WHITE RGB(255, 255, 255)
#define GREY RGB(150, 150, 150)
#define YELLOW RGB(255, 210, 60)
#define GREEN RGB(90, 220, 120)
#define RED RGB(255, 90, 70)

static esp_lcd_panel_handle_t lcd;
static DMA_ATTR uint16_t fb[W * H];

static void lcd_init(void)
{
    spi_bus_config_t bus = {
        .sclk_io_num = 36, .mosi_io_num = 35, .miso_io_num = -1,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = sizeof fb,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_io_spi_config_t spi = {
        .cs_gpio_num = 37, .dc_gpio_num = 34, .pclk_hz = 40000000,
        .trans_queue_depth = 4, .lcd_cmd_bits = 8, .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI3_HOST, &spi, &io));
    esp_lcd_panel_dev_config_t dev = {
        .reset_gpio_num = 33, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &dev, &lcd));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(lcd));
    ESP_ERROR_CHECK(esp_lcd_panel_init(lcd));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(lcd, true));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(lcd, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(lcd, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(lcd, 40, 53));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(lcd, true));
}

static void fill(int x, int y, int w, int h, uint16_t color)
{
    for (int j = y; j < y + h && j < H; j++)
        for (int i = x; i < x + w && i < W; i++)
            fb[j * W + i] = color;
}

static void text(int x, int y, int size, uint16_t color, const char *s)
{
    for (; *s; s++, x += 8 * size)
        for (int j = 0; j < 8; j++)
            for (int i = 0; i < 8; i++)
                if (font8x8_basic[*s & 127][j] >> i & 1)
                    fill(x + i * size, y + j * size, size, size, color);
}

// ---- keyboard ---------------------------------------------------------------
// 4 rows of 14 keys. The original scans them through a 74HC138; the ADV has a
// TCA8418 keyboard chip on I2C. Pins and key order are from M5Stack's library.

static const char keymap[4][15] = {
    "`1234567890-=\b",
    "\tqwertyuiop[]\\",
    "\1\1asdfghjkl;'\n",
    "\1\1\1zxcvbnm,./ ",
};
static const int key_out[3] = {8, 9, 11};
static const int key_in[7] = {13, 15, 3, 4, 5, 6, 7};
static i2c_master_dev_handle_t tca;     // NULL on the original

static void tca_write(uint8_t reg, uint8_t value)
{
    uint8_t data[2] = {reg, value};
    i2c_master_transmit(tca, data, 2, 50);
}

static uint8_t tca_read(uint8_t reg)
{
    uint8_t value = 0;
    if (i2c_master_transmit_receive(tca, &reg, 1, &value, 1, 50) != ESP_OK)
        return 0;
    return value;
}

static void keys_init(void)
{
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_1, .sda_io_num = 8, .scl_io_num = 9,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&config, &bus));
    if (i2c_master_probe(bus, 0x34, 50) == ESP_OK) {
        i2c_device_config_t dev = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x34, .scl_speed_hz = 400000,
        };
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &dev, &tca));
        tca_write(0x1D, 0x7F);          // 7 rows
        tca_write(0x1E, 0xFF);          // 8 columns
        tca_write(0x1F, 0x00);
        for (int i = 0; i < 10; i++)
            tca_read(0x04);             // forget old key events
        return;
    }
    ESP_ERROR_CHECK(i2c_del_master_bus(bus));
    for (int i = 0; i < 3; i++) {
        gpio_reset_pin(key_out[i]);
        gpio_set_direction(key_out[i], GPIO_MODE_OUTPUT);
    }
    for (int i = 0; i < 7; i++) {
        gpio_reset_pin(key_in[i]);
        gpio_set_direction(key_in[i], GPIO_MODE_INPUT);
        gpio_set_pull_mode(key_in[i], GPIO_PULLUP_ONLY);
    }
}

// Returns a newly pressed key, or 0. Call every 10 ms.
static char key_get(void)
{
    if (tca) {
        if (!(tca_read(0x03) & 0x0F))
            return 0;
        uint8_t event = tca_read(0x04);
        int code = (event & 0x7F) - 1, row = code / 10, col = code % 10;
        if (!(event & 0x80) || code < 0 || row > 6 || col > 7)
            return 0;
        return keymap[col % 4][row * 2 + (col > 3)];
    }
    static uint64_t before, held;
    uint64_t now = 0;
    for (int i = 0; i < 8; i++) {
        for (int b = 0; b < 3; b++)
            gpio_set_level(key_out[b], i >> b & 1);
        esp_rom_delay_us(10);
        for (int j = 0; j < 7; j++)
            if (!gpio_get_level(key_in[j]))
                now |= 1ULL << ((3 - i % 4) * 14 + j * 2 + (i < 4));
    }
    uint64_t steady = now & before, fresh = steady & ~held;
    held = steady | (held & now);
    before = now;
    if (!fresh)
        return 0;
    int k = __builtin_ctzll(fresh);
    return keymap[k / 14][k % 14];
}

// ---- the remote -------------------------------------------------------------

static uint8_t code[2] = {0x43, 0x59};  // address, command
static int cursor = 2;                  // which of the four hex digits
static struct { uint8_t a, c; int count; } sent[4];

// Codes named in the HR-J670MS service manual. They may differ on other models.
// safe: only shows or plays something; the others change or clear stored values.
static const struct { uint8_t command; bool safe; const char *name; } known[] = {
    {0x59, true, "error display"},
    {0x08, true, "slow forward"},
    {0xD0, true, "slow reverse"},
    {0x36, false, "CLEARS FAULTS!"},
    {0x50, false, "SETS TRACKING!"},
    {0x58, false, "AUTO PICTURE!"},
    {0x5A, false, "SWITCH POINT!"},
    {0x71, false, "SLOW TRACKING!"},
    {0x72, false, "SLOW TRACKING!"},
};

static const char *describe(bool *safe)
{
    for (int i = 0; i < sizeof known / sizeof known[0]; i++)
        // 43 is a recorder set to remote code A, 53 to code B
        if ((code[0] == 0x43 || code[0] == 0x53) && code[1] == known[i].command) {
            *safe = known[i].safe;
            return known[i].name;
        }
    return NULL;
}

static void draw(bool sending)
{
    char s[24];
    fill(0, 0, W, H, BLACK);
    text(4, 4, 2, sending ? RED : GREY, sending ? "SENDING..." : "JVC SERVICE");
    snprintf(s, sizeof s, "%02X-%02X", code[0], code[1]);
    text(4, 28, 4, YELLOW, s);
    fill(4 + (cursor + (cursor > 1)) * 32, 62, 28, 3, WHITE);
    bool safe = false;
    const char *name = describe(&safe);
    if (name)
        text(4, 70, 2, safe ? WHITE : RED, name);
    for (int i = 0; i < 4 && sent[i].count; i++) {
        snprintf(s, sizeof s, "%02X-%02Xx%d", sent[i].a, sent[i].c,
                 sent[i].count > 9 ? 9 : sent[i].count);
        int x = 4 + i % 2 * 120, y = 87 + i / 2 * 16;
        text(x, y, 2, GREEN, s);
        if (sent[i].count > 9)
            text(x + 112, y + 4, 1, GREEN, "+");
    }
    text(4, 121, 1, GREY, "ENTER send   , / other digit");
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(lcd, 0, 0, W, H, fb));
}

static void send(void)
{
    draw(true);
    ir_send(code[0], code[1]);
    if (sent[0].count && sent[0].a == code[0] && sent[0].c == code[1]) {
        sent[0].count++;
    } else {
        memmove(&sent[1], &sent[0], 3 * sizeof sent[0]);
        sent[0].a = code[0];
        sent[0].c = code[1];
        sent[0].count = 1;
    }
}

void app_main(void)
{
    ir_init();
    lcd_init();
    draw(false);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_reset_pin(38);
    gpio_set_direction(38, GPIO_MODE_OUTPUT);
    gpio_set_level(38, 1);              // backlight on
    keys_init();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10));
        char k = key_get();
        if (!k)
            continue;
        if (isxdigit((unsigned char)k)) {
            int v = isdigit((unsigned char)k) ? k - '0' : k - 'a' + 10;
            int shift = cursor % 2 ? 0 : 4;
            code[cursor / 2] = (code[cursor / 2] & ~(15 << shift)) | v << shift;
            cursor = cursor == 3 ? 2 : cursor + 1;      // stay on the command byte
        } else if (k == ',' || k == '\b') {
            cursor = (cursor + 3) % 4;
        } else if (k == '/') {
            cursor = (cursor + 1) % 4;
        } else if (k == '\n') {
            send();
        } else {
            continue;
        }
        draw(false);
    }
}
