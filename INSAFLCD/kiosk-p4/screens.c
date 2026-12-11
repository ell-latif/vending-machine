#include "ui.h"
#include "mesin_link.h"
#include "config.h"
#include "qris.h"
#include "settings.h"
#include "net_wifi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <esp_log.h>

static const char *TAG_UI = "ui";

static const char *emails[] = {"rina@insaf.id", "budi@insaf.id", "sari@insaf.id"};
static const char *names[] = {"Rina", "Budi", "Sari"};

static void on_chip(lv_event_t *e);
static lv_obj_t *field(lv_obj_t *parent, const char *text);
static void show_login(void);
static void show_idle(void);
static void show_pick(void);
static void show_qris(void);
static void show_offline(void);
static void show_rinse_ready(void);
static void show_rinse_run(void);
static void show_place(void);
static void show_fill(void);
static void show_done(void);
static void show_staff(void);
static void show_down(void);
static void show_pin(void);
static void show_set_prices(void);
static void show_set_rate(void);
static void show_set_tank(void);
static void show_set_pin(void);
static void show_set_wifi(void);

static void (*const builders[])(void) = {
    show_login, show_idle, show_pick, show_qris, show_offline, show_rinse_ready,
    show_rinse_run, show_place, show_fill, show_done, show_staff, show_down,
    show_pin, show_set_prices, show_set_rate, show_set_tank, show_set_pin,
    show_set_wifi,
};

static void format_vol(char *dst, size_t n, int ml)
{
    if (ml >= 1000 && (ml % 1000) == 0) {
        snprintf(dst, n, "%d L", ml / 1000);
    } else if (ml >= 1000) {
        snprintf(dst, n, "%d,%d L", ml / 1000, (ml % 1000) / 100);
    } else {
        snprintf(dst, n, "%d ml", ml);
    }
}

static ui_screen_t g_screen = SCR_LOGIN;

void ui_show(ui_screen_t id)
{
    if (id < 0 || id >= SCR_COUNT) {
        return;
    }
    ui_stop_timer();
    lv_obj_clean(lv_layer_top());
    lv_obj_t *prev = ui_take_live();
    g_screen = id;
    builders[id]();
    if (prev && prev != ui_current()) {
        lv_obj_delete(prev);
    }
    ESP_LOGI(TAG_UI, "screen -> %d", (int)id);
}

ui_screen_t ui_screen(void)
{
    return g_screen;
}

static uint32_t g_nav_guard_ms;

static void go(ui_screen_t id)
{
    ui_show(id);
}

static int nav_try(ui_screen_t id)
{
    uint32_t now = lv_tick_get();
    if (g_nav_guard_ms && (now - g_nav_guard_ms) < 400) {
        return 0;
    }
    g_nav_guard_ms = now;
    ESP_LOGI(TAG_UI, "nav -> screen %d", (int)id);
    go(id);
    return 1;
}

static void on_nav_beli(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    nav_try(SCR_IDLE);
}

static void on_nav_menu(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    /* Sudah di staff/pin → biarkan; dari pelanggan minta PIN */
    if (g_screen == SCR_STAFF || g_screen == SCR_SET_PRICES || g_screen == SCR_SET_RATE ||
        g_screen == SCR_SET_TANK || g_screen == SCR_SET_PIN || g_screen == SCR_SET_WIFI) {
        return;
    }
    nav_try(SCR_PIN);
}

void ui_on_touch_tap(int16_t x, int16_t y)
{
    ESP_LOGI(TAG_UI, "tap at %d,%d screen=%d", (int)x, (int)y, (int)g_screen);
    int h = lv_display_get_vertical_resolution(NULL);
    int w = lv_display_get_horizontal_resolution(NULL);
    if (w <= 0) {
        w = 800;
    }
    if (h <= 0) {
        h = 1280;
    }

    /* Header: Beli (kanan-tengah) / Menu (pojok kanan) — sama di browser */
    if (y <= 130) {
        if (x >= (w * 7) / 10) {
            if (g_screen == SCR_IDLE || g_screen == SCR_PICK || g_screen == SCR_QRIS ||
                g_screen == SCR_OFFLINE || g_screen == SCR_LOGIN || g_screen == SCR_DONE) {
                ESP_LOGI(TAG_UI, "tap Menu -> PIN");
                nav_try(SCR_PIN);
                return;
            }
            if (g_screen == SCR_PIN) {
                return;
            }
        } else if (x >= (w * 5) / 10) {
            if (g_screen == SCR_PIN || g_screen == SCR_STAFF || g_screen == SCR_SET_PRICES ||
                g_screen == SCR_SET_RATE || g_screen == SCR_SET_TANK || g_screen == SCR_SET_PIN ||
                g_screen == SCR_SET_WIFI || g_screen == SCR_DOWN) {
                ESP_LOGI(TAG_UI, "tap Beli -> IDLE");
                nav_try(SCR_IDLE);
                return;
            }
        }
    }

    /* Kembali / Batal di kiri atas (bar langkah) */
    if (x <= (w * 45) / 100 && y <= 160) {
        if (g_screen == SCR_PICK) {
            ESP_LOGI(TAG_UI, "tap Kembali -> IDLE");
            kiosk.ask_cash = 0;
            nav_try(SCR_IDLE);
            return;
        }
        if (g_screen == SCR_QRIS || g_screen == SCR_OFFLINE) {
            ESP_LOGI(TAG_UI, "tap Kembali -> PICK");
            kiosk.ask_cash = 0;
            nav_try(SCR_PICK);
            return;
        }
        if (g_screen == SCR_RINSE_READY || g_screen == SCR_PLACE) {
            nav_try(SCR_PICK);
            return;
        }
    }

    /* Login: pilih chip petugas (tengah) vs tombol Masuk (bawah) — jangan campur */
    if (g_screen == SCR_LOGIN) {
        if (y >= 300 && y <= 520 && x >= 40 && x <= w - 40) {
            int idx = 0;
            if (x > (w * 2) / 3) {
                idx = 2;
            } else if (x > w / 3) {
                idx = 1;
            }
            snprintf(kiosk.email, sizeof kiosk.email, "%s", emails[idx]);
            snprintf(kiosk.who, sizeof kiosk.who, "%s", names[idx]);
            ESP_LOGI(TAG_UI, "login tap pilih petugas %s", kiosk.who);
            go(SCR_LOGIN);
            return;
        }
        /* Tombol Masuk di bawah form */
        if (y >= 720 && y <= 980 && x >= 40 && x <= w - 40) {
            ESP_LOGI(TAG_UI, "login tap Masuk sebagai %s", kiosk.who);
            nav_try(SCR_IDLE);
            return;
        }
        return;
    }

    /* Bawah: Batal / Ke pelanggan / Simpan */
    if (y >= h - 200) {
        if (g_screen == SCR_PIN) {
            nav_try(SCR_IDLE);
            return;
        }
        if (g_screen == SCR_STAFF) {
            if (x < w / 2) {
                nav_try(SCR_LOGIN);
            } else {
                nav_try(SCR_IDLE);
            }
            return;
        }
        if (g_screen == SCR_SET_PRICES || g_screen == SCR_SET_RATE ||
            g_screen == SCR_SET_TANK || g_screen == SCR_SET_PIN || g_screen == SCR_SET_WIFI) {
            if (x < w / 2) {
                nav_try(SCR_STAFF);
                return;
            }
            /* kanan = Simpan — biarkan LVGL; kalau miss, Batal lebih aman */
        }
        if (g_screen == SCR_QRIS || g_screen == SCR_OFFLINE) {
            nav_try(SCR_PICK);
            return;
        }
        if (g_screen == SCR_DONE) {
            nav_try(SCR_IDLE);
            return;
        }
    }

    /* Idle: tap isi (kecuali area Menu kanan atas) */
    if (g_screen == SCR_IDLE && y > 140) {
        ESP_LOGI(TAG_UI, "idle tap fallback -> PICK");
        nav_try(SCR_PICK);
    }
}

/* forward: state Wi-Fi UI (didefinisikan di blok Wi-Fi) */
static int g_wifi_need_pass;
static int g_wifi_autoscan_done;
static int g_wifi_fail_shown;

static void on_go(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    ui_screen_t id = (ui_screen_t)(intptr_t)lv_event_get_user_data(e);
    if (id == SCR_SET_WIFI) {
        g_wifi_need_pass = 0;
        g_wifi_autoscan_done = 0;
        g_wifi_fail_shown = 0;
    }
    ESP_LOGI(TAG_UI, "click(%d) -> screen %d", (int)code, (int)id);
    nav_try(id);
}

static uint32_t target_ml(void)
{
    settings_t *s = settings_get();
    if (kiosk.pkg >= 0 && kiosk.pkg < s->product_count) {
        return (uint32_t)s->products[kiosk.pkg].ml;
    }
    return (uint32_t)kiosk.target_tenths * 100UL;
}

static int ml_to_tenths(uint32_t ml)
{
    return (int)(ml / 100UL);
}

static void make_order_id(void)
{
    static uint32_t seq;
    seq++;
    snprintf(kiosk.order, sizeof kiosk.order, "P4-%lu-%lu",
             (unsigned long)seq, (unsigned long)(lv_tick_get() & 0xffffu));
}

static void choose_pkg(int index)
{
    settings_t *s = settings_get();
    if (index < 0 || index >= s->product_count) {
        return;
    }
    kiosk.pkg = index;
    kiosk.price = s->products[index].price;
    kiosk.target_tenths = ml_to_tenths((uint32_t)s->products[index].ml);
    if (kiosk.target_tenths < 1) {
        kiosk.target_tenths = 1;
    }
    kiosk.filled_tenths = 0;
    kiosk.paid_cash = 0;
    kiosk.ask_cash = 0;
    kiosk.qr_sec = 7 * 60;
    kiosk.mesin_err[0] = '\0';
    make_order_id();
    kiosk.offline = s->offline;
    go(kiosk.offline ? SCR_OFFLINE : SCR_QRIS);
}

static void choose_custom_ml(int ml)
{
    settings_t *s = settings_get();
    if (ml < s->rate_ml) {
        ml = s->rate_ml;
    }
    if (ml > 20000) {
        ml = 20000;
    }
    ml = ((ml + s->rate_ml - 1) / s->rate_ml) * s->rate_ml;
    kiosk.pkg = -1;
    kiosk.price = settings_price_for_custom_ml(ml);
    kiosk.target_tenths = ml_to_tenths((uint32_t)ml);
    if (kiosk.target_tenths < 1) {
        kiosk.target_tenths = 1;
    }
    kiosk.filled_tenths = 0;
    kiosk.paid_cash = 0;
    kiosk.ask_cash = 0;
    kiosk.qr_sec = 7 * 60;
    kiosk.mesin_err[0] = '\0';
    make_order_id();
    kiosk.offline = s->offline;
    go(kiosk.offline ? SCR_OFFLINE : SCR_QRIS);
}

static void on_pkg(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        choose_pkg((int)(intptr_t)lv_event_get_user_data(e));
    }
}

static void pkg_line(char *dst, size_t n)
{
    settings_t *s = settings_get();
    if (kiosk.pkg >= 0 && kiosk.pkg < s->product_count) {
        format_vol(dst, n, s->products[kiosk.pkg].ml);
        return;
    }
    format_vol(dst, n, kiosk.target_tenths * 100);
}

static void open_cash(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.ask_cash = 1;
    go(kiosk.offline ? SCR_OFFLINE : SCR_QRIS);
}

static void close_cash(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.ask_cash = 0;
    go(kiosk.offline ? SCR_OFFLINE : SCR_QRIS);
}

static void accept_cash(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.ask_cash = 0;
    kiosk.paid_cash = 1;
    go(SCR_RINSE_READY);
}

static void pay_ok(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.paid_cash = 0;
    go(SCR_RINSE_READY);
}

static void start_rinse(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.rinse_session = 1;
    kiosk.rinse_left = 20;
    kiosk.rinse_gap = 0;
    kiosk.paused = 0;
    go(SCR_RINSE_RUN);
}

static void start_fill(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.filled_tenths = 0;
    kiosk.fill_base_tenths = 0;
    kiosk.paused = 0;
    kiosk.mesin_err[0] = '\0';
    if (!kiosk.order[0]) {
        make_order_id();
    }
#if !DEMO_FILL_LOCAL
    mesin_send_dispense(target_ml(), kiosk.order);
#endif
    go(SCR_FILL);
}

static void toggle_pause(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    ui_screen_t scr = (ui_screen_t)(intptr_t)lv_event_get_user_data(e);
    if (scr == SCR_FILL) {
        if (!kiosk.paused) {
#if !DEMO_FILL_LOCAL
            mesin_send_stop();
#endif
            kiosk.fill_base_tenths = kiosk.filled_tenths;
            kiosk.paused = 1;
        } else {
            uint32_t remain = 0;
            if (kiosk.target_tenths > kiosk.filled_tenths) {
                remain = (uint32_t)(kiosk.target_tenths - kiosk.filled_tenths) * 100UL;
            }
            if (remain == 0) {
                go(SCR_DONE);
                return;
            }
            kiosk.fill_base_tenths = kiosk.filled_tenths;
            make_order_id();
#if !DEMO_FILL_LOCAL
            mesin_send_dispense(remain, kiosk.order);
#endif
            kiosk.paused = 0;
        }
        go(SCR_FILL);
        return;
    }
    kiosk.paused = !kiosk.paused;
    go(scr);
}

static void finish_fill(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
#if !DEMO_FILL_LOCAL
    mesin_send_stop();
#endif
    go(SCR_DONE);
}

static void toggle_offline(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    settings_t *s = settings_get();
    s->offline = !s->offline;
    kiosk.offline = s->offline;
    settings_save();
    go(SCR_STAFF);
}

static lv_obj_t *summary(lv_obj_t *parent, const char *method)
{
    char line[32];
    char money[24];
    pkg_line(line, sizeof line);
    ui_money(money, sizeof money, kiosk.price);
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, COL_CARD, 0);
    lv_obj_set_style_radius(card, ui_u(48), 0);
    lv_obj_set_style_border_color(card, COL_LINE, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(28), 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *col = ui_box(card);
    lv_obj_set_width(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    ui_label(col, line, FONT_LABEL, COL_FAINT);
    ui_label(col, money, FONT_PRICE, COL_INK);
    lv_obj_t *pill = lv_obj_create(card);
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, ui_u(64));
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pill, COL_BLUE_50, 0);
    lv_obj_set_style_border_width(pill, 0, 0);
    lv_obj_set_style_shadow_width(pill, 0, 0);
    lv_obj_set_style_pad_hor(pill, ui_u(20), 0);
    lv_obj_t *pl = ui_label(pill, method, FONT_LABEL, COL_BLUE);
    lv_obj_center(pl);
    return card;
}

static void cash_modal(void)
{
    char money[24];
    char question[64];
    ui_money(money, sizeof money, kiosk.price);
    snprintf(question, sizeof question, "Uang #2563eb %s# sudah diterima?", money);

    lv_obj_t *dim = lv_obj_create(ui_current());
    lv_obj_add_flag(dim, LV_OBJ_FLAG_FLOATING);
    lv_obj_remove_flag(dim, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dim, lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL));
    lv_obj_set_pos(dim, 0, 0);
    lv_obj_set_style_bg_color(dim, COL_NIGHT, 0);
    lv_obj_set_style_bg_opa(dim, LV_OPA_50, 0);
    lv_obj_set_style_border_width(dim, 0, 0);
    lv_obj_set_style_radius(dim, 0, 0);
    lv_obj_set_style_shadow_width(dim, 0, 0);

    lv_obj_t *card = lv_obj_create(dim);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, LV_PCT(88));
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, COL_CARD, 0);
    lv_obj_set_style_radius(card, ui_u(56), 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(40), 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, ui_u(24), 0);

    ui_label(card, "PEMBAYARAN TUNAI", FONT_LABEL, COL_FAINT);
    lv_obj_t *q = ui_label(card, question, FONT_H1, COL_INK);
    lv_label_set_recolor(q, true);
    lv_obj_set_width(q, LV_PCT(100));
    lv_label_set_long_mode(q, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(q, LV_TEXT_ALIGN_CENTER, 0);

    char who[32];
    snprintf(who, sizeof who, "Petugas: %s", kiosk.who);
    ui_label(card, who, FONT_SMALL, COL_MUTED);

    lv_obj_t *row = ui_box(card);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    lv_obj_t *no = ui_btn(row, "Tidak", COL_CARD, COL_INK2);
    lv_obj_set_width(no, LV_PCT(42));
    lv_obj_add_event_cb(no, close_cash, LV_EVENT_CLICKED, NULL);
    lv_obj_t *yes = ui_btn(row, "Ya, sudah", COL_OK, lv_color_white());
    lv_obj_set_width(yes, LV_PCT(54));
    lv_obj_add_event_cb(yes, accept_cash, LV_EVENT_CLICKED, NULL);
}

static void on_back_to(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    kiosk.ask_cash = 0;
    ui_screen_t id = (ui_screen_t)(intptr_t)lv_event_get_user_data(e);
    nav_try(id);
}

static lv_obj_t *back_row(lv_obj_t *parent, int step, const char *name, ui_screen_t back_to)
{
    char step_txt[40];
    snprintf(step_txt, sizeof step_txt, "Langkah %d / 3  /  %s", step, name);
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *back = lv_button_create(row);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(back, ui_u(280), ui_u(100));
    lv_obj_set_style_bg_color(back, COL_SOFT, 0);
    lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(back, ui_u(28), 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_border_width(back, 0, 0);
    lv_obj_set_style_pad_hor(back, ui_u(16), 0);
    lv_obj_t *bl = lv_label_create(back);
    lv_label_set_text(bl, LV_SYMBOL_LEFT "  Kembali");
    lv_obj_set_style_text_font(bl, ui_font(FONT_SMALL), 0);
    lv_obj_set_style_text_color(bl, COL_INK2, 0);
    lv_obj_center(bl);
    lv_obj_add_event_cb(back, on_back_to, LV_EVENT_CLICKED, (void *)(intptr_t)back_to);
    lv_obj_add_event_cb(back, on_back_to, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)back_to);
    ui_label(row, step_txt, FONT_LABEL, COL_FAINT);
    return row;
}

static void on_login_enter(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    lv_event_stop_bubbling(e);
    ESP_LOGI(TAG_UI, "Masuk sebagai %s (%s)", kiosk.who, kiosk.email);
    nav_try(SCR_IDLE);
}

static void show_login(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "ID  WS 0142", COL_OK);

    lv_obj_t *mid = ui_box(root);
    lv_obj_set_flex_grow(mid, 1);
    lv_obj_set_height(mid, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(mid, ui_u(28), 0);

    ui_h1(mid, "Masuk #2563eb petugas#");
    lv_obj_t *sub = ui_label(mid, "Pilih nama petugas, lalu ketuk Masuk.", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

    ui_label(mid, "PERNAH MASUK DI MESIN INI", FONT_LABEL, COL_FAINT);
    lv_obj_t *chips = ui_box(mid);
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(chips, ui_u(12), 0);
    lv_obj_set_style_pad_row(chips, ui_u(12), 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *chip = lv_button_create(chips);
        lv_obj_set_height(chip, ui_u(100));
        lv_obj_set_style_pad_hor(chip, ui_u(28), 0);
        lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_shadow_width(chip, 0, 0);
        int on = strcmp(kiosk.who, names[i]) == 0;
        lv_obj_set_style_bg_color(chip, on ? COL_BLUE : COL_CARD, 0);
        lv_obj_set_style_border_width(chip, on ? 0 : 2, 0);
        lv_obj_set_style_border_color(chip, COL_LINE, 0);
        lv_obj_t *cl = lv_label_create(chip);
        lv_label_set_text(cl, names[i]);
        lv_obj_set_style_text_font(cl, ui_font(FONT_SMALL), 0);
        lv_obj_set_style_text_color(cl, on ? lv_color_white() : COL_INK2, 0);
        lv_obj_center(cl);
        lv_obj_add_event_cb(chip, on_chip, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    lv_obj_t *mail = field(mid, kiosk.email);
    LV_UNUSED(mail);
    field(mid, "********");

    char masuk[40];
    snprintf(masuk, sizeof masuk, "Masuk sebagai %s", kiosk.who);
    lv_obj_t *enter = ui_btn(mid, masuk, COL_BLUE, lv_color_white());
    lv_obj_add_flag(enter, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(enter, on_login_enter, LV_EVENT_CLICKED, NULL);
    ui_label(root, "Elmech Technology Indonesia", FONT_LABEL, COL_FAINT);
    ESP_LOGI(TAG_UI, "login siap — petugas aktif %s", kiosk.who);
}

static void on_chip(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    lv_event_stop_bubbling(e);
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < 0 || i > 2) {
        return;
    }
    snprintf(kiosk.email, sizeof kiosk.email, "%s", emails[i]);
    snprintf(kiosk.who, sizeof kiosk.who, "%s", names[i]);
    ESP_LOGI(TAG_UI, "pilih petugas %s", kiosk.who);
    go(SCR_LOGIN);
}

static lv_obj_t *field(lv_obj_t *parent, const char *text)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, ui_u(120));
    lv_obj_set_style_bg_color(box, COL_CARD, 0);
    lv_obj_set_style_radius(box, ui_u(40), 0);
    lv_obj_set_style_border_color(box, COL_LINE, 0);
    lv_obj_set_style_border_width(box, 2, 0);
    lv_obj_set_style_shadow_width(box, 0, 0);
    lv_obj_set_style_pad_hor(box, ui_u(24), 0);
    lv_obj_t *lab = ui_label(box, text, FONT_BODY, COL_INK);
    lv_obj_align(lab, LV_ALIGN_LEFT_MID, 0, 0);
    return box;
}

static int ad_ready(void)
{
    lv_image_header_t header;
    lv_result_t res = lv_image_decoder_get_info("A:assets/contoh-iklan-9x16.jpg", &header);
    return res == LV_RESULT_OK && header.w > 0;
}

static void on_idle(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_LONG_PRESSED) {
        go(SCR_PIN);
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        go(SCR_PICK);
    }
}

static void show_idle(void)
{
    lv_obj_t *root = ui_root(COL_NAVY);
    lv_obj_set_style_pad_all(root, 0, 0);
    if (ad_ready()) {
        lv_obj_t *img = lv_image_create(root);
        lv_image_set_src(img, "A:assets/contoh-iklan-9x16.jpg");
        lv_obj_set_size(img, LV_PCT(100), LV_PCT(100));
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_COVER);
        lv_obj_add_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(img, on_idle, LV_EVENT_CLICKED, NULL);
    } else {
        lv_obj_t *mid = ui_box(root);
        lv_obj_set_flex_grow(mid, 1);
        lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(mid, ui_u(20), 0);
        lv_obj_t *mark = lv_obj_create(mid);
        lv_obj_remove_flag(mark, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(mark, ui_u(160), ui_u(160));
        lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(mark, COL_BLUE, 0);
        lv_obj_set_style_border_width(mark, 0, 0);
        lv_obj_t *sym = ui_label(mark, LV_SYMBOL_DOWN, FONT_H1, lv_color_white());
        lv_obj_center(sym);
        lv_obj_t *brand = ui_label(mid, "INSAF AIR", FONT_H1, lv_color_white());
        LV_UNUSED(brand);
        ui_label(mid, "Isi ulang mandiri", FONT_BODY, lv_color_hex(0xDBEAFE));
    }

    /* Nav atas mengambang — seperti browser Beli | Menu */
    lv_obj_t *top = lv_obj_create(root);
    ui_flat(top);
    lv_obj_add_flag(top, LV_OBJ_FLAG_FLOATING);
    lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(top, LV_PCT(100), ui_u(140));
    lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(top, lv_color_hex(0x0B3A6E), 0);
    lv_obj_set_style_bg_opa(top, LV_OPA_80, 0);
    lv_obj_set_style_pad_hor(top, ui_u(24), 0);
    lv_obj_set_style_pad_ver(top, ui_u(16), 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *brand_row = ui_box(top);
    lv_obj_set_width(brand_row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(brand_row, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *bn = ui_label(brand_row, "Mesin Air", FONT_BTN, lv_color_white());
    LV_UNUSED(bn);
    ui_label(brand_row, "INSAF", FONT_LABEL, lv_color_hex(0xBFDBFE));

    lv_obj_t *nav = ui_box(top);
    lv_obj_set_width(nav, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(nav, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(nav, ui_u(10), 0);
    lv_obj_t *beli = lv_button_create(nav);
    lv_obj_set_size(beli, ui_u(150), ui_u(88));
    lv_obj_set_style_radius(beli, ui_u(28), 0);
    lv_obj_set_style_bg_color(beli, lv_color_white(), 0);
    lv_obj_set_style_shadow_width(beli, 0, 0);
    lv_obj_t *bl = lv_label_create(beli);
    lv_label_set_text(bl, "Beli");
    lv_obj_set_style_text_font(bl, ui_font(FONT_SMALL), 0);
    lv_obj_set_style_text_color(bl, COL_INK, 0);
    lv_obj_center(bl);
    lv_obj_add_event_cb(beli, on_idle, LV_EVENT_CLICKED, NULL);
    lv_obj_t *menu = lv_button_create(nav);
    lv_obj_set_size(menu, ui_u(150), ui_u(88));
    lv_obj_set_style_radius(menu, ui_u(28), 0);
    lv_obj_set_style_bg_color(menu, lv_color_hex(0x1E40AF), 0);
    lv_obj_set_style_shadow_width(menu, 0, 0);
    lv_obj_t *ml = lv_label_create(menu);
    lv_label_set_text(ml, "Menu");
    lv_obj_set_style_text_font(ml, ui_font(FONT_SMALL), 0);
    lv_obj_set_style_text_color(ml, lv_color_white(), 0);
    lv_obj_center(ml);
    lv_obj_add_event_cb(menu, on_nav_menu, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(menu, on_nav_menu, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t *cta = lv_obj_create(root);
    lv_obj_remove_flag(cta, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(cta, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_width(cta, LV_PCT(90));
    lv_obj_set_height(cta, ui_u(140));
    lv_obj_align(cta, LV_ALIGN_BOTTOM_MID, 0, -ui_u(48));
    lv_obj_set_style_radius(cta, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(cta, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(cta, LV_OPA_90, 0);
    lv_obj_set_style_border_width(cta, 0, 0);
    lv_obj_set_style_shadow_width(cta, 0, 0);
    lv_obj_t *ct = ui_label(cta, "Sentuh layar untuk isi air", FONT_BODY, COL_INK);
    lv_obj_center(ct);

    {
        const mesin_status_t *ms = mesin_get();
        lv_color_t dot_col = COL_BAD;
        if (ms->linked) {
            dot_col = kiosk.offline ? COL_WARN : COL_OK;
        }
        lv_obj_t *dot = lv_obj_create(root);
        lv_obj_remove_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(dot, LV_OBJ_FLAG_FLOATING);
        lv_obj_set_size(dot, ui_u(28), ui_u(28));
        lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -ui_u(36), ui_u(150));
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, dot_col, 0);
        lv_obj_set_style_border_width(dot, 4, 0);
        lv_obj_set_style_border_color(dot, lv_color_white(), 0);
        lv_obj_set_style_shadow_width(dot, 0, 0);
    }

    lv_obj_add_event_cb(root, on_idle, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *tile(lv_obj_t *parent, int index, int wide)
{
    settings_t *s = settings_get();
    char vol[24];
    char money[24];
    format_vol(vol, sizeof vol, s->products[index].ml);
    ui_money(money, sizeof money, s->products[index].price);
    lv_obj_t *card = lv_button_create(parent);
    lv_obj_set_height(card, wide ? ui_u(240) : ui_u(200));
    lv_obj_set_width(card, wide ? LV_PCT(100) : LV_PCT(48));
    lv_obj_set_style_radius(card, ui_u(48), 0);
    lv_obj_set_style_bg_color(card, wide ? COL_BLUE_50 : COL_CARD, 0);
    lv_obj_set_style_border_color(card, wide ? COL_BLUE : COL_LINE, 0);
    lv_obj_set_style_border_width(card, wide ? 3 : 2, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(24), 0);
    lv_obj_t *vol_l = ui_label(card, vol, FONT_DISPLAY, COL_INK);
    lv_obj_align(vol_l, LV_ALIGN_TOP_LEFT, 0, wide ? ui_u(20) : 0);
    lv_obj_t *nm = ui_label(card, s->products[index].label, FONT_SMALL, COL_MUTED);
    lv_obj_align(nm, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_t *rp = ui_label(card, money, FONT_BTN, COL_BLUE);
    lv_obj_align(rp, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    if (index == 0) {
        lv_obj_t *tag = ui_label(card, "Paling laris", FONT_LABEL, COL_BLUE);
        lv_obj_align(tag, LV_ALIGN_TOP_RIGHT, 0, 0);
    }
    lv_obj_add_event_cb(card, on_pkg, LV_EVENT_CLICKED, (void *)(intptr_t)index);
    return card;
}

static int g_custom_ml = 350;

static void custom_ml_delta(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    settings_t *s = settings_get();
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    g_custom_ml += d;
    if (g_custom_ml < s->rate_ml) {
        g_custom_ml = s->rate_ml;
    }
    if (g_custom_ml > 20000) {
        g_custom_ml = 20000;
    }
    g_custom_ml = (g_custom_ml / s->rate_ml) * s->rate_ml;
    go(SCR_PICK);
}

static void custom_pay(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    choose_custom_ml(g_custom_ml);
}

static void show_pick(void)
{
    settings_t *s = settings_get();
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 0, on_nav_beli, on_nav_menu);
    back_row(root, 1, "Pilih", SCR_IDLE);
    ui_steps(root, 1);
    ui_h1(root, "Mau isi #2563eb berapa?#");

    lv_obj_t *list = ui_box(root);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, ui_u(12), 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    if (s->product_count > 0) {
        tile(list, 0, 1);
    }
    for (int i = 1; i < s->product_count; ) {
        if (i + 1 < s->product_count) {
            lv_obj_t *row = ui_box(list);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            tile(row, i, 0);
            tile(row, i + 1, 0);
            i += 2;
        } else {
            tile(list, i, 1);
            i += 1;
        }
    }

    /* Ukuran sendiri seperti browser */
    lv_obj_t *custom = lv_obj_create(list);
    lv_obj_remove_flag(custom, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(custom, LV_PCT(100));
    lv_obj_set_height(custom, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(custom, COL_CARD, 0);
    lv_obj_set_style_radius(custom, ui_u(36), 0);
    lv_obj_set_style_border_color(custom, COL_LINE, 0);
    lv_obj_set_style_border_width(custom, 2, 0);
    lv_obj_set_style_pad_all(custom, ui_u(20), 0);
    lv_obj_set_flex_flow(custom, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(custom, ui_u(12), 0);
    ui_label(custom, "Ukuran sendiri", FONT_SMALL, COL_MUTED);
    char quote[64];
    char money[24];
    int price = settings_price_for_custom_ml(g_custom_ml);
    ui_money(money, sizeof money, price);
    snprintf(quote, sizeof quote, "%d ml / %s  (Rp %d / %d ml)",
             g_custom_ml, money, s->rate_price, s->rate_ml);
    ui_label(custom, quote, FONT_BODY, COL_INK);
    lv_obj_t *row = ui_box(custom);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(12), 0);
    /* Pakai LV_SYMBOL_* — karakter '-' ASCII sering kotak kosong di font built-in */
    lv_obj_t *m = ui_btn(row, LV_SYMBOL_MINUS, COL_BAD, lv_color_white());
    lv_obj_set_width(m, ui_u(140));
    lv_obj_set_height(m, ui_u(110));
    lv_obj_add_event_cb(m, custom_ml_delta, LV_EVENT_CLICKED, (void *)(intptr_t)(-s->rate_ml));
    lv_obj_t *p = ui_btn(row, LV_SYMBOL_PLUS, COL_OK, lv_color_white());
    lv_obj_set_width(p, ui_u(140));
    lv_obj_set_height(p, ui_u(110));
    lv_obj_add_event_cb(p, custom_ml_delta, LV_EVENT_CLICKED, (void *)(intptr_t)(s->rate_ml));
    lv_obj_t *go_c = ui_btn(custom, "Bayar ukuran ini", COL_BLUE, lv_color_white());
    lv_obj_set_height(go_c, ui_u(120));
    lv_obj_add_event_cb(go_c, custom_pay, LV_EVENT_CLICKED, NULL);

    ui_note(root, "Pastikan wadah bersih dan tutupnya sudah dibuka.");
}

static lv_obj_t *qr_label;

static void qr_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    if (kiosk.qr_sec > 0) {
        kiosk.qr_sec--;
    }
    if (qr_label) {
        char buf[16];
        snprintf(buf, sizeof buf, "%02d:%02d", kiosk.qr_sec / 60, kiosk.qr_sec % 60);
        lv_label_set_text(qr_label, buf);
    }
    if (kiosk.qr_sec <= 0) {
        go(SCR_PICK);
    }
}

static void show_qris(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 0, on_nav_beli, on_nav_menu);
    back_row(root, 2, "Bayar", SCR_PICK);
    ui_steps(root, 2);
    summary(root, "QRIS");

    lv_obj_t *card = lv_obj_create(root);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_style_bg_color(card, COL_CARD, 0);
    lv_obj_set_style_radius(card, ui_u(48), 0);
    lv_obj_set_style_border_color(card, COL_LINE, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(24), 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, ui_u(16), 0);

    kiosk.qr_text[0] = '\0';
    bool qr_ok = qris_make_dynamic(QRIS_STATIC_PAYLOAD, kiosk.price, kiosk.qr_text, sizeof kiosk.qr_text);
    if (!qr_ok) {
        ESP_LOGE(TAG_UI, "QRIS build gagal — cek QRIS_STATIC_PAYLOAD di config.h");
        snprintf(kiosk.qr_text, sizeof kiosk.qr_text, "QRIS-ERROR");
    } else {
        ESP_LOGI(TAG_UI, "QRIS len=%u amount=%d", (unsigned)strlen(kiosk.qr_text), kiosk.price);
    }

    /* Quiet zone putih di sekitar QR agar mudah di-scan */
    lv_obj_t *qr_frame = lv_obj_create(card);
    lv_obj_remove_flag(qr_frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(qr_frame, ui_u(520), ui_u(520));
    lv_obj_set_style_bg_color(qr_frame, lv_color_white(), 0);
    lv_obj_set_style_radius(qr_frame, ui_u(24), 0);
    lv_obj_set_style_border_width(qr_frame, 0, 0);
    lv_obj_set_style_shadow_width(qr_frame, 0, 0);
    lv_obj_set_style_pad_all(qr_frame, ui_u(28), 0);
    lv_obj_set_flex_flow(qr_frame, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(qr_frame, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const int qr_px = ui_u(460);
    lv_obj_t *qr = lv_qrcode_create(qr_frame);
    lv_qrcode_set_size(qr, qr_px);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_result_t qres = lv_qrcode_update(qr, kiosk.qr_text, (uint32_t)strlen(kiosk.qr_text));
    if (qres != LV_RESULT_OK) {
        ESP_LOGE(TAG_UI, "lv_qrcode_update gagal (payload terlalu panjang?)");
    }
    lv_obj_add_flag(qr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(qr, pay_ok, LV_EVENT_CLICKED, NULL);

    ui_label(card, "QRIS / Scan GoPay / OVO / bank", FONT_SMALL, COL_MUTED);
    char clock[16];
    snprintf(clock, sizeof clock, "%02d:%02d", kiosk.qr_sec / 60, kiosk.qr_sec % 60);
    qr_label = ui_label(card, clock, FONT_PRICE, COL_INK);
    ui_label(card, "Ketuk QR = simulasi lunas (uji UI)", FONT_LABEL, COL_FAINT);
    ui_set_timer(qr_tick, 1000);

    ui_label(root, "Menunggu pembayaran...", FONT_SMALL, COL_BLUE);

    lv_obj_t *alt = ui_btn(root, "Bayar tunai ke petugas", COL_CARD, COL_INK2);
    lv_obj_set_style_border_width(alt, 3, 0);
    lv_obj_set_style_border_side(alt, LV_BORDER_SIDE_FULL, 0);
    lv_obj_set_height(alt, ui_u(130));
    lv_obj_add_event_cb(alt, open_cash, LV_EVENT_CLICKED, NULL);

    lv_obj_t *cancel = ui_btn(root, "Batal", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(cancel, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_PICK);
    if (kiosk.ask_cash) {
        cash_modal();
    }
}

static void show_offline(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 0, on_nav_beli, on_nav_menu);
    back_row(root, 2, "Bayar", SCR_PICK);
    ui_steps(root, 2);
    summary(root, "Tunai");

    lv_obj_t *banner = lv_obj_create(root);
    lv_obj_remove_flag(banner, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(banner, LV_PCT(100));
    lv_obj_set_flex_grow(banner, 1);
    lv_obj_set_style_bg_color(banner, COL_WARN_50, 0);
    lv_obj_set_style_radius(banner, ui_u(48), 0);
    lv_obj_set_style_border_color(banner, lv_color_hex(0xFDE68A), 0);
    lv_obj_set_style_border_width(banner, 2, 0);
    lv_obj_set_style_shadow_width(banner, 0, 0);
    lv_obj_set_style_pad_all(banner, ui_u(32), 0);
    lv_obj_set_flex_flow(banner, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(banner, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(banner, ui_u(16), 0);
    ui_h1(banner, "QRIS sedang #b45309 tidak tersedia#");
    lv_obj_t *sub = ui_label(banner, "Mesin sedang offline. Silakan bayar tunai ke petugas.", FONT_SMALL, COL_WARN_INK);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

    lv_obj_t *ok = ui_btn(root, "Tunai diterima", COL_OK, lv_color_white());
    lv_obj_add_event_cb(ok, open_cash, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cancel = ui_btn(root, "Batal", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(cancel, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_PICK);
    if (kiosk.ask_cash) {
        cash_modal();
    }
}

static void show_rinse_ready(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "Siap", COL_OK);
    ui_steps(root, 3);
    ui_label(root, "PEMBAYARAN DITERIMA", FONT_LABEL, COL_OK_INK);
    ui_h1(root, "Balik galon, #2563eb mulut di bawah#");
    lv_obj_t *sub = ui_label(root, "Letakkan terbalik di atas nozel bilas.", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    for (int i = 1; i <= 2; i++) {
        lv_obj_t *cell = lv_obj_create(row);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_grow(cell, 1);
        lv_obj_set_height(cell, ui_u(140));
        lv_obj_set_style_bg_color(cell, COL_CARD, 0);
        lv_obj_set_style_radius(cell, ui_u(36), 0);
        lv_obj_set_style_border_color(cell, COL_LINE, 0);
        lv_obj_set_style_border_width(cell, 2, 0);
        lv_obj_set_style_shadow_width(cell, 0, 0);
        char title[16];
        snprintf(title, sizeof title, "Bilas %d", i);
        lv_obj_t *a = ui_label(cell, title, FONT_LABEL, COL_FAINT);
        lv_obj_align(a, LV_ALIGN_TOP_LEFT, ui_u(16), ui_u(16));
        lv_obj_t *b = ui_label(cell, "20 detik", FONT_BTN, COL_INK);
        lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, ui_u(16), -ui_u(16));
    }
    lv_obj_t *go_btn = ui_btn(root, "Mulai bilas", COL_BLUE, lv_color_white());
    lv_obj_add_event_cb(go_btn, start_rinse, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *rinse_arc;
static lv_obj_t *rinse_num;
static lv_obj_t *rinse_cap;

static void rinse_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    if (kiosk.paused) {
        return;
    }
    if (kiosk.rinse_gap > 0) {
        kiosk.rinse_gap--;
        if (rinse_cap) {
            lv_label_set_text(rinse_cap, "Jeda sebentar");
        }
        if (kiosk.rinse_gap == 0) {
            kiosk.rinse_session = 2;
            kiosk.rinse_left = 20;
        }
        return;
    }
    if (kiosk.rinse_left > 0) {
        kiosk.rinse_left--;
    }
    if (rinse_num) {
        char buf[8];
        snprintf(buf, sizeof buf, "%d", kiosk.rinse_left);
        lv_label_set_text(rinse_num, buf);
    }
    if (rinse_arc) {
        lv_arc_set_value(rinse_arc, (20 - kiosk.rinse_left) * 5);
    }
    if (rinse_cap) {
        lv_label_set_text(rinse_cap, kiosk.rinse_session == 1 ? "Bilas 1 dari 2" : "Bilas 2 dari 2");
    }
    if (kiosk.rinse_left <= 0 && kiosk.rinse_session == 1) {
        kiosk.rinse_gap = 4;
    } else if (kiosk.rinse_left <= 0 && kiosk.rinse_session == 2) {
        go(SCR_PLACE);
    }
}

static void show_rinse_run(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "Membilas", COL_BLUE);
    rinse_cap = ui_label(root, "Bilas 1 dari 2", FONT_LABEL, COL_FAINT);
    ui_h1(root, "Sedang #2563eb membilas...#");

    rinse_arc = lv_arc_create(root);
    lv_obj_set_size(rinse_arc, ui_u(560), ui_u(560));
    lv_arc_set_rotation(rinse_arc, 270);
    lv_arc_set_bg_angles(rinse_arc, 0, 360);
    lv_arc_set_range(rinse_arc, 0, 100);
    lv_arc_set_value(rinse_arc, (20 - kiosk.rinse_left) * 5);
    lv_obj_remove_style(rinse_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(rinse_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(rinse_arc, ui_u(28), LV_PART_MAIN);
    lv_obj_set_style_arc_width(rinse_arc, ui_u(28), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(rinse_arc, COL_LINE, LV_PART_MAIN);
    lv_obj_set_style_arc_color(rinse_arc, COL_BLUE, LV_PART_INDICATOR);
    char buf[8];
    snprintf(buf, sizeof buf, "%d", kiosk.rinse_left);
    rinse_num = ui_label(rinse_arc, buf, FONT_DISPLAY, COL_INK);
    lv_obj_center(rinse_num);

    ui_note(root, "Jangan angkat galon saat air menyemprot.");
    lv_obj_t *btn = ui_btn(root, kiosk.paused ? "Lanjut" : "Jeda", kiosk.paused ? COL_BLUE : COL_BAD, lv_color_white());
    lv_obj_add_event_cb(btn, toggle_pause, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_RINSE_RUN);
    ui_set_timer(rinse_tick, 250);
}

static void show_place(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "Siap", COL_OK);
    ui_steps(root, 3);
    ui_label(root, "BILAS SELESAI", FONT_LABEL, COL_OK_INK);
    ui_h1(root, "Tegakkan galon #2563eb di bawah keran#");
    lv_obj_t *sub = ui_label(root, "Tekan Mulai kalau sudah siap.", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);
    lv_obj_t *gap = ui_box(root);
    lv_obj_set_flex_grow(gap, 1);
    lv_obj_t *btn = ui_btn(root, "Mulai isi", COL_OK, lv_color_white());
    lv_obj_add_event_cb(btn, start_fill, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *fill_arc;
static lv_obj_t *fill_num;
static lv_obj_t *fill_left;
static lv_obj_t *fill_eta;

static void fill_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    if (kiosk.paused) {
        return;
    }

#if DEMO_FILL_LOCAL
    if (kiosk.filled_tenths < kiosk.target_tenths) {
        kiosk.filled_tenths += 4;
        if (kiosk.filled_tenths > kiosk.target_tenths) {
            kiosk.filled_tenths = kiosk.target_tenths;
        }
    }
#else
    const mesin_status_t *ms = mesin_get();
    int from_c3 = kiosk.fill_base_tenths + ml_to_tenths(ms->ml);
    if (from_c3 > kiosk.filled_tenths) {
        kiosk.filled_tenths = from_c3;
    }
    if (kiosk.filled_tenths > kiosk.target_tenths) {
        kiosk.filled_tenths = kiosk.target_tenths;
    }
    if (strcmp(ms->state, "error") == 0) {
        snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err, "%s",
                 ms->msg[0] ? ms->msg : "Pengeluaran gagal");
        go(SCR_DONE);
        return;
    }
    if (strcmp(ms->state, "done") == 0 || kiosk.filled_tenths >= kiosk.target_tenths) {
        go(SCR_DONE);
        return;
    }
#endif

    char num[16];
    char left[16];
    char eta[16];
    ui_liter(num, sizeof num, kiosk.filled_tenths);
    int remain = kiosk.target_tenths - kiosk.filled_tenths;
    if (remain < 0) {
        remain = 0;
    }
    ui_liter(left, sizeof left, remain);
    int sec = remain / 4;
    snprintf(eta, sizeof eta, "%d:%02d", sec / 60, sec % 60);
    if (fill_num) {
        lv_label_set_text(fill_num, num);
    }
    if (fill_left) {
        lv_label_set_text(fill_left, left);
    }
    if (fill_eta) {
        lv_label_set_text(fill_eta, eta);
    }
    if (fill_arc && kiosk.target_tenths > 0) {
        lv_arc_set_value(fill_arc, kiosk.filled_tenths * 100 / kiosk.target_tenths);
    }
#if DEMO_FILL_LOCAL
    if (kiosk.filled_tenths >= kiosk.target_tenths) {
        go(SCR_DONE);
    }
#endif
}

static void show_fill(void)
{
    char title[32];
    pkg_line(title, sizeof title);
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "Mengisi", COL_BLUE);
    ui_label(root, title, FONT_LABEL, COL_FAINT);
    ui_h1(root, "Sedang #2563eb mengisi...#");

    fill_arc = lv_arc_create(root);
    lv_obj_set_size(fill_arc, ui_u(560), ui_u(560));
    lv_arc_set_rotation(fill_arc, 270);
    lv_arc_set_bg_angles(fill_arc, 0, 360);
    lv_arc_set_range(fill_arc, 0, 100);
    lv_arc_set_value(fill_arc, kiosk.target_tenths ? kiosk.filled_tenths * 100 / kiosk.target_tenths : 0);
    lv_obj_remove_style(fill_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(fill_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(fill_arc, ui_u(28), LV_PART_MAIN);
    lv_obj_set_style_arc_width(fill_arc, ui_u(28), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(fill_arc, COL_LINE, LV_PART_MAIN);
    lv_obj_set_style_arc_color(fill_arc, COL_BLUE, LV_PART_INDICATOR);
    char num[16];
    ui_liter(num, sizeof num, kiosk.filled_tenths);
    fill_num = ui_label(fill_arc, num, FONT_DISPLAY, COL_INK);
    lv_obj_center(fill_num);

    lv_obj_t *stats = ui_box(root);
    lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(stats, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    const char *heads[] = {"SISA", "WAKTU", "DIBAYAR"};
    char left[16];
    char eta[16];
    char money[24];
    int remain = kiosk.target_tenths - kiosk.filled_tenths;
    ui_liter(left, sizeof left, remain);
    int sec = remain / 4;
    snprintf(eta, sizeof eta, "%d:%02d", sec / 60, sec % 60);
    ui_money(money, sizeof money, kiosk.price);
    const char *vals[] = {left, eta, money};
    lv_obj_t **slots[] = {&fill_left, &fill_eta, NULL};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *cell = ui_box(stats);
        lv_obj_set_width(cell, LV_PCT(32));
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ui_label(cell, heads[i], FONT_LABEL, COL_FAINT);
        lv_obj_t *v = ui_label(cell, vals[i], FONT_BTN, COL_INK);
        if (slots[i]) {
            *slots[i] = v;
        }
    }

    if (kiosk.paused) {
        lv_obj_t *row = ui_box(root);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, ui_u(16), 0);
        lv_obj_t *next = ui_btn(row, "Lanjut", COL_BLUE, lv_color_white());
        lv_obj_set_width(next, LV_PCT(48));
        lv_obj_add_event_cb(next, toggle_pause, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_FILL);
        lv_obj_t *stop = ui_btn(row, "Selesai", COL_CARD, COL_INK2);
        lv_obj_set_width(stop, LV_PCT(48));
        lv_obj_add_event_cb(stop, finish_fill, LV_EVENT_CLICKED, NULL);
    } else {
        lv_obj_t *btn = ui_btn(root, "Jeda", COL_BAD, lv_color_white());
        lv_obj_add_event_cb(btn, toggle_pause, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_FILL);
    }
    ui_set_timer(fill_tick, 200);
}

static void show_done(void)
{
    char head[48];
    char liters[16];
    char money[24];
    int err = kiosk.mesin_err[0] != '\0';
    ui_liter(liters, sizeof liters, kiosk.filled_tenths > 0 ? kiosk.filled_tenths : kiosk.target_tenths);
    if (err) {
        snprintf(head, sizeof head, "Terhenti: #f43f5e %s L#", liters);
    } else {
        snprintf(head, sizeof head, "Selesai! #2563eb %s L# terisi", liters);
    }
    ui_money(money, sizeof money, kiosk.price);

    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, err ? "Gagal" : "Siap", err ? COL_BAD : COL_OK);
    ui_h1(root, head);
    ui_label(root, err ? kiosk.mesin_err : "Silakan ambil galon Anda.", FONT_SMALL, err ? COL_BAD : COL_MUTED);

    char paper[320];
    snprintf(paper, sizeof paper,
             "Insaf\n"
             "AIR MINUM ISI ULANG\n"
             "Jl. Contoh No. 1\n"
             "================\n"
             "No  RCP WS 0142 0231\n"
             "Operator  %s\n"
             "Galon %d L\n"
             "TOTAL  %s\n"
             "Bayar  %s\n"
             "================\n"
             "Terima kasih",
             kiosk.who, kiosk.target_tenths / 10, money, kiosk.paid_cash ? "TUNAI" : "QRIS");
    lv_obj_t *card = lv_obj_create(root);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_style_bg_color(card, COL_CARD, 0);
    lv_obj_set_style_radius(card, ui_u(28), 0);
    lv_obj_set_style_border_color(card, COL_LINE, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(24), 0);
    lv_obj_t *body = ui_label(card, paper, FONT_SMALL, COL_INK);
    lv_obj_set_width(body, LV_PCT(100));
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);

    ui_label(root, "Printer belum dipasang. Nota belum dicetak.", FONT_SMALL, COL_MUTED);
    lv_obj_t *done = ui_btn(root, "Selesai", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(done, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_IDLE);
}

static lv_obj_t *menu_row(lv_obj_t *parent, const char *title, const char *sub, const char *value, lv_color_t value_color)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, ui_u(130));
    lv_obj_set_style_bg_color(row, COL_CARD, 0);
    lv_obj_set_style_radius(row, ui_u(36), 0);
    lv_obj_set_style_border_color(row, COL_LINE, 0);
    lv_obj_set_style_border_width(row, 2, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_style_pad_hor(row, ui_u(20), 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *col = ui_box(row);
    lv_obj_set_width(col, LV_PCT(68));
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    ui_label(col, title, FONT_SMALL, COL_INK);
    ui_label(col, sub, FONT_LABEL, COL_MUTED);
    ui_label(row, value, FONT_LABEL, value_color);
    return row;
}

static void show_staff(void)
{
    settings_t *s = settings_get();
    kiosk.offline = s->offline;
    char who[32];
    snprintf(who, sizeof who, "Petugas: %s", kiosk.who);
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);
    ui_label(root, who, FONT_SMALL, COL_MUTED);
    ui_h1(root, "Pengaturan");

    lv_obj_t *list = ui_box(root);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, ui_u(12), 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    char tank[24];
    snprintf(tank, sizeof tank, "%d L", s->tank_ml / 1000);
    lv_obj_t *kpi = ui_box(list);
    lv_obj_set_flex_flow(kpi, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(kpi, ui_u(12), 0);
    lv_obj_set_style_pad_row(kpi, ui_u(12), 0);
    const char *kh[] = {"SISA AIR", "UKURAN", "TARIF", "PIN"};
    char kv1[16], kv2[16], kv3[24];
    snprintf(kv1, sizeof kv1, "%s", tank);
    snprintf(kv2, sizeof kv2, "%d", s->product_count);
    snprintf(kv3, sizeof kv3, "Rp %d/%dml", s->rate_price, s->rate_ml);
    const char *kv[] = {kv1, kv2, kv3, "****"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *cell = lv_obj_create(kpi);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_width(cell, LV_PCT(48));
        lv_obj_set_height(cell, ui_u(160));
        lv_obj_set_style_bg_color(cell, COL_CARD, 0);
        lv_obj_set_style_radius(cell, ui_u(28), 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_shadow_width(cell, 0, 0);
        lv_obj_set_style_pad_all(cell, 0, 0);
        lv_obj_t *a = ui_label(cell, kh[i], FONT_LABEL, COL_FAINT);
        lv_obj_align(a, LV_ALIGN_TOP_LEFT, ui_u(16), ui_u(16));
        /* Value di bawah label, jarak cukup agar tidak menimpa judul */
        lv_obj_t *b = ui_label(cell, kv[i], FONT_BODY, COL_INK);
        lv_obj_align(b, LV_ALIGN_TOP_LEFT, ui_u(16), ui_u(72));
    }

    lv_obj_t *prices = menu_row(list, "Ukuran & harga", "Edit nama/ml/harga, tambah/hapus", "Edit", COL_BLUE);
    lv_obj_add_flag(prices, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(prices, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_SET_PRICES);

    lv_obj_t *rate = menu_row(list, "Tarif ukuran sendiri", "Kelipatan ml dan harga per kelipatan", "Edit", COL_BLUE);
    lv_obj_add_flag(rate, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(rate, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_SET_RATE);

    lv_obj_t *tank_row = menu_row(list, "Sisa air sekarang", "Stok tangki mesin", tank, COL_INK);
    lv_obj_add_flag(tank_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tank_row, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_SET_TANK);

    lv_obj_t *pin_row = menu_row(list, "PIN petugas", "Ganti PIN 4 angka", "Ubah", COL_BLUE);
    lv_obj_add_flag(pin_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pin_row, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_SET_PIN);

    {
        char wifi_sub[72];
        char wifi_val[24];
        if (net_state() == NET_CONNECTED) {
            snprintf(wifi_sub, sizeof wifi_sub, "%s / %s", net_ssid_active(), net_ip());
            snprintf(wifi_val, sizeof wifi_val, "OK");
        } else if (s->wifi_ssid[0]) {
            snprintf(wifi_sub, sizeof wifi_sub, "Tersimpan: %s", s->wifi_ssid);
            snprintf(wifi_val, sizeof wifi_val, "%s", net_status_text());
        } else {
            snprintf(wifi_sub, sizeof wifi_sub, "SSID & kata sandi jaringan");
            snprintf(wifi_val, sizeof wifi_val, "Atur");
        }
        lv_obj_t *wifi_row = menu_row(list, "Koneksi WiFi", wifi_sub, wifi_val,
                                      net_state() == NET_CONNECTED ? COL_OK_INK : COL_BLUE);
        lv_obj_add_flag(wifi_row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(wifi_row, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_SET_WIFI);
    }

    lv_obj_t *mode = menu_row(list, "Mode bayar", "Saat offline QRIS disembunyikan",
                              s->offline ? "Offline" : "Online", s->offline ? COL_WARN_INK : COL_OK_INK);
    lv_obj_add_flag(mode, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(mode, toggle_offline, LV_EVENT_CLICKED, NULL);

    {
        const mesin_status_t *ms = mesin_get();
        char sub[72];
        char val[40];
        if (ms->linked) {
            snprintf(sub, sizeof sub, "fw %s  state %s  %lu ml",
                     ms->fw[0] ? ms->fw : "?", ms->state, (unsigned long)ms->ml);
            snprintf(val, sizeof val, "Terhubung");
        } else {
            snprintf(sub, sizeof sub, "Cek kabel UART GPIO%d/GPIO%d", PIN_C3_TX, PIN_C3_RX);
            snprintf(val, sizeof val, "Putus");
        }
        menu_row(list, "ESP32 C3 mesin", sub, val, ms->linked ? COL_OK_INK : COL_BAD);
    }
    menu_row(list, "Perangkat Insaf", s->device_id, s->server_base, COL_MUTED);
    lv_obj_t *care = menu_row(list, "Perawatan", "Layar mesin tidak tersedia", "Buka", COL_BLUE);
    lv_obj_add_flag(care, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(care, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_DOWN);

    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    lv_obj_t *out = ui_btn(row, "Ganti petugas", COL_CARD, COL_INK2);
    lv_obj_set_width(out, LV_PCT(48));
    lv_obj_add_event_cb(out, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_LOGIN);
    lv_obj_t *back = ui_btn(row, "Ke pelanggan", COL_BLUE, lv_color_white());
    lv_obj_set_width(back, LV_PCT(48));
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_IDLE);
}

static void show_down(void)
{
    lv_obj_t *root = ui_root(COL_NIGHT);
    lv_obj_t *title = ui_label(root, "Insaf #60a5fa Air#", FONT_BTN, lv_color_white());
    lv_label_set_recolor(title, true);
    lv_obj_t *mid = ui_box(root);
    lv_obj_set_flex_grow(mid, 1);
    lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(mid, ui_u(20), 0);
    lv_obj_t *h = ui_label(mid, "Mesin sedang #60a5fa tidak tersedia#", FONT_H1, lv_color_white());
    lv_label_set_recolor(h, true);
    lv_obj_set_width(h, LV_PCT(100));
    lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
    lv_obj_t *sub = ui_label(mid, "Sedang perawatan rutin. Silakan kembali sebentar lagi.", FONT_SMALL, lv_color_hex(0xCBD5E1));
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);
    ui_label(root, "Pengelola depo   0812 0000 0000", FONT_BODY, lv_color_white());
    ui_label(root, "ID  WS 0142", FONT_LABEL, COL_FAINT);
    lv_obj_t *back = ui_btn(root, "Selesai perawatan", COL_CARD, COL_INK);
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
}

/* ---- PIN & pengaturan (setara menu browser) ---- */

static char g_pin_buf[8];
static lv_obj_t *g_pin_dots;

static void pin_refresh_dots(void)
{
    if (!g_pin_dots) {
        return;
    }
    char dots[16];
    size_t n = strlen(g_pin_buf);
    snprintf(dots, sizeof dots, "%c %c %c %c",
             n > 0 ? '*' : 'o', n > 1 ? '*' : 'o', n > 2 ? '*' : 'o', n > 3 ? '*' : 'o');
    lv_label_set_text(g_pin_dots, dots);
}

static void pin_key(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int key = (int)(intptr_t)lv_event_get_user_data(e);
    size_t n = strlen(g_pin_buf);
    if (key == -1) {
        if (n > 0) {
            g_pin_buf[n - 1] = '\0';
        }
        pin_refresh_dots();
        return;
    }
    if (n >= SETTINGS_PIN_LEN) {
        return;
    }
    g_pin_buf[n] = (char)('0' + key);
    g_pin_buf[n + 1] = '\0';
    pin_refresh_dots();
    if (strlen(g_pin_buf) == SETTINGS_PIN_LEN) {
        settings_t *s = settings_get();
        if (strcmp(g_pin_buf, s->pin) == 0) {
            go(SCR_STAFF);
        } else {
            g_pin_buf[0] = '\0';
            pin_refresh_dots();
            ESP_LOGW(TAG_UI, "PIN salah");
        }
    }
}

/** Keypad telepon: 123 / 456 / 789 / Hapus 0 (kosong) */
static void build_numpad(lv_obj_t *parent, lv_event_cb_t on_key)
{
    static const int keys[4][3] = {
        {1, 2, 3},
        {4, 5, 6},
        {7, 8, 9},
        {-1, 0, -2}, /* -1 Hapus, -2 kosong */
    };
    lv_obj_t *pad = ui_box(parent);
    lv_obj_set_flex_grow(pad, 1);
    lv_obj_set_width(pad, LV_PCT(100));
    lv_obj_set_flex_flow(pad, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(pad, ui_u(12), 0);
    lv_obj_set_flex_align(pad, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    for (int r = 0; r < 4; r++) {
        lv_obj_t *row = ui_box(pad);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, ui_u(12), 0);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        for (int c = 0; c < 3; c++) {
            int key = keys[r][c];
            if (key == -2) {
                lv_obj_t *spacer = lv_obj_create(row);
                ui_flat(spacer);
                lv_obj_remove_flag(spacer, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
                lv_obj_set_size(spacer, LV_PCT(30), ui_u(130));
                lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
                continue;
            }
            const char *label = (key == -1) ? "Hapus" : NULL;
            char digit[4];
            if (!label) {
                snprintf(digit, sizeof digit, "%d", key);
                label = digit;
            }
            lv_obj_t *b = ui_btn(row, label, key == -1 ? COL_SOFT : COL_CARD, key == -1 ? COL_INK2 : COL_INK);
            lv_obj_set_width(b, LV_PCT(30));
            lv_obj_set_height(b, ui_u(130));
            lv_obj_add_event_cb(b, on_key, LV_EVENT_CLICKED, (void *)(intptr_t)key);
            lv_obj_add_event_cb(b, on_key, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)key);
        }
    }
}

static void show_pin(void)
{
    g_pin_buf[0] = '\0';
    g_pin_dots = NULL;
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);
    ui_h1(root, "Masukkan #2563eb PIN#");
    ui_label(root, "PIN operator 4 angka", FONT_SMALL, COL_MUTED);
    g_pin_dots = ui_label(root, "o o o o", FONT_H1, COL_INK);
    build_numpad(root, pin_key);
    lv_obj_t *back = ui_btn(root, "Batal", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_IDLE);
}

static lv_obj_t *g_price_ta_lab[SETTINGS_MAX_PRODUCTS];
static lv_obj_t *g_price_ta_ml[SETTINGS_MAX_PRODUCTS];
static lv_obj_t *g_price_ta_rp[SETTINGS_MAX_PRODUCTS];
static int g_price_form_n;
static lv_obj_t *g_price_kb;

static lv_obj_t *price_field(lv_obj_t *parent, const char *hint, const char *value, int numeric)
{
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, numeric ? 8 : 36);
    lv_textarea_set_placeholder_text(ta, hint);
    lv_textarea_set_text(ta, value ? value : "");
    if (numeric) {
        lv_textarea_set_accepted_chars(ta, "0123456789");
    }
    lv_obj_set_width(ta, LV_PCT(100));
    lv_obj_set_height(ta, ui_u(100));
    lv_obj_set_style_radius(ta, ui_u(24), 0);
    lv_obj_set_style_bg_color(ta, COL_SOFT, 0);
    lv_obj_set_style_border_color(ta, COL_LINE, 0);
    lv_obj_set_style_border_width(ta, 2, 0);
    lv_obj_set_style_pad_hor(ta, ui_u(16), 0);
    lv_obj_set_style_text_font(ta, ui_font(FONT_BODY), 0);
    lv_obj_set_style_text_color(ta, COL_INK, 0);
    return ta;
}

static void price_ta_focus(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_FOCUSED) {
        return;
    }
    lv_obj_t *ta = lv_event_get_target(e);
    if (!g_price_kb || !ta) {
        return;
    }
    int numeric = (int)(intptr_t)lv_event_get_user_data(e);
    lv_keyboard_set_mode(g_price_kb, numeric ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(g_price_kb, ta);
    lv_obj_remove_flag(g_price_kb, LV_OBJ_FLAG_HIDDEN);
}

static void price_kb_ready(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_READY && code != LV_EVENT_CANCEL) {
        return;
    }
    lv_obj_t *kb = lv_event_get_target(e);
    lv_obj_t *ta = lv_keyboard_get_textarea(kb);
    if (g_price_kb) {
        lv_keyboard_set_textarea(g_price_kb, NULL);
        lv_obj_add_flag(g_price_kb, LV_OBJ_FLAG_HIDDEN);
    }
    if (ta) {
        lv_obj_clear_state(ta, LV_STATE_FOCUSED);
    }
}

static void price_collect_forms(void)
{
    settings_t *s = settings_get();
    int n = g_price_form_n;
    if (n > s->product_count) {
        n = s->product_count;
    }
    for (int i = 0; i < n; i++) {
        if (!g_price_ta_lab[i] || !g_price_ta_ml[i] || !g_price_ta_rp[i]) {
            continue;
        }
        const char *lab = lv_textarea_get_text(g_price_ta_lab[i]);
        const char *ml_s = lv_textarea_get_text(g_price_ta_ml[i]);
        const char *rp_s = lv_textarea_get_text(g_price_ta_rp[i]);
        int ml = ml_s ? atoi(ml_s) : 0;
        int rp = rp_s ? atoi(rp_s) : 0;
        if (ml < 1) {
            ml = 50;
        }
        if (ml > 20000) {
            ml = 20000;
        }
        if (rp < 0) {
            rp = 0;
        }
        settings_set_product(i, (lab && lab[0]) ? lab : "Ukuran", ml, rp);
    }
}

static void price_remove(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    price_collect_forms();
    settings_remove_product((int)(intptr_t)lv_event_get_user_data(e));
    go(SCR_SET_PRICES);
}

static void price_add(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    price_collect_forms();
    settings_add_product("Ukuran baru", 1000, 1000);
    go(SCR_SET_PRICES);
}

static void price_save(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    price_collect_forms();
    settings_save();
    go(SCR_STAFF);
}

static void show_set_prices(void)
{
    settings_t *s = settings_get();
    memset(g_price_ta_lab, 0, sizeof g_price_ta_lab);
    memset(g_price_ta_ml, 0, sizeof g_price_ta_ml);
    memset(g_price_ta_rp, 0, sizeof g_price_ta_rp);
    g_price_form_n = s->product_count;
    g_price_kb = NULL;

    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);
    ui_h1(root, "Ukuran & #2563eb harga#");
    ui_label(root, "Isi nama, ml, dan harga di form. Ketuk kolom untuk keyboard.", FONT_SMALL, COL_MUTED);

    lv_obj_t *list = ui_box(root);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, ui_u(12), 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    if (s->product_count <= 0) {
        ui_label(list, "Belum ada ukuran. Ketuk Tambah ukuran.", FONT_BODY, COL_MUTED);
    }

    for (int i = 0; i < s->product_count; i++) {
        lv_obj_t *card = lv_obj_create(list);
        lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_width(card, LV_PCT(100));
        lv_obj_set_height(card, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(card, COL_CARD, 0);
        lv_obj_set_style_radius(card, ui_u(28), 0);
        lv_obj_set_style_border_color(card, COL_LINE, 0);
        lv_obj_set_style_border_width(card, 2, 0);
        lv_obj_set_style_pad_all(card, ui_u(16), 0);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(card, ui_u(8), 0);

        char head[24];
        snprintf(head, sizeof head, "Ukuran %d", i + 1);
        ui_label(card, head, FONT_LABEL, COL_FAINT);

        ui_label(card, "Nama", FONT_LABEL, COL_MUTED);
        g_price_ta_lab[i] = price_field(card, "Nama ukuran", s->products[i].label, 0);
        lv_obj_add_event_cb(g_price_ta_lab[i], price_ta_focus, LV_EVENT_FOCUSED, (void *)(intptr_t)0);

        lv_obj_t *nums = ui_box(card);
        lv_obj_set_flex_flow(nums, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(nums, ui_u(12), 0);
        lv_obj_t *col_ml = ui_box(nums);
        lv_obj_set_width(col_ml, LV_PCT(48));
        lv_obj_set_flex_flow(col_ml, LV_FLEX_FLOW_COLUMN);
        ui_label(col_ml, "ml", FONT_LABEL, COL_MUTED);
        char ml_buf[16];
        snprintf(ml_buf, sizeof ml_buf, "%d", s->products[i].ml);
        g_price_ta_ml[i] = price_field(col_ml, "ml", ml_buf, 1);
        lv_obj_add_event_cb(g_price_ta_ml[i], price_ta_focus, LV_EVENT_FOCUSED, (void *)(intptr_t)1);

        lv_obj_t *col_rp = ui_box(nums);
        lv_obj_set_width(col_rp, LV_PCT(48));
        lv_obj_set_flex_flow(col_rp, LV_FLEX_FLOW_COLUMN);
        ui_label(col_rp, "Harga (Rp)", FONT_LABEL, COL_MUTED);
        char rp_buf[16];
        snprintf(rp_buf, sizeof rp_buf, "%d", s->products[i].price);
        g_price_ta_rp[i] = price_field(col_rp, "Rp", rp_buf, 1);
        lv_obj_add_event_cb(g_price_ta_rp[i], price_ta_focus, LV_EVENT_FOCUSED, (void *)(intptr_t)1);

        lv_obj_t *del = ui_btn(card, "Hapus ukuran", COL_WARN_50, COL_WARN_INK);
        lv_obj_set_height(del, ui_u(90));
        lv_obj_add_event_cb(del, price_remove, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    lv_obj_t *add = ui_btn(root, "Tambah ukuran", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(add, price_add, LV_EVENT_CLICKED, NULL);
    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(12), 0);
    lv_obj_t *back = ui_btn(row, "Batal", COL_CARD, COL_INK2);
    lv_obj_set_width(back, LV_PCT(48));
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
    lv_obj_t *save = ui_btn(row, "Simpan", COL_BLUE, lv_color_white());
    lv_obj_set_width(save, LV_PCT(48));
    lv_obj_add_event_cb(save, price_save, LV_EVENT_CLICKED, NULL);

    g_price_kb = lv_keyboard_create(root);
    lv_obj_set_size(g_price_kb, LV_PCT(100), ui_u(420));
    lv_obj_add_flag(g_price_kb, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(g_price_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(g_price_kb, price_kb_ready, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(g_price_kb, price_kb_ready, LV_EVENT_CANCEL, NULL);
}

static void rate_delta(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int which = (int)(intptr_t)lv_event_get_user_data(e);
    settings_t *s = settings_get();
    if (which == 1) {
        s->rate_ml -= 50;
        if (s->rate_ml < 50) {
            s->rate_ml = 50;
        }
    } else if (which == 2) {
        s->rate_ml += 50;
        if (s->rate_ml > 1000) {
            s->rate_ml = 1000;
        }
    } else if (which == 3) {
        s->rate_price -= 50;
        if (s->rate_price < 0) {
            s->rate_price = 0;
        }
    } else {
        s->rate_price += 50;
    }
    go(SCR_SET_RATE);
}

static void rate_save(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    settings_save();
    go(SCR_STAFF);
}

static void show_set_rate(void)
{
    settings_t *s = settings_get();
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);
    ui_h1(root, "Tarif ukuran #2563eb sendiri#");
    ui_label(root, "Harga dibulatkan ke atas per kelipatan ml.", FONT_SMALL, COL_MUTED);

    char a[48];
    snprintf(a, sizeof a, "Setiap %d ml", s->rate_ml);
    ui_label(root, a, FONT_BTN, COL_INK);
    lv_obj_t *r1 = ui_box(root);
    lv_obj_set_flex_flow(r1, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(r1, ui_u(12), 0);
    lv_obj_t *m1 = ui_btn(r1, LV_SYMBOL_MINUS " 50 ml", COL_BAD, lv_color_white());
    lv_obj_set_width(m1, LV_PCT(48));
    lv_obj_add_event_cb(m1, rate_delta, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    lv_obj_t *p1 = ui_btn(r1, LV_SYMBOL_PLUS " 50 ml", COL_OK, lv_color_white());
    lv_obj_set_width(p1, LV_PCT(48));
    lv_obj_add_event_cb(p1, rate_delta, LV_EVENT_CLICKED, (void *)(intptr_t)2);

    char b[48];
    snprintf(b, sizeof b, "Harga Rp %d", s->rate_price);
    ui_label(root, b, FONT_BTN, COL_INK);
    lv_obj_t *r2 = ui_box(root);
    lv_obj_set_flex_flow(r2, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(r2, ui_u(12), 0);
    lv_obj_t *m2 = ui_btn(r2, LV_SYMBOL_MINUS " Rp50", COL_BAD, lv_color_white());
    lv_obj_set_width(m2, LV_PCT(48));
    lv_obj_add_event_cb(m2, rate_delta, LV_EVENT_CLICKED, (void *)(intptr_t)3);
    lv_obj_t *p2 = ui_btn(r2, LV_SYMBOL_PLUS " Rp50", COL_OK, lv_color_white());
    lv_obj_set_width(p2, LV_PCT(48));
    lv_obj_add_event_cb(p2, rate_delta, LV_EVENT_CLICKED, (void *)(intptr_t)4);

    char ex[64];
    snprintf(ex, sizeof ex, "Contoh 350 ml = Rp %d", settings_price_for_custom_ml(350));
    ui_label(root, ex, FONT_SMALL, COL_MUTED);

    lv_obj_t *grow = ui_box(root);
    lv_obj_set_flex_grow(grow, 1);
    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(12), 0);
    lv_obj_t *back = ui_btn(row, "Batal", COL_CARD, COL_INK2);
    lv_obj_set_width(back, LV_PCT(48));
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
    lv_obj_t *save = ui_btn(row, "Simpan", COL_BLUE, lv_color_white());
    lv_obj_set_width(save, LV_PCT(48));
    lv_obj_add_event_cb(save, rate_save, LV_EVENT_CLICKED, NULL);
}

static void tank_delta(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    settings_t *s = settings_get();
    s->tank_ml += d;
    if (s->tank_ml < 0) {
        s->tank_ml = 0;
    }
    if (s->tank_ml > 500000) {
        s->tank_ml = 500000;
    }
    go(SCR_SET_TANK);
}

static void tank_save(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    settings_save();
    go(SCR_STAFF);
}

static void show_set_tank(void)
{
    settings_t *s = settings_get();
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);
    ui_h1(root, "Sisa air #2563eb sekarang#");
    char v[32];
    snprintf(v, sizeof v, "%d,%d L", s->tank_ml / 1000, (s->tank_ml % 1000) / 100);
    ui_label(root, v, FONT_DISPLAY, COL_INK);
    lv_obj_t *r = ui_box(root);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(r, ui_u(12), 0);
    lv_obj_set_style_pad_row(r, ui_u(12), 0);
    struct { const char *t; int d; lv_color_t bg; } keys[] = {
        {LV_SYMBOL_MINUS " 1 L", -1000, COL_BAD},
        {LV_SYMBOL_PLUS " 1 L", 1000, COL_OK},
        {LV_SYMBOL_MINUS " 10 L", -10000, COL_BAD},
        {LV_SYMBOL_PLUS " 10 L", 10000, COL_OK},
    };
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        lv_obj_t *b = ui_btn(r, keys[i].t, keys[i].bg, lv_color_white());
        lv_obj_set_width(b, LV_PCT(48));
        lv_obj_add_event_cb(b, tank_delta, LV_EVENT_CLICKED, (void *)(intptr_t)keys[i].d);
    }
    lv_obj_t *grow = ui_box(root);
    lv_obj_set_flex_grow(grow, 1);
    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(12), 0);
    lv_obj_t *back = ui_btn(row, "Batal", COL_CARD, COL_INK2);
    lv_obj_set_width(back, LV_PCT(48));
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
    lv_obj_t *save = ui_btn(row, "Simpan", COL_BLUE, lv_color_white());
    lv_obj_set_width(save, LV_PCT(48));
    lv_obj_add_event_cb(save, tank_save, LV_EVENT_CLICKED, NULL);
}

static char g_new_pin[8];
static lv_obj_t *g_new_pin_lab;

static void new_pin_key(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int key = (int)(intptr_t)lv_event_get_user_data(e);
    size_t n = strlen(g_new_pin);
    if (key == -1) {
        if (n) {
            g_new_pin[n - 1] = '\0';
        }
    } else if (n < SETTINGS_PIN_LEN) {
        g_new_pin[n] = (char)('0' + key);
        g_new_pin[n + 1] = '\0';
    }
    if (g_new_pin_lab) {
        char dots[16];
        size_t m = strlen(g_new_pin);
        snprintf(dots, sizeof dots, "%c %c %c %c",
                 m > 0 ? '*' : 'o', m > 1 ? '*' : 'o', m > 2 ? '*' : 'o', m > 3 ? '*' : 'o');
        lv_label_set_text(g_new_pin_lab, dots);
    }
}

static void new_pin_save(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    if (strlen(g_new_pin) != SETTINGS_PIN_LEN) {
        return;
    }
    settings_t *s = settings_get();
    snprintf(s->pin, sizeof s->pin, "%s", g_new_pin);
    settings_save();
    go(SCR_STAFF);
}

static void show_set_pin(void)
{
    g_new_pin[0] = '\0';
    g_new_pin_lab = NULL;
    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);
    ui_h1(root, "PIN #2563eb baru#");
    ui_label(root, "Masukkan 4 angka, lalu simpan.", FONT_SMALL, COL_MUTED);
    g_new_pin_lab = ui_label(root, "o o o o", FONT_H1, COL_INK);
    build_numpad(root, new_pin_key);

    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(12), 0);
    lv_obj_t *back = ui_btn(row, "Batal", COL_CARD, COL_INK2);
    lv_obj_set_width(back, LV_PCT(48));
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
    lv_obj_t *save = ui_btn(row, "Simpan PIN", COL_BLUE, lv_color_white());
    lv_obj_set_width(save, LV_PCT(48));
    lv_obj_add_event_cb(save, new_pin_save, LV_EVENT_CLICKED, NULL);
}

/* ---- Wi-Fi ---- */

static char g_wifi_ssid[NET_SSID_MAX + 1];
static char g_wifi_pass[NET_PASS_MAX + 1];
static int g_wifi_kb_page; /* 0 huruf, 1 angka/simbol */
static int g_wifi_shift;
static lv_obj_t *g_wifi_ssid_lab;
static lv_obj_t *g_wifi_pass_lab;
static lv_obj_t *g_wifi_status_lab;
static lv_obj_t *g_wifi_alert_lab;

static void wifi_do_connect(void)
{
    if (!g_wifi_ssid[0]) {
        return;
    }
    g_wifi_fail_shown = 0;
    settings_t *s = settings_get();
    snprintf(s->wifi_ssid, sizeof s->wifi_ssid, "%s", g_wifi_ssid);
    snprintf(s->wifi_pass, sizeof s->wifi_pass, "%s", g_wifi_pass);
    settings_save();
    net_connect(g_wifi_ssid, g_wifi_pass);
}

static void wifi_refresh_fields(void)
{
    if (g_wifi_ssid_lab) {
        char buf[64];
        snprintf(buf, sizeof buf, "Jaringan: %s", g_wifi_ssid[0] ? g_wifi_ssid : "(belum)");
        ui_label_set(g_wifi_ssid_lab, buf);
    }
    if (g_wifi_pass_lab) {
        char dots[NET_PASS_MAX + 24];
        size_t n = strlen(g_wifi_pass);
        if (n == 0) {
            snprintf(dots, sizeof dots, "Sandi: (belum diisi)");
        } else {
            size_t p = (size_t)snprintf(dots, sizeof dots, "Sandi: ");
            for (size_t i = 0; i < n && p + 1 < sizeof dots; i++) {
                dots[p++] = '*';
            }
            dots[p] = '\0';
        }
        ui_label_set(g_wifi_pass_lab, dots);
    }
    if (g_wifi_status_lab) {
        char st[96];
        if (net_state() == NET_CONNECTING) {
            uint32_t elapsed = 0;
            snprintf(st, sizeof st, "Menyambung ke %s...", g_wifi_ssid[0] ? g_wifi_ssid : "WiFi");
            LV_UNUSED(elapsed);
        } else if (net_state() == NET_CONNECTED) {
            snprintf(st, sizeof st, "Terhubung / IP %s", net_ip());
        } else {
            snprintf(st, sizeof st, "%s / IP %s", net_status_text(), net_ip());
        }
        ui_label_set(g_wifi_status_lab, st);
    }
    if (g_wifi_alert_lab) {
        const char *fail = net_fail_message();
        if (net_state() == NET_FAILED && fail && fail[0]) {
            ui_label_set(g_wifi_alert_lab, fail);
            lv_obj_remove_flag(g_wifi_alert_lab, LV_OBJ_FLAG_HIDDEN);
        } else if (net_state() == NET_CONNECTED) {
            ui_label_set(g_wifi_alert_lab, "Berhasil tersambung.");
            lv_obj_set_style_text_color(g_wifi_alert_lab, COL_OK_INK, 0);
            lv_obj_remove_flag(g_wifi_alert_lab, LV_OBJ_FLAG_HIDDEN);
        } else if (net_state() == NET_CONNECTING) {
            ui_label_set(g_wifi_alert_lab, "Mencoba menyambung (maks. 15 dtk)...");
            lv_obj_set_style_text_color(g_wifi_alert_lab, COL_MUTED, 0);
            lv_obj_remove_flag(g_wifi_alert_lab, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_wifi_alert_lab, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void wifi_status_tick(lv_timer_t *t)
{
    LV_UNUSED(t);
    if (g_screen != SCR_SET_WIFI) {
        return;
    }
    wifi_refresh_fields();

    if (net_state() != NET_FAILED || g_wifi_fail_shown) {
        return;
    }
    g_wifi_fail_shown = 1;

    /* Sandi salah / diubah / timeout auth → buka form sandi + pesan merah */
    if (net_fail_auth()) {
        g_wifi_need_pass = 1;
        g_wifi_pass[0] = '\0';
        go(SCR_SET_WIFI);
    }
}

static void wifi_apply_pick(int idx)
{
    const char *id = net_scan_ssid(idx);
    if (!id || !id[0]) {
        return;
    }
    settings_t *s = settings_get();
    snprintf(g_wifi_ssid, sizeof g_wifi_ssid, "%s", id);

    /* Sandi tersimpan untuk SSID yang sama */
    if (strcmp(s->wifi_ssid, g_wifi_ssid) == 0 && s->wifi_pass[0]) {
        snprintf(g_wifi_pass, sizeof g_wifi_pass, "%s", s->wifi_pass);
    } else {
        g_wifi_pass[0] = '\0';
    }

    ESP_LOGI(TAG_UI, "wifi pilih [%d] %s open=%d pass=%d",
             idx, g_wifi_ssid, (int)net_scan_is_open(idx), (int)(g_wifi_pass[0] != 0));

    if (net_scan_is_open(idx) || g_wifi_pass[0]) {
        /* Open / sudah ada sandi → langsung sambung */
        g_wifi_need_pass = 0;
        wifi_do_connect();
        go(SCR_SET_WIFI);
        return;
    }

    /* Butuh sandi */
    g_wifi_need_pass = 1;
    go(SCR_SET_WIFI);
}

static void wifi_pick_ssid(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    wifi_apply_pick((int)(intptr_t)lv_event_get_user_data(e));
}

static void wifi_scan_now(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (e && code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    if (g_wifi_status_lab) {
        ui_label_set(g_wifi_status_lab, "Memindai jaringan...");
        lv_refr_now(NULL);
    }
    net_radio_on();
    int n = net_scan();
    ESP_LOGI(TAG_UI, "wifi scan UI n=%d", n);
    g_wifi_need_pass = 0;
    go(SCR_SET_WIFI);
}

static void wifi_kb_key(lv_event_t *e)
{
    /* Hanya CLICKED — SHORT_CLICKED + CLICKED membuat huruf dobel */
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    static uint32_t last_key_ms;
    static int last_ch = -999;
    uint32_t now = lv_tick_get();
    int ch = (int)(intptr_t)lv_event_get_user_data(e);
    if (last_key_ms && (now - last_key_ms) < 180 && ch == last_ch) {
        return;
    }
    last_key_ms = now;
    last_ch = ch;

    size_t n = strlen(g_wifi_pass);
    if (ch == -1) {
        if (n > 0) {
            g_wifi_pass[n - 1] = '\0';
        }
    } else if (ch == -2) {
        g_wifi_pass[0] = '\0';
    } else if (ch == -3) {
        g_wifi_kb_page = g_wifi_kb_page ? 0 : 1;
        go(SCR_SET_WIFI);
        return;
    } else if (ch == -4) {
        g_wifi_shift = !g_wifi_shift;
        go(SCR_SET_WIFI);
        return;
    } else if (n + 1 < sizeof g_wifi_pass) {
        char c = (char)ch;
        if (g_wifi_shift && c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        g_wifi_pass[n] = c;
        g_wifi_pass[n + 1] = '\0';
    }
    wifi_refresh_fields();
}

static void wifi_save_connect(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED && lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    if (!g_wifi_ssid[0]) {
        return;
    }
    if (!g_wifi_pass[0] && !net_scan_is_open(0)) {
        /* tetap izinkan coba; open check by ssid unknown here */
    }
    g_wifi_need_pass = 0;
    wifi_do_connect();
    go(SCR_SET_WIFI);
}

static void wifi_back_list(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED && lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    g_wifi_need_pass = 0;
    go(SCR_SET_WIFI);
}

static void wifi_disconnect_now(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED && lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    net_disconnect();
    wifi_refresh_fields();
}

static void wifi_add_kb_row(lv_obj_t *parent, const char *chars)
{
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(6), 0);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (const char *p = chars; *p; p++) {
        char t[4];
        char show = *p;
        if (g_wifi_shift && show >= 'a' && show <= 'z') {
            show = (char)(show - 'a' + 'A');
        }
        snprintf(t, sizeof t, "%c", show);
        lv_obj_t *b = ui_btn(row, t, COL_CARD, COL_INK);
        lv_obj_set_width(b, ui_u(68));
        lv_obj_set_height(b, ui_u(88));
        lv_obj_add_event_cb(b, wifi_kb_key, LV_EVENT_CLICKED, (void *)(intptr_t)(unsigned char)(*p));
    }
}

static void wifi_autoscan_cb(lv_timer_t *t)
{
    lv_timer_del(t);
    if (g_screen != SCR_SET_WIFI || g_wifi_need_pass) {
        return;
    }
    if (net_scan_count() > 0) {
        return;
    }
    if (g_wifi_status_lab) {
        ui_label_set(g_wifi_status_lab, "Memindai jaringan...");
        lv_refr_now(NULL);
    }
    net_scan();
    go(SCR_SET_WIFI);
}

static void show_set_wifi(void)
{
    settings_t *s = settings_get();
    if (!g_wifi_ssid[0] && s->wifi_ssid[0]) {
        snprintf(g_wifi_ssid, sizeof g_wifi_ssid, "%s", s->wifi_ssid);
        snprintf(g_wifi_pass, sizeof g_wifi_pass, "%s", s->wifi_pass);
    }

    g_wifi_ssid_lab = NULL;
    g_wifi_pass_lab = NULL;
    g_wifi_status_lab = NULL;
    g_wifi_alert_lab = NULL;

    lv_obj_t *root = ui_root(COL_BG);
    ui_nav(root, 1, on_nav_beli, on_nav_menu);

    if (g_wifi_need_pass) {
        /* ---- Layar input sandi ---- */
        ui_h1(root, "Kata sandi #2563eb WiFi#");
        g_wifi_alert_lab = ui_label(root, "", FONT_SMALL, COL_BAD);
        lv_obj_set_width(g_wifi_alert_lab, LV_PCT(100));
        lv_label_set_long_mode(g_wifi_alert_lab, LV_LABEL_LONG_WRAP);
        if (net_state() == NET_FAILED && net_fail_message()[0]) {
            ui_label_set(g_wifi_alert_lab, net_fail_message());
        } else {
            ui_label_set(g_wifi_alert_lab, "Masukkan sandi, lalu ketuk Sambungkan.");
            lv_obj_set_style_text_color(g_wifi_alert_lab, COL_MUTED, 0);
        }
        g_wifi_ssid_lab = ui_label(root, "", FONT_BODY, COL_INK);
        g_wifi_pass_lab = ui_label(root, "", FONT_BODY, COL_INK);
        g_wifi_status_lab = ui_label(root, "", FONT_SMALL, COL_MUTED);
        wifi_refresh_fields();

        lv_obj_t *kb = ui_box(root);
        lv_obj_set_flex_grow(kb, 1);
        lv_obj_set_flex_flow(kb, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(kb, ui_u(6), 0);
        if (g_wifi_kb_page == 0) {
            wifi_add_kb_row(kb, "qwertyuiop");
            wifi_add_kb_row(kb, "asdfghjkl");
            wifi_add_kb_row(kb, "zxcvbnm");
        } else {
            wifi_add_kb_row(kb, "1234567890");
            wifi_add_kb_row(kb, "_@.#?!");
            wifi_add_kb_row(kb, "+=*&%/");
            /* Tombol strip: masukkan '-' ke sandi, tampilan pakai simbol LVGL */
            {
                lv_obj_t *row = ui_box(kb);
                lv_obj_set_width(row, LV_PCT(100));
                lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
                lv_obj_set_style_pad_column(row, ui_u(6), 0);
                lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
                lv_obj_t *hy = ui_btn(row, LV_SYMBOL_MINUS, COL_CARD, COL_INK);
                lv_obj_set_width(hy, ui_u(120));
                lv_obj_set_height(hy, ui_u(88));
                lv_obj_add_event_cb(hy, wifi_kb_key, LV_EVENT_CLICKED, (void *)(intptr_t)'-');
            }
        }
        lv_obj_t *kb_tools = ui_box(kb);
        lv_obj_set_flex_flow(kb_tools, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(kb_tools, ui_u(8), 0);
        lv_obj_t *shift = ui_btn(kb_tools, g_wifi_shift ? "ABC" : "abc", COL_SOFT, COL_INK);
        lv_obj_set_width(shift, LV_PCT(24));
        lv_obj_set_height(shift, ui_u(90));
        lv_obj_add_event_cb(shift, wifi_kb_key, LV_EVENT_CLICKED, (void *)(intptr_t)(-4));
        lv_obj_t *page = ui_btn(kb_tools, g_wifi_kb_page ? "ABC" : "123", COL_SOFT, COL_INK);
        lv_obj_set_width(page, LV_PCT(24));
        lv_obj_set_height(page, ui_u(90));
        lv_obj_add_event_cb(page, wifi_kb_key, LV_EVENT_CLICKED, (void *)(intptr_t)(-3));
        lv_obj_t *del = ui_btn(kb_tools, "Hapus", COL_CARD, COL_INK2);
        lv_obj_set_width(del, LV_PCT(24));
        lv_obj_set_height(del, ui_u(90));
        lv_obj_add_event_cb(del, wifi_kb_key, LV_EVENT_CLICKED, (void *)(intptr_t)(-1));
        lv_obj_t *clr = ui_btn(kb_tools, "Kosong", COL_CARD, COL_INK2);
        lv_obj_set_width(clr, LV_PCT(24));
        lv_obj_set_height(clr, ui_u(90));
        lv_obj_add_event_cb(clr, wifi_kb_key, LV_EVENT_CLICKED, (void *)(intptr_t)(-2));

        lv_obj_t *bot = ui_box(root);
        lv_obj_set_flex_flow(bot, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(bot, ui_u(12), 0);
        lv_obj_t *back = ui_btn(bot, "Daftar WiFi", COL_CARD, COL_INK2);
        lv_obj_set_width(back, LV_PCT(48));
        lv_obj_add_event_cb(back, wifi_back_list, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(back, wifi_back_list, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_t *save = ui_btn(bot, "Sambungkan", COL_BLUE, lv_color_white());
        lv_obj_set_width(save, LV_PCT(48));
        lv_obj_add_event_cb(save, wifi_save_connect, LV_EVENT_CLICKED, NULL);
        lv_obj_add_event_cb(save, wifi_save_connect, LV_EVENT_SHORT_CLICKED, NULL);
        ui_set_timer(wifi_status_tick, 800);
        return;
    }

    /* ---- Daftar jaringan ---- */
    ui_h1(root, "Koneksi #2563eb WiFi#");
    g_wifi_alert_lab = ui_label(root, "", FONT_SMALL, COL_BAD);
    lv_obj_set_width(g_wifi_alert_lab, LV_PCT(100));
    lv_label_set_long_mode(g_wifi_alert_lab, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(g_wifi_alert_lab, LV_OBJ_FLAG_HIDDEN);
    g_wifi_status_lab = ui_label(root, "", FONT_SMALL, COL_MUTED);
    g_wifi_ssid_lab = ui_label(root, "", FONT_BODY, COL_INK);
    wifi_refresh_fields();
    ui_label(root, "Pilih jaringan. Sandi diminta bila diperlukan.", FONT_SMALL, COL_MUTED);

    lv_obj_t *actions = ui_box(root);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(actions, ui_u(10), 0);
    lv_obj_t *scan_btn = ui_btn(actions, "Pindai", COL_SOFT, COL_INK);
    lv_obj_set_width(scan_btn, LV_PCT(48));
    lv_obj_set_height(scan_btn, ui_u(100));
    lv_obj_add_event_cb(scan_btn, wifi_scan_now, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(scan_btn, wifi_scan_now, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t *disc = ui_btn(actions, "Putus", COL_CARD, COL_INK2);
    lv_obj_set_width(disc, LV_PCT(48));
    lv_obj_set_height(disc, ui_u(100));
    lv_obj_add_event_cb(disc, wifi_disconnect_now, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(disc, wifi_disconnect_now, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t *list = ui_box(root);
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, ui_u(10), 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);

    int n = net_scan_count();
    if (n <= 0) {
        ui_label(list, "Belum ada hasil. Ketuk Pindai (atau tunggu pindai otomatis).", FONT_SMALL, COL_MUTED);
        if (!g_wifi_autoscan_done) {
            g_wifi_autoscan_done = 1;
            lv_timer_create(wifi_autoscan_cb, 300, NULL);
        }
    } else {
        for (int i = 0; i < n; i++) {
            char title[48];
            char sub[40];
            snprintf(title, sizeof title, "%s", net_scan_ssid(i));
            snprintf(sub, sizeof sub, "%d dBm / %s", net_scan_rssi(i),
                     net_scan_is_open(i) ? "Terbuka" : "Butuh sandi");
            lv_obj_t *btn = ui_btn(list, title, COL_CARD, COL_INK);
            lv_obj_set_height(btn, ui_u(130));
            /* subtitle di dalam tombol */
            lv_obj_t *lab = lv_obj_get_child(btn, 0);
            if (lab) {
                char both[80];
                snprintf(both, sizeof both, "%s\n%s", title, sub);
                ui_label_set(lab, both);
                lv_obj_set_style_text_align(lab, LV_TEXT_ALIGN_CENTER, 0);
            }
            lv_obj_add_event_cb(btn, wifi_pick_ssid, LV_EVENT_CLICKED, (void *)(intptr_t)i);
            lv_obj_add_event_cb(btn, wifi_pick_ssid, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
        }
    }

    lv_obj_t *back = ui_btn(root, "Kembali", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
    lv_obj_add_event_cb(back, on_go, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)SCR_STAFF);

    ui_set_timer(wifi_status_tick, 800);
}

void ui_init(void)
{
    settings_t *s = settings_get();
    memset(&kiosk, 0, sizeof kiosk);
    snprintf(kiosk.email, sizeof kiosk.email, "%s", emails[0]);
    snprintf(kiosk.who, sizeof kiosk.who, "%s", names[0]);
    kiosk.pkg = 0;
    kiosk.offline = s->offline;
    if (s->product_count > 0) {
        kiosk.price = s->products[0].price;
        kiosk.target_tenths = ml_to_tenths((uint32_t)s->products[0].ml);
    } else {
        kiosk.price = 9500;
        kiosk.target_tenths = 190;
    }
    kiosk.qr_sec = 7 * 60;
    kiosk.rinse_left = 20;
    kiosk.rinse_session = 1;
    ui_show(SCR_LOGIN);
}
