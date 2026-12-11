#include <Arduino.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <esp_psram.h>

extern "C" esp_err_t esp_psram_extram_add_to_heap_allocator(void);

#include "src/lcd/jd9365_lcd.h"
#include "src/touch/gsl3680_touch.h"
#include "ui.h"
#include "mesin_link.h"
#include "config.h"

extern "C" bool testSPIRAM(void) {
    return true;
}

static jd9365_lcd lcd(27);
static gsl3680_touch touch(7, 8, 22, 21);

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    lcd.lcd_draw_bitmap(area->x1, area->y1, area->x2 + 1, area->y2 + 1, px);
    lv_display_flush_ready(disp);
}

static void touch_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    uint16_t x = 0;
    uint16_t y = 0;
    if (touch.getTouch(&x, &y)) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = x;
        data->point.y = y;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static uint32_t tick_cb(void)
{
    return millis();
}

void setup()
{
    Serial0.begin(115200);
    Serial.begin(115200);
    delay(200);
    esp_err_t psram_err = esp_psram_init();
    if (psram_err == ESP_OK || esp_psram_get_size() > 0) {
        esp_psram_extram_add_to_heap_allocator();
    }
    Serial0.printf("psram init %s (%d), %u byte, bebas %u\n",
                   esp_err_to_name(psram_err),
                   (int)psram_err,
                   (unsigned)esp_psram_get_size(),
                   (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    lcd.begin();
    bool touch_ok = touch.begin();
    Serial0.println(touch_ok ? "sentuh siap" : "sentuh gagal, ui tetap jalan");

    lv_init();
    lv_tick_set_cb(tick_cb);

    lv_display_t *disp = lv_display_create(800, 1280);
    lv_display_set_flush_cb(disp, flush_cb);
    const uint32_t bytes = 800 * 1280 * 2;
    void *b1 = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void *b2 = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b1 || !b2) {
        Serial0.println("buffer layar gagal");
        return;
    }
    lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_FULL);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_cb);
    lv_indev_set_long_press_time(indev, 3000);

    mesin_begin();
    ui_init();
    lv_refr_now(disp);
    lcd.example_bsp_set_lcd_backlight(1);
    Serial0.printf("ui siap — UART C3 TX%d RX%d @%d\n", PIN_C3_TX, PIN_C3_RX, C3_BAUD);
}

void loop()
{
    mesin_poll();
    static uint32_t last_status = 0;
    if (millis() - last_status > 1000) {
        last_status = millis();
        mesin_request_status();
    }
    uint32_t wait = lv_timer_handler();
    if (wait > 16) {
        wait = 16;
    }
    delay(wait);
}
