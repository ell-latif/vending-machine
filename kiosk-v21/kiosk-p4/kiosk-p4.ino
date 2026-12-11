#include <Arduino.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <esp_psram.h>
#include <driver/i2c.h>
#include <driver/gpio.h>

#include "src/lcd/jd9365_lcd.h"
#include "src/touch/gsl3680_touch.h"
#include "ui.h"
#include "mesin_link.h"
#include "config.h"
#include "src/app/insaf_services.h"
#include "src/advertising/ins_ad_board.h"
#include "net_wifi.h"

extern "C" bool testSPIRAM(void) {
    return true;
}

/* Inti Arduino memakai 8192 byte. Membangun layar QRIS melampaui batas itu
   (stack protection fault di loopTask). Fungsi ini weak di main.cpp. */
size_t getArduinoLoopTaskStackSize(void) {
    return 32768;
}

static jd9365_lcd lcd(27);
static gsl3680_touch touch(7, 8, 22, 21);
static bool g_touch_ok = false;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    lcd.lcd_draw_bitmap(area->x1, area->y1, area->x2 + 1, area->y2 + 1, px);
    lv_display_flush_ready(disp);
}

static void touch_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    uint16_t x = 0;
    uint16_t y = 0;
    static bool was_pressed = false;
    static uint16_t last_x = 0;
    static uint16_t last_y = 0;
    static uint32_t last_xy_ms = 0;

    if (!g_touch_ok) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    if (touch.getTouch(&x, &y)) {
        ins_auth_touch();
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = (int16_t)x;
        data->point.y = (int16_t)y;
        last_x = x;
        last_y = y;
        uint32_t now = millis();
        if (!was_pressed || (now - last_xy_ms) >= 100) {
            Serial0.printf("TOUCH xy=%u,%u\n", (unsigned)x, (unsigned)y);
            last_xy_ms = now;
        }
        was_pressed = true;
    } else {
        if (was_pressed) {
            Serial0.printf("TOUCH up @%u,%u\n", (unsigned)last_x, (unsigned)last_y);
            /* Fallback navigasi jika event LVGL tidak sampai ke tombol */
            ui_on_touch_tap((int16_t)last_x, (int16_t)last_y);
        }
        was_pressed = false;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static uint32_t tick_cb(void)
{
    return millis();
}

static bool i2c_probe(uint8_t addr)
{
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(I2C_NUM_0, cmd, pdMS_TO_TICKS(50));
    i2c_cmd_link_delete(cmd);
    return err == ESP_OK;
}

static void scan_i2c(const char *tag)
{
    Serial0.printf("I2C scan %s (SDA7 SCL8):\n", tag);
    int found = 0;
    for (uint8_t addr = 1; addr < 127; addr++) {
        if (i2c_probe(addr)) {
            Serial0.printf("  ketemu 0x%02X\n", addr);
            found++;
        }
    }
    if (!found) {
        Serial0.println("  (tidak ada perangkat)");
    }
}

/* Wake GSL3680: INT=0 memilih alamat 0x40, RST aktif-low. */
static void touch_wake_addr_0x40(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << 21) | (1ULL << 22),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    gpio_set_level((gpio_num_t)22, 0); // RST
    gpio_set_level((gpio_num_t)21, 0); // INT → addr 0x40
    delay(50);
    gpio_set_level((gpio_num_t)22, 1);
    delay(150);
}

static bool ensure_i2c_bus(void)
{
    i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = (gpio_num_t)7,
        .scl_io_num = (gpio_num_t)8,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
    };
    i2c_conf.master.clk_speed = 400000;
    if (i2c_param_config(I2C_NUM_0, &i2c_conf) != ESP_OK) {
        return false;
    }
    esp_err_t inst = i2c_driver_install(I2C_NUM_0, i2c_conf.mode, 0, 0, 0);
    return (inst == ESP_OK || inst == ESP_ERR_INVALID_STATE);
}

static const char *reset_reason_name(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXT";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_SDIO: return "SDIO";
    case ESP_RST_USB: return "USB";
    case ESP_RST_JTAG: return "JTAG";
    default: return "LAIN";
    }
}

void setup()
{
    Serial0.begin(115200);
    Serial.begin(115200);
    delay(200);
    Serial0.printf("reset reason=%d (%s)\n", (int)esp_reset_reason(), reset_reason_name(esp_reset_reason()));
    Serial0.printf("loop stack=%u\n", (unsigned)getArduinoLoopTaskStackSize());
    Serial0.printf("psram %u byte, bebas %u\n",
                   (unsigned)esp_psram_get_size(),
                   (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
#if LCD_PANEL_V2
    Serial0.println("panel V2 dpi 80MHz vsync 4/10/30 (SKU 10153002-v2 / batch 2633)");
#else
    Serial0.println("panel V1 dpi 60MHz vsync 4/8/20");
#endif

    // Backlight OFF dulu (GPIO23) — hemat arus sebelum touch FW
    pinMode(23, OUTPUT);
    digitalWrite(23, LOW);

    // 1) Touch dulu (sebelum MIPI/LCD) — bus + wake + probe
    if (!ensure_i2c_bus()) {
        Serial0.println("I2C bus gagal");
    }
    touch_wake_addr_0x40();
    scan_i2c("sebelum lcd");
    if (!i2c_probe(0x40)) {
        Serial0.println("0x40 belum muncul — coba INT=1 (alamat alternatif)");
        gpio_set_level((gpio_num_t)22, 0);
        gpio_set_level((gpio_num_t)21, 1);
        delay(50);
        gpio_set_level((gpio_num_t)22, 1);
        delay(150);
        scan_i2c("INT=1");
        // kembalikan ke 0x40
        touch_wake_addr_0x40();
    }

    g_touch_ok = touch.begin();
    Serial0.println(g_touch_ok ? "sentuh siap" : "sentuh gagal, ui tetap jalan");
    /* Jangan set_rotation(0) — itu menghapus mirror_y yang dibutuhkan panel. */
    scan_i2c("setelah touch");

    // 2) LCD (backlight tetap mati di begin)
    lcd.begin();
    lcd.example_bsp_set_lcd_backlight(0);
    Serial0.println("lcd begin ok (backlight off)");

    lv_init();
    lv_tick_set_cb(tick_cb);

    lv_display_t *disp = lv_display_create(800, 1280);
    lv_display_set_default(disp);
    lv_display_set_flush_cb(disp, flush_cb);
    /* Sebaris penuh 800x1280 membuat setiap menu menyalin 2 MB.
     * Mode partial hanya menggambar area yang berubah. */
    const uint32_t lines = 80;
    const uint32_t bytes = 800 * lines * 2;
    void *b1 = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void *b2 = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b1 || !b2) {
        Serial0.println("buffer layar gagal");
        return;
    }
    lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_cb);
    lv_indev_set_display(indev, disp); /* wajib di LVGL9 agar hit-test tombol jalan */
    lv_indev_set_long_press_time(indev, 2000); /* pojok kiri atas idle → menu staff */

    if (ins_services_begin()) {
        Serial0.printf("NVS Insaf siap | PIN petugas: %s | transaksi tersimpan: %u\n",
                       ins_auth_is_configured() ? "sudah diatur" : "belum diatur",
                       (unsigned)ins_tx_count());
        ins_tx_recover_on_boot();
        uint8_t journal_ok = 0, journal_bad = 0;
        bool journal_healthy = ins_tx_journal_health(&journal_ok, &journal_bad);
        Serial0.printf("Journal transaksi: valid=%u rusak/tidak terbaca=%u | %s\n",
                       (unsigned)journal_ok, (unsigned)journal_bad,
                       journal_healthy ? "OK" : "PERIKSA - jangan anggap ledger lengkap");
        Serial0.println("Pemulihan transaksi boot selesai; transaksi in-flight tidak dijalankan ulang");
    } else {
        Serial0.println("NVS Insaf gagal dibuka — fitur penyimpanan nonaktif");
    }

    if (!ins_ad_board_begin()) {
        Serial0.println("pondasi iklan belum siap, menu tetap jalan");
    }

    mesin_begin();
    net_begin();
    ui_init();
    lv_refr_now(disp);

    lcd.example_bsp_set_lcd_backlight(1);
    Serial0.printf("ui siap — UART C3 TX%d RX%d @%d\n", PIN_C3_TX, PIN_C3_RX, C3_BAUD);
    if (!g_touch_ok) {
        Serial0.println("HINT: SKU V2 tetap GSL3680@0x40 — chip belum di bus");
        Serial0.println("HINT: cabut USB 10 dtk + adaptor 5V/2A; cek FPC touch");
        Serial0.println("HINT: setiap 2 dtk akan hunt alamat touch (tekan layar saat itu)");
    }
}

void loop()
{
    mesin_poll();
    net_poll();
    static uint32_t last_status = 0;
    static uint32_t last_touch_hunt = 0;
    if (millis() - last_status > 1000) {
        last_status = millis();
        mesin_request_status();
    }

    /* Saat touch offline: hunt alamat touch umum (kalau chip beda / bangun belakangan). */
    if (!g_touch_ok && (millis() - last_touch_hunt) > 2000) {
        last_touch_hunt = millis();
        static const uint8_t candidates[] = {
            0x14, 0x15, 0x1A, 0x28, 0x38, 0x40, 0x41, 0x48, 0x5D, 0x55, 0x70
        };
        int n = 0;
        Serial0.printf("TOUCH hunt INT=%d |", (int)digitalRead(21));
        for (uint8_t a : candidates) {
            if (i2c_probe(a)) {
                Serial0.printf(" 0x%02X", a);
                n++;
            }
        }
        if (!n) {
            Serial0.print(" (kosong — tekan layar sekarang)");
        }
        Serial0.println();
    }

    uint32_t wait = lv_timer_handler();
    if (wait > 16) {
        wait = 16;
    }
    delay(wait);
}
