#include "ui.h"
#include "mesin_link.h"
#include "config.h"
#include "qris.h"

#include <stdio.h>
#include <string.h>
#include <esp_log.h>

static const char *TAG_UI = "ui";

static const struct {
    int liters;
    int price;
    const char *name;
    const char *tag;
} pkgs[] = {
    {19, 9500, "Galon penuh", "Paling laris"},
    {10, 5000, "Setengah galon", NULL},
    {5, 2500, "Jeriken kecil", NULL},
};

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

static void (*const builders[])(void) = {
    show_login, show_idle, show_pick, show_qris, show_offline, show_rinse_ready,
    show_rinse_run, show_place, show_fill, show_done, show_staff, show_down,
};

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

static void go(ui_screen_t id)
{
    ui_show(id);
}

void ui_on_touch_tap(int16_t x, int16_t y)
{
    ESP_LOGI(TAG_UI, "tap at %d,%d screen=%d", (int)x, (int)y, (int)g_screen);
    /* Login: tap di area tombol Masuk (atau tengah bawah) → idle */
    if (g_screen == SCR_LOGIN && y >= 520 && y <= 900 && x >= 40 && x <= 760) {
        ESP_LOGI(TAG_UI, "login tap fallback -> IDLE");
        go(SCR_IDLE);
        return;
    }
    /* Idle: tap biasa → pilih paket (kecuali pojok kiri atas = staff via long-press LVGL) */
    if (g_screen == SCR_IDLE && !(x < 180 && y < 180)) {
        ESP_LOGI(TAG_UI, "idle tap fallback -> PICK");
        go(SCR_PICK);
    }
}

static void on_go(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_SHORT_CLICKED) {
        return;
    }
    static uint32_t last_ms;
    uint32_t now = lv_tick_get();
    if (last_ms && (now - last_ms) < 400) {
        return;
    }
    last_ms = now;
    ui_screen_t id = (ui_screen_t)(intptr_t)lv_event_get_user_data(e);
    ESP_LOGI(TAG_UI, "click(%d) -> screen %d", (int)code, (int)id);
    go(id);
}

static uint32_t target_ml(void)
{
    return (uint32_t)pkgs[kiosk.pkg].liters * 1000UL;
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
    kiosk.pkg = index;
    kiosk.price = pkgs[index].price;
    kiosk.target_tenths = pkgs[index].liters * 10;
    kiosk.filled_tenths = 0;
    kiosk.paid_cash = 0;
    kiosk.ask_cash = 0;
    kiosk.qr_sec = 7 * 60;
    kiosk.mesin_err[0] = '\0';
    make_order_id();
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
    snprintf(dst, n, "Galon %d L", pkgs[kiosk.pkg].liters);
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
    kiosk.offline = !kiosk.offline;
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

static void back_pick(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        kiosk.ask_cash = 0;
        go(SCR_PICK);
    }
}

static lv_obj_t *back_row(lv_obj_t *parent, int step, const char *name)
{
    char step_txt[40];
    snprintf(step_txt, sizeof step_txt, "Langkah %d / 3  -  %s", step, name);
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *back = lv_button_create(row);
    lv_obj_set_size(back, LV_SIZE_CONTENT, ui_u(80));
    lv_obj_set_style_bg_opa(back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_pad_hor(back, 0, 0);
    lv_obj_t *bl = lv_label_create(back);
    lv_label_set_text(bl, LV_SYMBOL_LEFT "  Kembali");
    lv_obj_set_style_text_font(bl, ui_font(FONT_SMALL), 0);
    lv_obj_set_style_text_color(bl, COL_INK2, 0);
    lv_obj_center(bl);
    lv_obj_add_event_cb(back, back_pick, LV_EVENT_CLICKED, NULL);
    ui_label(row, step_txt, FONT_LABEL, COL_FAINT);
    return row;
}

static void show_login(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "ID  WS-0142", COL_OK);

    lv_obj_t *mid = ui_box(root);
    lv_obj_set_flex_grow(mid, 1);
    lv_obj_set_height(mid, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(mid, ui_u(28), 0);

    ui_h1(mid, "Masuk #2563eb petugas#");
    lv_obj_t *sub = ui_label(mid, "Hanya petugas yang ditugaskan ke mesin ini.", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

    ui_label(mid, "PERNAH MASUK DI MESIN INI", FONT_LABEL, COL_FAINT);
    lv_obj_t *chips = ui_box(mid);
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(chips, ui_u(12), 0);
    lv_obj_set_style_pad_row(chips, ui_u(12), 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *chip = lv_button_create(chips);
        lv_obj_set_height(chip, ui_u(88));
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

    lv_obj_t *enter = ui_btn(mid, "Masuk", COL_BLUE, lv_color_white());
    lv_obj_add_flag(enter, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(enter, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_IDLE);
    lv_obj_add_event_cb(enter, on_go, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)SCR_IDLE);
    /* Cadangan: tap di root juga masuk (kalau hit-test tombol gagal) */
    lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_IDLE);
    ui_label(root, "Elmech Technology Indonesia", FONT_LABEL, COL_FAINT);
    ESP_LOGI(TAG_UI, "login siap — tekan Masuk / tap area tengah");
}

static void on_chip(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    snprintf(kiosk.email, sizeof kiosk.email, "%s", emails[i]);
    snprintf(kiosk.who, sizeof kiosk.who, "%s", names[i]);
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

static bool corner_held;

static void on_idle(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_LONG_PRESSED) {
        corner_held = true;
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        int menu = corner_held;
        corner_held = false;
        go(menu ? SCR_STAFF : SCR_PICK);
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
        lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -ui_u(36), ui_u(36));
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, dot_col, 0);
        lv_obj_set_style_border_width(dot, 4, 0);
        lv_obj_set_style_border_color(dot, lv_color_white(), 0);
        lv_obj_set_style_shadow_width(dot, 0, 0);
    }

    lv_obj_t *hot = lv_obj_create(root);
    ui_flat(hot);
    lv_obj_add_flag(hot, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(hot, ui_u(180), ui_u(180));
    lv_obj_align(hot, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_bg_opa(hot, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(hot, on_idle, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(hot, on_idle, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(root, on_idle, LV_EVENT_CLICKED, NULL);
}

static lv_obj_t *tile(lv_obj_t *parent, int index, int wide)
{
    char vol[16];
    char money[24];
    snprintf(vol, sizeof vol, "%d L", pkgs[index].liters);
    ui_money(money, sizeof money, pkgs[index].price);
    lv_obj_t *card = lv_button_create(parent);
    lv_obj_set_height(card, wide ? ui_u(280) : ui_u(240));
    lv_obj_set_width(card, wide ? LV_PCT(100) : LV_PCT(48));
    lv_obj_set_style_radius(card, ui_u(48), 0);
    lv_obj_set_style_bg_color(card, wide ? COL_BLUE_50 : COL_CARD, 0);
    lv_obj_set_style_border_color(card, wide ? COL_BLUE : COL_LINE, 0);
    lv_obj_set_style_border_width(card, wide ? 3 : 2, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(24), 0);
    lv_obj_t *vol_l = ui_label(card, vol, FONT_DISPLAY, COL_INK);
    lv_obj_align(vol_l, LV_ALIGN_TOP_LEFT, 0, wide ? ui_u(28) : 0);
    lv_obj_t *nm = ui_label(card, pkgs[index].name, FONT_SMALL, COL_MUTED);
    lv_obj_align(nm, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_t *rp = ui_label(card, money, FONT_BTN, COL_BLUE);
    lv_obj_align(rp, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    if (pkgs[index].tag) {
        lv_obj_t *tag = ui_label(card, pkgs[index].tag, FONT_LABEL, COL_BLUE);
        lv_obj_align(tag, LV_ALIGN_TOP_RIGHT, 0, 0);
    }
    lv_obj_add_event_cb(card, on_pkg, LV_EVENT_CLICKED, (void *)(intptr_t)index);
    return card;
}

static void show_pick(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    back_row(root, 1, "Pilih");
    ui_steps(root, 1);
    ui_h1(root, "Mau isi #2563eb berapa liter?#");
    tile(root, 0, 1);
    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    tile(row, 1, 0);
    tile(row, 2, 0);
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
    back_row(root, 2, "Bayar");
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

    ui_label(card, "QRIS  -  Scan GoPay / OVO / bank", FONT_SMALL, COL_MUTED);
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
    ui_bar(root, "Offline", COL_WARN);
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
        snprintf(head, sizeof head, "Terhenti — #f43f5e %s L#", liters);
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
             "----------------\n"
             "No  RCP-WS-0142-0231\n"
             "Operator  %s\n"
             "Galon %d L\n"
             "TOTAL  %s\n"
             "Bayar  %s\n"
             "----------------\n"
             "Terima kasih",
             kiosk.who, pkgs[kiosk.pkg].liters, money, kiosk.paid_cash ? "TUNAI" : "QRIS");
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
    char who[32];
    snprintf(who, sizeof who, "Petugas: %s", kiosk.who);
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, who, COL_OK);
    ui_h1(root, "Menu #2563eb petugas#");

    lv_obj_t *kpi = ui_box(root);
    lv_obj_set_flex_flow(kpi, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(kpi, ui_u(12), 0);
    lv_obj_set_style_pad_row(kpi, ui_u(12), 0);
    const char *kh[] = {"TRANSAKSI", "LITER", "QRIS", "TUNAI"};
    const char *kv[] = {"23", "412 L", "178.500", "40.000"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *cell = lv_obj_create(kpi);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_width(cell, LV_PCT(48));
        lv_obj_set_height(cell, ui_u(120));
        lv_obj_set_style_bg_color(cell, COL_CARD, 0);
        lv_obj_set_style_radius(cell, ui_u(28), 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_shadow_width(cell, 0, 0);
        lv_obj_t *a = ui_label(cell, kh[i], FONT_LABEL, COL_FAINT);
        lv_obj_align(a, LV_ALIGN_TOP_LEFT, ui_u(12), ui_u(12));
        lv_obj_t *b = ui_label(cell, kv[i], FONT_BTN, COL_INK);
        lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, ui_u(12), -ui_u(12));
    }

    lv_obj_t *mode = menu_row(root, "Mode bayar", "Saat offline QRIS disembunyikan",
                              kiosk.offline ? "Offline" : "Online", kiosk.offline ? COL_WARN_INK : COL_OK_INK);
    lv_obj_add_flag(mode, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(mode, toggle_offline, LV_EVENT_CLICKED, NULL);
    {
        const mesin_status_t *ms = mesin_get();
        char sub[72];
        char val[40];
        if (ms->linked) {
            snprintf(sub, sizeof sub, "fw %s  state %s  %lu ml",
                     ms->fw[0] ? ms->fw : "-", ms->state, (unsigned long)ms->ml);
            snprintf(val, sizeof val, "Terhubung");
        } else {
            snprintf(sub, sizeof sub, "Cek kabel UART GPIO%d/GPIO%d", PIN_C3_TX, PIN_C3_RX);
            snprintf(val, sizeof val, "Putus");
        }
        menu_row(root, "ESP32-C3 mesin", sub, val, ms->linked ? COL_OK_INK : COL_BAD);
    }
    menu_row(root, "Printer", "Belum dipasang", "Tidak ada", COL_BAD);
    menu_row(root, "Antrean sinkron", "Transaksi saat offline", "0 tertunda", COL_OK_INK);
    lv_obj_t *care = menu_row(root, "Perawatan", "Uji pompa, katup, dan bilas", "Buka", COL_BLUE);
    lv_obj_add_flag(care, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(care, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_DOWN);

    lv_obj_t *grow = ui_box(root);
    lv_obj_set_flex_grow(grow, 1);
    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    lv_obj_t *out = ui_btn(row, "Ganti petugas", COL_CARD, COL_INK2);
    lv_obj_set_width(out, LV_PCT(48));
    lv_obj_add_event_cb(out, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_LOGIN);
    lv_obj_t *back = ui_btn(row, "Ke pelanggan", COL_CARD, COL_INK2);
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
    ui_label(root, "Pengelola depo   0812-0000-0000", FONT_BODY, lv_color_white());
    ui_label(root, "ID  WS-0142", FONT_LABEL, COL_FAINT);
    lv_obj_t *back = ui_btn(root, "Selesai perawatan", COL_CARD, COL_INK);
    lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
}

void ui_init(void)
{
    memset(&kiosk, 0, sizeof kiosk);
    snprintf(kiosk.email, sizeof kiosk.email, "%s", emails[0]);
    snprintf(kiosk.who, sizeof kiosk.who, "%s", names[0]);
    kiosk.pkg = 0;
    kiosk.price = pkgs[0].price;
    kiosk.target_tenths = pkgs[0].liters * 10;
    kiosk.qr_sec = 7 * 60;
    kiosk.rinse_left = 20;
    kiosk.rinse_session = 1;
    ui_show(SCR_LOGIN);
}
