#include "ui.h"
#include "mesin_link.h"
#include "config.h"
#include "qris.h"
#include "src/app/insaf_services.h"
#include "src/advertising/ins_advertising.h"
#include "src/advertising/ins_ad_board.h"
#include "net_wifi.h"
#include "ad_fetch.h"
#include "insaf_session.h"
#include "insaf_qris.h"
#include "esp_cache.h"

#include <stdio.h>
#include <string.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_system.h>
#include <driver/uart.h>
#include "libs/tjpgd/tjpgd.h"

static void ui_mark(const char *msg)
{
    if (!msg) return;
    uart_write_bytes(UART_NUM_0, msg, strlen(msg));
    uart_write_bytes(UART_NUM_0, "\n", 1);
    uart_wait_tx_done(UART_NUM_0, 50);
}

static const char *TAG_UI = "ui";

static ins_settings_t app_settings;
static void format_vol(char *dst, size_t n, uint32_t ml)
{
    if (ml >= 1000 && (ml % 1000) == 0) {
        snprintf(dst, n, "%lu L", (unsigned long)(ml / 1000));
    } else if (ml >= 1000) {
        snprintf(dst, n, "%lu,%lu L", (unsigned long)(ml / 1000), (unsigned long)((ml % 1000) / 100));
    } else {
        snprintf(dst, n, "%lu ml", (unsigned long)ml);
    }
}
static int package_count(void)
{
    int n = app_settings.package_count;
    if (n < 0) n = 0;
    if (n > INS_PACKAGE_MAX) n = INS_PACKAGE_MAX;
    return n;
}
static const ins_package_t *package_at(int index)
{
    if (index < 0 || index >= package_count()) return NULL;
    return &app_settings.package[index];
}
static ui_screen_t staff_auth_return = SCR_STAFF;
static ins_transaction_t current_tx;
static bool current_tx_valid = false;


static const char *emails[] = {"rina@insaf.id", "budi@insaf.id", "sari@insaf.id"};
static const char *names[] = {"Rina", "Budi", "Sari"};

static void on_chip(lv_event_t *e);
static void on_login_unavailable(lv_event_t *e);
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
static void show_settings(void);
static void show_history(void);
static void show_users(void);
static void show_diagnostics(void);
static void show_audit(void);
static void show_report(void);
static void show_wifi(void);
static void show_ads(void);
static void show_insaf(void);
static void idle_ad_stop(void);
static void kb_case_toggle_cb(lv_event_t *e);

static void (*const builders[])(void) = {
    show_login, show_idle, show_pick, show_qris, show_offline, show_rinse_ready,
    show_rinse_run, show_place, show_fill, show_done, show_staff, show_down,
    show_settings, show_history, show_users, show_diagnostics, show_audit, show_report,
    show_wifi, show_ads, show_insaf,
};

static ui_screen_t g_screen = SCR_LOGIN;
static ui_screen_t nav_hist[12];
static int nav_len;
static bool nav_quiet;

static bool staff_area(ui_screen_t id)
{
    switch (id) {
    case SCR_STAFF:
    case SCR_DOWN:
    case SCR_SETTINGS:
    case SCR_HISTORY:
    case SCR_USERS:
    case SCR_DIAGNOSTICS:
    case SCR_AUDIT:
    case SCR_REPORT:
    case SCR_WIFI:
    case SCR_ADS:
    case SCR_INSAF:
        return true;
    default:
        return false;
    }
}

void ui_nav_back(void)
{
    ui_screen_t dest = SCR_IDLE;
    while (nav_len > 0) {
        dest = nav_hist[--nav_len];
        if (dest != g_screen && dest != SCR_LOGIN) {
            break;
        }
        dest = SCR_IDLE;
    }
    if (dest == SCR_IDLE && staff_area(g_screen) && ins_auth_is_unlocked()) {
        ins_auth_logout();
    }
    nav_quiet = true;
    ui_show(dest);
}

void ui_nav_home(void)
{
    if (staff_area(g_screen) && ins_auth_is_unlocked()) {
        ins_auth_logout();
    }
    nav_len = 0;
    nav_quiet = true;
    ui_show(SCR_IDLE);
}

void ui_show(ui_screen_t id)
{
    if (id < 0 || id >= SCR_COUNT) {
        return;
    }
    if (!nav_quiet && id != g_screen) {
        if (nav_len > 0 && nav_hist[nav_len - 1] == id) {
            nav_len--;
        } else if (nav_len < (int)(sizeof nav_hist / sizeof nav_hist[0])) {
            nav_hist[nav_len++] = g_screen;
        } else {
            memmove(nav_hist, nav_hist + 1, sizeof nav_hist - sizeof nav_hist[0]);
            nav_hist[(sizeof nav_hist / sizeof nav_hist[0]) - 1] = g_screen;
        }
    }
    nav_quiet = false;
    ui_stop_timer();
    idle_ad_stop();
    lv_obj_clean(lv_layer_top());
    lv_obj_t *prev = ui_take_live();
    g_screen = id;
    ui_mark("screen build");
    builders[id]();
    if (prev && prev != ui_current()) {
        /* Jangan hapus layar yang sedang diketuk. QRIS langsung memakai
           memori itu, lalu LVGL menyentuh tombol yang sudah bebas. */
        lv_obj_delete_async(prev);
    }
    ui_mark("screen live");
    ESP_LOGI(TAG_UI, "screen -> %d", (int)id);
}

ui_screen_t ui_screen(void)
{
    return g_screen;
}

static void go(ui_screen_t id)
{
    if (g_screen == SCR_QRIS && id != SCR_QRIS && id != SCR_RINSE_READY) {
        insaf_qris_reset();
    }
    ui_show(id);
}

void ui_on_touch_tap(int16_t x, int16_t y)
{
    ESP_LOGI(TAG_UI, "tap at %d,%d screen=%d", (int)x, (int)y, (int)g_screen);
    /* Keamanan: sentuhan mentah tidak boleh melewati autentikasi login. */
    /* Idle: tap biasa → pilih paket (kecuali pojok kiri atas = staff via long-press LVGL) */
    if (g_screen == SCR_IDLE && y <= 160 && x >= 480) {
        ESP_LOGI(TAG_UI, "idle tap fallback -> STAFF");
        staff_auth_return = SCR_STAFF;
        go(SCR_STAFF);
    } else if (g_screen == SCR_IDLE && !(x < 180 && y < 180)) {
        ESP_LOGI(TAG_UI, "idle tap fallback -> PICK");
        go(SCR_PICK);
    } else if (g_screen == SCR_PICK && y <= 160) {
        ESP_LOGI(TAG_UI, "pick tap fallback -> IDLE");
        go(SCR_IDLE);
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
    const ins_package_t *pkg = package_at(kiosk.pkg);
    if (pkg) return pkg->ml;
    return (uint32_t)kiosk.target_tenths * 100UL;
}

static int ml_to_tenths(uint32_t ml)
{
    return (int)(ml / 100UL);
}

static uint32_t tx_last_saved_ml = 0;
static uint8_t tx_last_saved_state = 255;
static void tx_commit(uint8_t state) {
    if (!current_tx_valid) return;
    uint32_t delivered = (uint32_t)(kiosk.filled_tenths > 0 ? kiosk.filled_tenths : 0) * 100UL;
    bool state_changed = (state != tx_last_saved_state);
    bool volume_due = (delivered >= tx_last_saved_ml + 1000UL) || state == INS_TX_DONE || state == INS_TX_FAILED || state == INS_TX_REFUND_REVIEW;
    current_tx.state = state;
    current_tx.delivered_ml = delivered;
    if (state_changed || volume_due) {
        if (ins_tx_upsert(&current_tx)) {
            tx_last_saved_ml = delivered;
            tx_last_saved_state = state;
            if (state_changed) (void)ins_audit_append("tx_state", current_tx.order_id);
        }
    }
}

static void tx_begin_for_order(void) {
    memset(&current_tx, 0, sizeof(current_tx));
    snprintf(current_tx.order_id, sizeof(current_tx.order_id), "%s", kiosk.order);
    current_tx.amount = (uint32_t)kiosk.price;
    current_tx.target_ml = (uint32_t)kiosk.target_tenths * 100UL;
    current_tx.package_id = (uint8_t)kiosk.pkg;
    current_tx.epoch = ins_time_now_epoch();
    current_tx.state = INS_TX_PENDING;
    current_tx_valid = true;
    tx_last_saved_ml = 0;
    tx_last_saved_state = 255;
    tx_commit(INS_TX_PENDING);
}

static void make_order_id(void)
{
    static uint32_t seq;
    seq++;
    snprintf(kiosk.order, sizeof kiosk.order, "P4-%08lx-%lu",
             (unsigned long)esp_random(), (unsigned long)seq);
}

static void choose_pkg(int index)
{
    ui_mark("pilih paket");
    const ins_package_t *pkg = package_at(index);
    if (!pkg) return;
    kiosk.pkg = index;
    kiosk.price = (int)pkg->price;
    kiosk.target_tenths = (int)(pkg->ml / 100U);
    if (kiosk.target_tenths < 1) kiosk.target_tenths = 1;
    kiosk.filled_tenths = 0;
    kiosk.paid_cash = 0;
    kiosk.payment_verified = 0;
    kiosk.ask_cash = 0;
    kiosk.qr_sec = 7 * 60;
    insaf_qris_reset();
    kiosk.mesin_err[0] = '\0';
    make_order_id();
    tx_begin_for_order();
    ui_mark("tx ok");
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
    const ins_package_t *pkg = package_at(kiosk.pkg);
    if (pkg) {
        char vol[24];
        format_vol(vol, sizeof vol, pkg->ml);
        snprintf(dst, n, "%s %s", pkg->label, vol);
        return;
    }
    format_vol(dst, n, (uint32_t)kiosk.target_tenths * 100UL);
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
    if (!ins_auth_can_confirm_cash()) {
        staff_auth_return = kiosk.offline ? SCR_OFFLINE : SCR_QRIS;
        go(SCR_STAFF);
        return;
    }
    kiosk.ask_cash = 0;
    kiosk.paid_cash = 1;
    kiosk.payment_verified = 1;
    tx_commit(INS_TX_PAID);
    go(SCR_RINSE_READY);
}

static void start_rinse(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.rinse_session = 1;
    kiosk.rinse_left = (int)(app_settings.rinse_seconds ? app_settings.rinse_seconds : 10);
    kiosk.rinse_gap = 0;
    kiosk.paused = 0;
    go(SCR_RINSE_RUN);
}

static void start_fill(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    if (!kiosk.payment_verified) {
        ESP_LOGW(TAG_UI, "Dispense ditolak: pembayaran belum diverifikasi");
        return;
    }
    kiosk.filled_tenths = 0;
    kiosk.fill_base_tenths = 0;
    kiosk.paused = 0;
    kiosk.mesin_err[0] = '\0';
    if (!kiosk.order[0]) {
        make_order_id();
    }
    tx_commit(INS_TX_DISPENSING);
#if !DEMO_FILL_LOCAL
    if (!mesin_is_ready()) {
        snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
                 "Mesin belum siap/idle. Pembayaran perlu pemeriksaan petugas.");
        tx_commit(INS_TX_REFUND_REVIEW);
        go(SCR_DONE);
        return;
    }
    if (!mesin_send_dispense(target_ml(), kiosk.order)) {
        snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
                 "Perintah ditolak atau UART gagal. Perlu pemeriksaan/refund.");
        tx_commit(INS_TX_REFUND_REVIEW);
        go(SCR_DONE);
        return;
    }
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
#if !DEMO_FILL_LOCAL
            if (!mesin_is_ready()) {
                snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
                         "Mesin belum kembali idle setelah jeda. Pengisian tetap dijeda.");
                tx_commit(INS_TX_REFUND_REVIEW);
                go(SCR_DONE);
                return;
            }
            if (!mesin_send_dispense(remain, kiosk.order)) {
                snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
                         "Resume ditolak kontroler. Perlu pemeriksaan/refund.");
                tx_commit(INS_TX_REFUND_REVIEW);
                go(SCR_DONE);
                return;
            }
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
    /* Tombol berhenti manual bukan bukti bahwa C3 telah menyelesaikan siklus. */
    (void)mesin_send_stop();
    snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
             "Pengisian dihentikan manual. Status akhir mesin perlu diverifikasi.");
    tx_commit(INS_TX_REFUND_REVIEW);
#else
    if (kiosk.filled_tenths >= kiosk.target_tenths) tx_commit(INS_TX_DONE);
    else {
        snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err, "Pengisian dihentikan. Perlu pemeriksaan/refund.");
        tx_commit(INS_TX_REFUND_REVIEW);
    }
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

    char who[48];
    snprintf(who, sizeof who, "%s aktif", ins_auth_display_name());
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

static void back_to(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    kiosk.ask_cash = 0;
    go((ui_screen_t)(intptr_t)lv_event_get_user_data(e));
}

static lv_obj_t *back_row(lv_obj_t *parent, int step, const char *name, ui_screen_t dest)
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
    lv_obj_add_event_cb(back, back_to, LV_EVENT_CLICKED, (void *)(intptr_t)dest);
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
    /* Placeholder aman: autentikasi belum terhubung, jangan masuk ke mode pelanggan. */
    lv_obj_add_event_cb(enter, on_login_unavailable, LV_EVENT_CLICKED, NULL);
    ui_note(root, "MODE PROTOTIPE: akun demo belum diverifikasi. Sambungkan modul autentikasi server/lokal sebelum operasional.");
    ui_label(root, "Elmech Technology Indonesia", FONT_LABEL, COL_FAINT);
    ESP_LOGI(TAG_UI, "login UI siap — autentikasi belum terhubung");
}

static void on_login_unavailable(lv_event_t *e)
{
    LV_UNUSED(e);
    ESP_LOGW(TAG_UI, "Login ditolak: modul autentikasi belum diintegrasikan");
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

/* Standby advertising player.
 * CMS playlist paths are stored as /ads/... and exposed to LVGL through drive A:.
 * The filesystem must already be mounted and registered by board integration.
 * The local list is only a fallback for factory/demo media.
 */
static const char *const idle_ad_paths[] = {
    "A:/assets/ads/iklan-01.jpg",
    "A:/assets/ads/iklan-02.jpg",
    "A:/assets/ads/iklan-03.jpg",
    "A:/assets/ads/iklan-01.png",
};
#define IDLE_AD_PATH_COUNT (sizeof(idle_ad_paths) / sizeof(idle_ad_paths[0]))
#define IDLE_AD_ROTATION_MS 10000U
#define IDLE_AD_LVGL_PATH_MAX (INS_AD_PATH_MAX + 3)
static lv_obj_t *idle_ad_image;
static lv_obj_t *idle_ad_root;
static lv_obj_t *idle_ad_fallback;
static lv_obj_t *ad_layer[2];
static uint8_t *ad_px[2];
static lv_image_dsc_t ad_dsc[2];
static char ad_slot_path[2][IDLE_AD_LVGL_PATH_MAX];
static int ad_shown = -1;
static uint8_t idle_ad_index;
static bool idle_ad_from_playlist;
static char idle_ad_playlist_path[IDLE_AD_LVGL_PATH_MAX];
static void on_idle(lv_event_t *e);
static int ad_ready(void);
static bool idle_ad_decode(int slot, const char *path);
static void idle_ad_show(const char *path);

static bool ad_path_ready(const char *path)
{
    if (!path || !path[0]) return false;
    lv_image_header_t header;
    return lv_image_decoder_get_info(path, &header) == LV_RESULT_OK &&
           header.w > 0 && header.h > 0;
}

static int ad_find_next(uint8_t start)
{
    for (uint8_t n = 0; n < IDLE_AD_PATH_COUNT; ++n) {
        uint8_t candidate = (uint8_t)((start + n) % IDLE_AD_PATH_COUNT);
        if (ad_path_ready(idle_ad_paths[candidate])) return (int)candidate;
    }
    return -1;
}

static bool ad_playlist_path(const ins_ad_item_t *item, char *out, size_t out_size)
{
    if (!item || !out || out_size < 4 || strncmp(item->path, "/ads/", 5) != 0)
        return false;
    int n = snprintf(out, out_size, "A:%s", item->path);
    return n > 0 && (size_t)n < out_size;
}

static uint32_t ad_playlist_duration_ms(const ins_ad_item_t *item)
{
    if (!item || item->duration_seconds < 5 || item->duration_seconds > 60)
        return IDLE_AD_ROTATION_MS;
    return (uint32_t)item->duration_seconds * 1000UL;
}

static uint16_t ad_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static void idle_ad_stop(void)
{
    ad_shown = -1;
    ad_layer[0] = NULL;
    ad_layer[1] = NULL;
    idle_ad_image = NULL;
    idle_ad_root = NULL;
}

static bool ad_buf_prepare(int slot, uint32_t w, uint32_t h)
{
    if (slot < 0 || slot > 1 || w == 0 || h == 0 || w > 800 || h > 1280) return false;
    size_t bytes = (size_t)w * (size_t)h * 2U;
    if (ad_px[slot] && ad_dsc[slot].header.w == w && ad_dsc[slot].header.h == h &&
        ad_dsc[slot].data_size >= bytes) {
        return true;
    }
    if (ad_px[slot]) {
        heap_caps_free(ad_px[slot]);
        ad_px[slot] = NULL;
    }
    uint8_t *px = (uint8_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!px) return false;
    memset(&ad_dsc[slot], 0, sizeof ad_dsc[slot]);
    ad_dsc[slot].header.magic = LV_IMAGE_HEADER_MAGIC;
    ad_dsc[slot].header.cf = LV_COLOR_FORMAT_RGB565;
    ad_dsc[slot].header.w = w;
    ad_dsc[slot].header.h = h;
    ad_dsc[slot].header.stride = w * 2U;
    ad_dsc[slot].data_size = (uint32_t)bytes;
    ad_dsc[slot].data = px;
    ad_px[slot] = px;
    return true;
}

static void ad_copy_tile(int slot, const lv_area_t *area, const uint8_t *rgb, uint32_t stride)
{
    if (!rgb || !ad_px[slot]) return;
    int32_t x0 = area->x1 < 0 ? 0 : area->x1;
    int32_t y0 = area->y1 < 0 ? 0 : area->y1;
    int32_t x1 = area->x2;
    int32_t y1 = area->y2;
    uint32_t w = ad_dsc[slot].header.w;
    uint32_t h = ad_dsc[slot].header.h;
    if (x1 >= (int32_t)w) x1 = (int32_t)w - 1;
    if (y1 >= (int32_t)h) y1 = (int32_t)h - 1;
    for (int32_t y = y0; y <= y1; y++) {
        const uint8_t *src = rgb + (uint32_t)(y - area->y1) * stride + (uint32_t)(x0 - area->x1) * 3U;
        uint16_t *dst = (uint16_t *)(ad_px[slot] + ((uint32_t)y * w + (uint32_t)x0) * 2U);
        for (int32_t x = x0; x <= x1; x++) {
            *dst++ = ad_rgb565(src[0], src[1], src[2]);
            src += 3;
        }
    }
}

typedef struct {
    lv_fs_file_t *file;
    int slot;
} ad_jpg_io_t;

static size_t ad_jpg_input(JDEC *jd, uint8_t *buff, size_t ndata)
{
    ad_jpg_io_t *io = jd->device;
    if (!io || !io->file) return 0;
    if (buff) {
        uint32_t rn = 0;
        lv_fs_read(io->file, buff, (uint32_t)ndata, &rn);
        return rn;
    }
    uint32_t pos = 0;
    lv_fs_tell(io->file, &pos);
    lv_fs_seek(io->file, (uint32_t)(pos + ndata), LV_FS_SEEK_SET);
    return ndata;
}

static int ad_jpg_output(JDEC *jd, void *bitmap, JRECT *rect)
{
    ad_jpg_io_t *io = jd->device;
    if (!io || !bitmap || !rect || rect->right < rect->left || rect->bottom < rect->top) return 0;
    lv_area_t area = {
        (int32_t)rect->left, (int32_t)rect->top,
        (int32_t)rect->right, (int32_t)rect->bottom
    };
    uint32_t stride = (uint32_t)(rect->right - rect->left + 1) * 3U;
    ad_copy_tile(io->slot, &area, bitmap, stride);
    return 1;
}

static bool idle_ad_decode(int slot, const char *path)
{
    if (!path || !path[0] || slot < 0 || slot > 1) return false;
    ad_slot_path[slot][0] = '\0';
    lv_fs_file_t file;
    if (lv_fs_open(&file, path, LV_FS_MODE_RD) != LV_FS_RES_OK) return false;
    uint8_t *pool = heap_caps_malloc(16 * 1024, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!pool) pool = heap_caps_malloc(16 * 1024, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pool) {
        lv_fs_close(&file);
        return false;
    }
    JDEC jd;
    ad_jpg_io_t io = { &file, slot };
    JRESULT rc = jd_prepare(&jd, ad_jpg_input, pool, 16 * 1024, &io);
    if (rc != JDR_OK || !ad_buf_prepare(slot, jd.width, jd.height)) {
        heap_caps_free(pool);
        lv_fs_close(&file);
        return false;
    }
    rc = jd_decomp(&jd, ad_jpg_output, 0);
    heap_caps_free(pool);
    lv_fs_close(&file);
    if (rc != JDR_OK) return false;
    snprintf(ad_slot_path[slot], sizeof ad_slot_path[slot], "%s", path);
    return true;
}

static void ad_bind_layer(int slot)
{
    if (!ad_layer[slot]) return;
    lv_image_set_src(ad_layer[slot], &ad_dsc[slot]);
    lv_obj_invalidate(ad_layer[slot]);
}

static void idle_ad_show(const char *path)
{
    if (!idle_ad_root || !path || !path[0]) return;
    if (ad_shown >= 0 && strcmp(ad_slot_path[ad_shown], path) == 0) return;

    int slot = (ad_shown == 0) ? 1 : 0;
    bool cached = ad_px[slot] && strcmp(ad_slot_path[slot], path) == 0;
    if (!cached && !idle_ad_decode(slot, path)) return;
    if (!ad_layer[0] || !ad_layer[1]) return;
    ad_bind_layer(slot);
    lv_obj_set_style_image_opa(ad_layer[slot], LV_OPA_COVER, 0);
    lv_obj_clear_flag(ad_layer[slot], LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(ad_layer[slot]);
    if (ad_shown >= 0 && ad_layer[ad_shown]) {
        lv_obj_add_flag(ad_layer[ad_shown], LV_OBJ_FLAG_HIDDEN);
    }
    if (idle_ad_fallback) lv_obj_add_flag(idle_ad_fallback, LV_OBJ_FLAG_HIDDEN);
    idle_ad_image = ad_layer[slot];
    ad_shown = slot;
}

static void idle_ad_create_image(void)
{
    if (!idle_ad_root || idle_ad_image) return;
    if (!ad_layer[0] || !ad_layer[1]) {
        for (int i = 0; i < 2; i++) {
            ad_layer[i] = lv_image_create(idle_ad_root);
            lv_obj_set_size(ad_layer[i], LV_PCT(100), LV_PCT(100));
            lv_image_set_inner_align(ad_layer[i], LV_IMAGE_ALIGN_COVER);
            lv_obj_add_flag(ad_layer[i], LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_flag(ad_layer[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_event_cb(ad_layer[i], on_idle, LV_EVENT_CLICKED, NULL);
            lv_obj_set_style_image_opa(ad_layer[i], LV_OPA_COVER, 0);
        }
    }
    const char *initial_path = idle_ad_from_playlist
        ? idle_ad_playlist_path : idle_ad_paths[idle_ad_index];
    idle_ad_show(initial_path);
}

static void idle_ad_rotate(lv_timer_t *timer)
{
    if (g_screen != SCR_IDLE || !idle_ad_root) return;
    /* Uji coba tanpa controller: iklan tetap tampil di layar utama. */
    if (!idle_ad_image) {
        if (ad_ready()) {
            idle_ad_create_image();
            uint32_t period = IDLE_AD_ROTATION_MS;
            if (idle_ad_from_playlist) {
                const uint32_t epoch = ins_time_is_valid() ? ins_time_now_epoch() : 0;
                period = ad_playlist_duration_ms(ins_ad_current(epoch));
            }
            lv_timer_set_period(timer, period);
        }
        return;
    }

    const uint32_t now = ins_time_is_valid() ? ins_time_now_epoch() : 0;
    if (idle_ad_from_playlist && ins_ad_playback_allowed(true, false, true, now)) {
        const ins_ad_item_t *next_item = ins_ad_advance(now);
        if (next_item && ad_playlist_path(next_item, idle_ad_playlist_path,
                                          sizeof(idle_ad_playlist_path)) &&
            ad_path_ready(idle_ad_playlist_path)) {
            idle_ad_show(idle_ad_playlist_path);
            lv_timer_set_period(timer, ad_playlist_duration_ms(next_item));
            return;
        }
    } else if (!idle_ad_from_playlist) {
        int next = ad_find_next((uint8_t)((idle_ad_index + 1U) % IDLE_AD_PATH_COUNT));
        if (next >= 0 && next != (int)idle_ad_index) {
            idle_ad_index = (uint8_t)next;
            idle_ad_show(idle_ad_paths[idle_ad_index]);
        }
    }

    /* Gambar terakhir tetap di tempat bila tidak ada gambar berikutnya. */
}

static int ad_ready(void)
{
    const uint32_t now = ins_time_is_valid() ? ins_time_now_epoch() : 0;
    idle_ad_from_playlist = false;
    const ins_ad_item_t *item = ins_ad_current(now);
    if (item && ins_ad_playback_allowed(true, false, true, now) &&
        ad_playlist_path(item, idle_ad_playlist_path, sizeof(idle_ad_playlist_path)) &&
        ad_path_ready(idle_ad_playlist_path)) {
        idle_ad_from_playlist = true;
        return 1;
    }
    int first = ad_find_next(0);
    if (first >= 0) idle_ad_index = (uint8_t)first;
    return first >= 0;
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
        /* Klik tombol Menu tidak boleh ikut membuka halaman beli. */
        if (lv_event_get_target(e) != lv_event_get_current_target(e)) {
            return;
        }
        int menu = corner_held;
        corner_held = false;
        if (menu) staff_auth_return = SCR_STAFF;
        go(menu ? SCR_STAFF : SCR_PICK);
    }
}

static void on_menu_btn(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    lv_event_stop_bubbling(e);
    staff_auth_return = SCR_STAFF;
    go(SCR_STAFF);
}

static void show_idle(void)
{
    lv_obj_t *root = ui_root(COL_NAVY);
    lv_obj_set_style_pad_all(root, ui_u(24), 0);
    lv_obj_set_style_pad_row(root, ui_u(16), 0);
    idle_ad_image = NULL;
    idle_ad_fallback = NULL;

    /* Baris atas ikut alur layout, bukan tombol mengambang yang tertutup iklan. */
    lv_obj_t *top = ui_box(root);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_opa(top, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(top, lv_color_white(), 0);
    lv_obj_set_style_radius(top, ui_u(28), 0);
    lv_obj_set_style_pad_all(top, ui_u(12), 0);
    ui_label(top, "INSAF AIR", FONT_BTN, COL_NAVY);
    lv_obj_t *menu_btn = ui_btn(top, "Menu", COL_BLUE, lv_color_white());
    lv_obj_set_width(menu_btn, 220);
    lv_obj_set_height(menu_btn, 76);
    lv_obj_add_event_cb(menu_btn, on_menu_btn, LV_EVENT_CLICKED, NULL);

    lv_obj_t *stage = lv_obj_create(root);
    ui_flat(stage);
    lv_obj_set_width(stage, LV_PCT(100));
    lv_obj_set_height(stage, 0);
    lv_obj_set_flex_grow(stage, 1);
    lv_obj_set_style_bg_opa(stage, LV_OPA_TRANSP, 0);
    idle_ad_root = stage;

    if (ad_ready()) {
        idle_ad_create_image();
    } else {
        lv_obj_t *mid = ui_box(stage);
        idle_ad_fallback = mid;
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

    uint32_t first_period = idle_ad_image ? IDLE_AD_ROTATION_MS : 5000U;
    if (idle_ad_image && idle_ad_from_playlist) {
        const uint32_t now = ins_time_is_valid() ? ins_time_now_epoch() : 0;
        first_period = ad_playlist_duration_ms(ins_ad_current(now));
    }
    ui_set_timer(idle_ad_rotate, first_period);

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
        lv_obj_align(dot, LV_ALIGN_BOTTOM_LEFT, ui_u(36), -ui_u(36));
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
    const ins_package_t *pkg = package_at(index);
    if (!pkg) return NULL;
    char vol[24];
    char money[24];
    format_vol(vol, sizeof vol, pkg->ml);
    ui_money(money, sizeof money, (int)pkg->price);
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
    lv_obj_t *nm = ui_label(card, pkg->label, FONT_SMALL, COL_MUTED);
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

static void show_pick(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    back_row(root, 1, "Pilih", SCR_IDLE);
    ui_steps(root, 1);
    ui_h1(root, "Mau isi #2563eb berapa liter?#");
    int n = package_count();
    if (n <= 0) {
        ui_note(root, "Belum ada paket. Tambahkan dari menu petugas.");
    } else {
        tile(root, 0, 1);
    }
    for (int i = 1; i < n; ) {
        if (i + 1 < n) {
            lv_obj_t *row = ui_box(root);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            tile(row, i, 0);
            tile(row, i + 1, 0);
            i += 2;
        } else {
            tile(root, i, 1);
            i += 1;
        }
    }
    ui_note(root, "Pastikan wadah bersih dan tutupnya sudah dibuka.");
}

static lv_obj_t *qr_label;
static lv_obj_t *qr_pending;
static lv_obj_t *qr_widget;
static lv_obj_t *qr_img;
static lv_obj_t *qr_status;
static lv_obj_t *qr_frame;
static bool qr_drawn;
static bool qr_paid_sent;
static int qr_half;

static void qr_apply_paid(void)
{
    if (qr_paid_sent) {
        return;
    }
    qr_paid_sent = true;
    kiosk.paid_cash = 0;
    kiosk.payment_verified = 1;
    tx_commit(INS_TX_PAID);
    go(SCR_RINSE_READY);
}

static void qr_paint(lv_timer_t *timer)
{
    lv_timer_delete(timer);
    lv_obj_t *qr = qr_pending;
    qr_pending = NULL;
    if (!qr || g_screen != SCR_QRIS || !lv_obj_is_valid(qr)) {
        ui_mark("qris skip");
        return;
    }
    if (lv_canvas_get_draw_buf(qr) == NULL) {
        ui_mark("qris nobuf");
        return;
    }
    ui_mark("qris draw");
    lv_result_t qres = lv_qrcode_update(qr, kiosk.qr_text, (uint32_t)strlen(kiosk.qr_text));
    ui_mark(qres == LV_RESULT_OK ? "qris ok" : "qris fail");
    if (qres != LV_RESULT_OK && qr_status) {
        lv_label_set_text(qr_status, "QR dari server tidak dapat digambar.");
    }
}

static void qr_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    insaf_qr_phase_t phase = insaf_qris_phase();
    if (phase == INSAF_QR_PAID) {
        qr_apply_paid();
        return;
    }
    if (qr_status) {
        char msg[160];
        insaf_qris_message(msg, sizeof msg);
        lv_label_set_text(qr_status, msg);
        lv_obj_set_style_text_color(qr_status, phase == INSAF_QR_FAIL ? COL_BAD : COL_MUTED, 0);
    }
    if ((phase == INSAF_QR_READY || phase == INSAF_QR_PAID) && !qr_drawn && qr_frame && qr_pending == NULL) {
        char oid[40];
        insaf_qris_order(oid, sizeof oid);
        if (oid[0]) {
            snprintf(kiosk.order, sizeof kiosk.order, "%s", oid);
            snprintf(current_tx.order_id, sizeof current_tx.order_id, "%s", oid);
        }
        const lv_image_dsc_t *img = insaf_qris_image();
        const char *qr_file = insaf_qris_file_src();
        if (img && img->data && qr_img) {
            qr_drawn = true;
            if (img->data_size) {
                esp_cache_msync((void *)img->data, img->data_size,
                                ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_DATA |
                                    ESP_CACHE_MSYNC_FLAG_UNALIGNED);
            }
            lv_image_set_antialias(qr_img, false);
            lv_image_set_inner_align(qr_img, LV_IMAGE_ALIGN_CENTER);
            lv_obj_set_size(qr_img, img->header.w, img->header.h);
            if (qr_frame) {
                lv_obj_set_width(qr_frame, img->header.w + ui_u(32));
                lv_obj_set_height(qr_frame, LV_SIZE_CONTENT);
            }
            lv_image_set_src(qr_img, img);
            lv_obj_remove_flag(qr_img, LV_OBJ_FLAG_HIDDEN);
            if (qr_widget) {
                lv_obj_add_flag(qr_widget, LV_OBJ_FLAG_HIDDEN);
            }
            lv_obj_remove_flag(qr_frame, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(qr_img);
            ui_mark("qris img mem");
        } else if (qr_file && qr_img) {
            qr_drawn = true;
            lv_image_set_src(qr_img, qr_file);
            lv_obj_remove_flag(qr_img, LV_OBJ_FLAG_HIDDEN);
            if (qr_widget) {
                lv_obj_add_flag(qr_widget, LV_OBJ_FLAG_HIDDEN);
            }
            lv_obj_remove_flag(qr_frame, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(qr_img);
            ui_mark("qris img file");
        } else if (qr_widget && insaf_qris_copy_qr(kiosk.qr_text, sizeof kiosk.qr_text)) {
            qr_drawn = true;
            qr_pending = qr_widget;
            lv_obj_remove_flag(qr_widget, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(qr_frame, LV_OBJ_FLAG_HIDDEN);
            lv_timer_create(qr_paint, 30, NULL);
        } else if (qr_status) {
            lv_label_set_text(qr_status, "QR dari server terlalu panjang.");
        }
    }
    qr_half++;
    if (qr_half < 2) {
        return;
    }
    qr_half = 0;
    if (kiosk.qr_sec > 0) {
        kiosk.qr_sec--;
    }
    if (qr_label) {
        char buf[16];
        snprintf(buf, sizeof buf, "%02d:%02d", kiosk.qr_sec / 60, kiosk.qr_sec % 60);
        lv_label_set_text(qr_label, buf);
    }
    if (kiosk.qr_sec <= 0) {
        tx_commit(INS_TX_FAILED);
        go(SCR_PICK);
    }
}

static void show_qris(void)
{
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    back_row(root, 2, "Bayar", SCR_PICK);
    ui_steps(root, 2);
    summary(root, INSAF_QRIS_PROVIDER_ENABLED ? "QRIS" : "QRIS nonaktif");

    lv_obj_t *card = lv_obj_create(root);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, COL_CARD, 0);
    lv_obj_set_style_radius(card, ui_u(48), 0);
    lv_obj_set_style_border_color(card, COL_LINE, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, ui_u(24), 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, ui_u(16), 0);

#if INSAF_QRIS_PROVIDER_ENABLED
    kiosk.qr_text[0] = '\0';
    qr_drawn = false;
    qr_paid_sent = false;
    qr_half = 0;
    qr_pending = NULL;
    insaf_qris_begin(kiosk.price);

    /* Quiet zone putih di sekitar QR agar mudah di-scan */
    qr_frame = lv_obj_create(card);
    lv_obj_remove_flag(qr_frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(qr_frame, ui_u(480), ui_u(480));
    lv_obj_set_style_bg_color(qr_frame, lv_color_white(), 0);
    lv_obj_set_style_radius(qr_frame, ui_u(24), 0);
    lv_obj_set_style_border_width(qr_frame, 0, 0);
    lv_obj_set_style_shadow_width(qr_frame, 0, 0);
    lv_obj_set_style_pad_all(qr_frame, ui_u(28), 0);
    lv_obj_set_flex_flow(qr_frame, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(qr_frame, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(qr_frame, LV_OBJ_FLAG_HIDDEN);

    const int qr_px = ui_u(420);
    qr_widget = lv_qrcode_create(qr_frame);
    lv_qrcode_set_size(qr_widget, qr_px);
    lv_qrcode_set_dark_color(qr_widget, lv_color_black());
    lv_qrcode_set_light_color(qr_widget, lv_color_white());
    if (lv_canvas_get_draw_buf(qr_widget) == NULL) {
        ui_mark("qris nobuf");
        qr_widget = NULL;
    }
    qr_img = lv_image_create(qr_frame);
    lv_obj_set_size(qr_img, ui_u(420), ui_u(420));
    lv_image_set_inner_align(qr_img, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_add_flag(qr_img, LV_OBJ_FLAG_HIDDEN);
    qr_status = ui_label(card, "Mengambil QR dari server Insaf...", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(qr_status, LV_PCT(100));
    lv_label_set_long_mode(qr_status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(qr_status, LV_TEXT_ALIGN_CENTER, 0);
#else
    ui_label(card, "QRIS belum diaktifkan", FONT_H1, COL_WARN_INK);
    ui_label(card, "Pembayaran QRIS memerlukan backend/provider dan verifikasi callback. QR contoh tidak ditampilkan.", FONT_SMALL, COL_MUTED);
#endif

    char clock[16];
    snprintf(clock, sizeof clock, "%02d:%02d", kiosk.qr_sec / 60, kiosk.qr_sec % 60);
    qr_label = ui_label(card, clock, FONT_PRICE, COL_INK);
    ui_label(card, "Pembayaran dicek otomatis ke server. Jangan ketuk QR.", FONT_LABEL, COL_FAINT);
    ui_set_timer(qr_tick, 500);

    ui_label(root, INSAF_QRIS_PROVIDER_ENABLED ? "Menunggu pembayaran dari server Insaf." : "QRIS nonaktif. Pilih pembayaran tunai ke petugas.", FONT_SMALL, COL_BLUE);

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
    lv_obj_set_height(banner, LV_SIZE_CONTENT);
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
            kiosk.rinse_left = (int)(app_settings.rinse_seconds ? app_settings.rinse_seconds : 10);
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
        lv_arc_set_value(rinse_arc, (int)((((app_settings.rinse_seconds ? app_settings.rinse_seconds : 10) - (uint16_t)kiosk.rinse_left) * 100U) / (app_settings.rinse_seconds ? app_settings.rinse_seconds : 10)));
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
    lv_arc_set_value(rinse_arc, (int)((((app_settings.rinse_seconds ? app_settings.rinse_seconds : 10) - (uint16_t)kiosk.rinse_left) * 100U) / (app_settings.rinse_seconds ? app_settings.rinse_seconds : 10)));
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
    static uint32_t disconnected_since = 0;
    const mesin_status_t *ms = mesin_get();
    if (!ms->linked) {
        if (!disconnected_since) disconnected_since = millis();
        if ((uint32_t)(millis() - disconnected_since) > 5000UL) {
            mesin_send_stop();
            snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err, "C3 putus saat isi. Perlu pemeriksaan/refund.");
            tx_commit(INS_TX_REFUND_REVIEW);
            go(SCR_DONE);
            disconnected_since = 0;
            return;
        }
    } else {
        disconnected_since = 0;
    }
    int from_c3 = kiosk.fill_base_tenths + ml_to_tenths(ms->ml);
    if (from_c3 > kiosk.filled_tenths) {
        kiosk.filled_tenths = from_c3;
        tx_commit(INS_TX_DISPENSING);
    }
    if (kiosk.filled_tenths > kiosk.target_tenths) {
        kiosk.filled_tenths = kiosk.target_tenths;
    }
    if (strcmp(ms->state, "error") == 0) {
        snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err, "%s",
                 ms->msg[0] ? ms->msg : "Pengeluaran gagal");
        tx_commit(INS_TX_REFUND_REVIEW);
        go(SCR_DONE);
        return;
    }
    if (strcmp(ms->state, "done") == 0) {
        if (kiosk.filled_tenths >= kiosk.target_tenths) {
            tx_commit(INS_TX_DONE);
        } else {
            snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
                     "C3 selesai sebelum target volume. Perlu pemeriksaan/refund.");
            tx_commit(INS_TX_REFUND_REVIEW);
        }
        go(SCR_DONE);
        return;
    }
    if (kiosk.filled_tenths >= kiosk.target_tenths && strcmp(ms->state, "running") == 0) {
        (void)mesin_send_stop();
        snprintf(kiosk.mesin_err, sizeof kiosk.mesin_err,
                 "Target terukur tetapi C3 belum mengonfirmasi state done. Perlu pemeriksaan.");
        tx_commit(INS_TX_REFUND_REVIEW);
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
        tx_commit(INS_TX_DONE);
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
    if (err && current_tx.state != INS_TX_REFUND_REVIEW) tx_commit(INS_TX_FAILED);
    ui_liter(liters, sizeof liters, kiosk.filled_tenths);
    if (err) {
        snprintf(head, sizeof head, "Terhenti — #f43f5e %s L#", liters);
    } else {
        snprintf(head, sizeof head, "Selesai! #2563eb %s L# terisi", liters);
    }
    ui_money(money, sizeof money, kiosk.price);
    char line_pkg[48];
    pkg_line(line_pkg, sizeof line_pkg);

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
             "%s\n"
             "TOTAL  %s\n"
             "Bayar  %s\n"
             "----------------\n"
             "Terima kasih",
             kiosk.who, line_pkg, money, kiosk.paid_cash ? "TUNAI (PIN petugas)" : "BELUM DITENTUKAN");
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

static lv_obj_t *staff_pin_label;
static lv_obj_t *staff_auth_status;
static char staff_pin[9];
static char staff_first_pin[9];
static uint8_t staff_pin_len;
static uint8_t staff_auth_stage;
static char staff_auth_username[16] = "admin";
static char staff_auth_usernames[6][16];
static void staff_pin_refresh(void);

static void staff_dropdown_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    uint16_t sel = lv_dropdown_get_selected(lv_event_get_target(e));
    if (sel >= 6 || !staff_auth_usernames[sel][0]) return;
    snprintf(staff_auth_username, sizeof staff_auth_username, "%s", staff_auth_usernames[sel]);
    memset(staff_pin, 0, sizeof staff_pin);
    staff_pin_len = 0;
    staff_pin_refresh();
    if (staff_auth_status) lv_label_set_text(staff_auth_status, "Masukkan PIN akun yang dipilih.");
}

static void staff_pin_refresh(void)
{
    char mask[10];
    for (uint8_t i = 0; i < staff_pin_len; ++i) mask[i] = '*';
    mask[staff_pin_len] = '\0';
    if (staff_pin_label) lv_label_set_text(staff_pin_label, mask[0] ? mask : "Belum diisi");
}

static void staff_auth_key_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    intptr_t key = (intptr_t)lv_event_get_user_data(e);
    if (key >= 0 && key <= 9) {
        if (staff_pin_len < 8) {
            staff_pin[staff_pin_len++] = (char)('0' + key);
            staff_pin[staff_pin_len] = '\0';
            staff_pin_refresh();
        }
        return;
    }
    if (key == 10) { // clear
        memset(staff_pin, 0, sizeof(staff_pin));
        staff_pin_len = 0;
        staff_pin_refresh();
        return;
    }
    if (key == 11) { // backspace
        if (staff_pin_len) staff_pin[--staff_pin_len] = '\0';
        staff_pin_refresh();
        return;
    }
    if (key != 12) return;

    if (staff_pin_len < 6) {
        lv_label_set_text(staff_auth_status, "PIN minimal 6 digit.");
        return;
    }

    if (staff_auth_stage == 0 && !ins_auth_is_configured()) {
        memcpy(staff_first_pin, staff_pin, sizeof(staff_first_pin));
        staff_auth_stage = 1;
        memset(staff_pin, 0, sizeof(staff_pin));
        staff_pin_len = 0;
        lv_label_set_text(staff_auth_status, "Ulangi PIN untuk konfirmasi.");
        staff_pin_refresh();
        return;
    }

    if (staff_auth_stage == 1 && !ins_auth_is_configured()) {
        if (strcmp(staff_first_pin, staff_pin) != 0) {
            staff_auth_stage = 0;
            memset(staff_first_pin, 0, sizeof(staff_first_pin));
            memset(staff_pin, 0, sizeof(staff_pin));
            staff_pin_len = 0;
            lv_label_set_text(staff_auth_status, "PIN tidak sama. Masukkan PIN baru.");
            staff_pin_refresh();
            return;
        }
        if (!ins_auth_set_pin(staff_pin) || ins_auth_verify_pin(staff_pin) != INS_AUTH_OK) {
            lv_label_set_text(staff_auth_status, "Gagal menyimpan PIN. Periksa NVS.");
            return;
        }
        memset(staff_first_pin, 0, sizeof(staff_first_pin));
        memset(staff_pin, 0, sizeof(staff_pin));
        staff_pin_len = 0;
        staff_auth_stage = 0;
        go(staff_auth_return);
        return;
    }

    ins_auth_result_t result = (strcmp(staff_auth_username, "admin") == 0)
        ? ins_auth_verify_pin(staff_pin)
        : ins_user_verify(staff_auth_username, staff_pin);
    memset(staff_pin, 0, sizeof(staff_pin));
    staff_pin_len = 0;
    staff_pin_refresh();
    if (result == INS_AUTH_OK) {
        go(staff_auth_return);
    } else if (result == INS_AUTH_LOCKED) {
        lv_label_set_text(staff_auth_status, "Akses terkunci 30 detik. Coba kembali nanti.");
    } else if (result == INS_AUTH_STORAGE_ERROR) {
        lv_label_set_text(staff_auth_status, "Kesalahan penyimpanan PIN. Hubungi teknisi.");
    } else {
        lv_label_set_text(staff_auth_status, "PIN salah. Silakan coba lagi.");
    }
}

static void staff_auth_button(lv_obj_t *grid, const char *label, intptr_t key)
{
    lv_obj_t *b = ui_btn(grid, label, COL_CARD, COL_INK);
    lv_obj_set_width(b, LV_PCT(31));
    lv_obj_set_height(b, ui_u(112));
    lv_obj_add_event_cb(b, staff_auth_key_cb, LV_EVENT_CLICKED, (void *)key);
}

static void show_staff_auth(void)
{
    memset(staff_pin, 0, sizeof(staff_pin));
    memset(staff_first_pin, 0, sizeof(staff_first_pin));
    staff_pin_len = 0;
    staff_auth_stage = 0;
    snprintf(staff_auth_username, sizeof(staff_auth_username), "admin");
    lv_obj_t *root = ui_root(COL_BG);
    ui_bar(root, "INSAF AIR", COL_BLUE);
    ui_h1(root, ins_auth_is_configured() ? "Login Pengelola" : "Buat PIN Administrator");
    ui_note(root, ins_auth_is_configured()
        ? "Pilih akun petugas, lalu masukkan PIN masing-masing."
        : "Pengaturan pertama kali. Buat PIN 6 sampai 8 digit, lalu konfirmasi. Lakukan saat perangkat berada dalam pengawasan pemilik.");
    if (ins_auth_is_configured()) {
        char options[220];
        size_t used = 0;
        memset(staff_auth_usernames, 0, sizeof staff_auth_usernames);
        snprintf(staff_auth_usernames[0], sizeof staff_auth_usernames[0], "admin");
        int wrote = snprintf(options, sizeof options, "Administrator");
        if (wrote > 0) used = (size_t)wrote;
        uint8_t nacc = 1;
        for (uint8_t i = 0; i < 5 && nacc < 6; ++i) {
            ins_user_t user;
            if (!ins_user_read(i, &user) || !user.enabled) continue;
            char safe[24];
            snprintf(safe, sizeof safe, "%s", user.display_name[0] ? user.display_name : user.username);
            for (char *p = safe; *p; ++p) {
                if (*p == '\n' || *p == '\r') *p = ' ';
            }
            wrote = snprintf(options + used, sizeof options - used, "\n%s", safe);
            if (wrote < 0 || (size_t)wrote >= sizeof options - used) break;
            used += (size_t)wrote;
            snprintf(staff_auth_usernames[nacc], sizeof staff_auth_usernames[nacc], "%s", user.username);
            nacc++;
        }
        lv_obj_t *dd = lv_dropdown_create(root);
        lv_obj_set_width(dd, LV_PCT(100));
        lv_obj_set_height(dd, ui_u(88));
        lv_dropdown_set_options(dd, options);
        lv_dropdown_set_selected(dd, 0);
        lv_dropdown_set_symbol(dd, NULL);
        lv_obj_set_style_text_font(dd, ui_font(FONT_BODY), LV_PART_MAIN);
        lv_obj_set_style_text_color(dd, COL_INK, LV_PART_MAIN);
        lv_obj_t *list = lv_dropdown_get_list(dd);
        if (list) {
            lv_obj_set_style_text_font(list, ui_font(FONT_BODY), LV_PART_MAIN);
            lv_obj_set_style_text_color(list, COL_INK, LV_PART_MAIN);
        }
        lv_obj_add_event_cb(dd, staff_dropdown_cb, LV_EVENT_VALUE_CHANGED, NULL);
    }
    lv_obj_t *pinbox = ui_box(root);
    lv_obj_set_style_bg_color(pinbox, COL_CARD, 0);
    lv_obj_set_style_bg_opa(pinbox, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pinbox, ui_u(32), 0);
    lv_obj_set_style_pad_all(pinbox, ui_u(24), 0);
    staff_pin_label = ui_label(pinbox, "Belum diisi", FONT_H1, COL_INK);
    lv_obj_set_width(staff_pin_label, LV_PCT(100));
    lv_obj_set_style_text_align(staff_pin_label, LV_TEXT_ALIGN_CENTER, 0);
    staff_auth_status = ui_label(root, "PIN harus 6 sampai 8 digit.", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(staff_auth_status, LV_PCT(100));
    lv_obj_set_style_text_align(staff_auth_status, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *grid = ui_box(root);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(grid, ui_u(10), 0);
    lv_obj_set_style_pad_row(grid, ui_u(10), 0);
    staff_auth_button(grid, "1", 1); staff_auth_button(grid, "2", 2); staff_auth_button(grid, "3", 3);
    staff_auth_button(grid, "4", 4); staff_auth_button(grid, "5", 5); staff_auth_button(grid, "6", 6);
    staff_auth_button(grid, "7", 7); staff_auth_button(grid, "8", 8); staff_auth_button(grid, "9", 9);
    staff_auth_button(grid, "Clear", 10); staff_auth_button(grid, "0", 0); staff_auth_button(grid, "Delete", 11);
    lv_obj_t *submit = ui_btn(root, ins_auth_is_configured() ? "Masuk" : "Lanjutkan", COL_BLUE, lv_color_white());
    lv_obj_add_event_cb(submit, staff_auth_key_cb, LV_EVENT_CLICKED, (void *)12);
    lv_obj_t *cancel = ui_btn(root, "Kembali", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(cancel, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_IDLE);
}

static void staff_exit_cb(lv_event_t *e)
{
    (void)e;
    ins_auth_logout();
    go(SCR_IDLE);
}

static void show_staff(void)
{
    if (!ins_auth_is_unlocked()) {
        show_staff_auth();
        return;
    }
    char who[48];
    snprintf(who, sizeof who, "%s aktif", ins_auth_display_name());
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ui_bar(root, who, COL_OK);
    ui_h1(root, "Menu #2563eb petugas#");

    lv_obj_t *kpi = ui_box(root);
    lv_obj_set_flex_flow(kpi, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(kpi, ui_u(12), 0);
    lv_obj_set_style_pad_row(kpi, ui_u(12), 0);
    const char *kh[] = {"TRANSAKSI", "LITER", "QRIS", "TUNAI"};
    char stats[4][24] = {{0}};
    uint32_t total_ml=0, total_cash=0; uint8_t total_count=ins_tx_count();
    for(uint8_t i=0;i<total_count;i++) { ins_transaction_t tx; if(ins_tx_read_latest(i,&tx)) { if(tx.state==INS_TX_DONE || tx.state==INS_TX_DISPENSING || tx.state==INS_TX_REFUND_REVIEW) total_ml += tx.delivered_ml; if(tx.state==INS_TX_DONE || tx.state==INS_TX_DISPENSING || tx.state==INS_TX_REFUND_REVIEW) total_cash += tx.amount; } }
    snprintf(stats[0],sizeof(stats[0]),"%u",(unsigned)total_count);
    snprintf(stats[1],sizeof(stats[1]),"%lu L",(unsigned long)(total_ml/1000));
    snprintf(stats[2],sizeof(stats[2]), INSAF_QRIS_PROVIDER_ENABLED ? "Aktif" : "Mati");
    snprintf(stats[3],sizeof(stats[3]),"Rp %lu",(unsigned long)total_cash);
    const char *kv[] = {stats[0],stats[1],stats[2],stats[3]};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *cell = lv_obj_create(kpi);
        lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_width(cell, LV_PCT(48));
        lv_obj_set_height(cell, 128);
        lv_obj_set_style_bg_color(cell, COL_CARD, 0);
        lv_obj_set_style_radius(cell, ui_u(28), 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_shadow_width(cell, 0, 0);
        lv_obj_set_style_pad_all(cell, 14, 0);
        lv_obj_set_style_pad_row(cell, 8, 0);
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ui_label(cell, kh[i], FONT_LABEL, COL_FAINT);
        lv_obj_t *b = ui_label(cell, kv[i], FONT_BODY, COL_INK);
        lv_obj_set_width(b, LV_PCT(100));
        lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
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
            snprintf(val, sizeof val, "%s", mesin_is_ready() ? "Siap" : "Terhubung");
        } else {
            snprintf(sub, sizeof sub, "Cek kabel UART GPIO%d/GPIO%d", PIN_C3_TX, PIN_C3_RX);
            snprintf(val, sizeof val, "Putus");
        }
        menu_row(root, "ESP32-C3 mesin", sub, val, ms->linked ? COL_OK_INK : COL_BAD);
    }
    {
        char sub[96];
        const char *val = "Periksa";
        lv_color_t col = COL_WARN_INK;
        if (ins_ad_board_ready()) {
            snprintf(sub, sizeof sub, "FAT ffat, %d berkas gambar, bebas %lu KB",
                     ins_ad_board_file_count(), (unsigned long)ins_ad_board_free_kb());
            val = "Siap";
            col = COL_OK_INK;
        } else {
            snprintf(sub, sizeof sub, "Penyimpanan iklan belum terpasang");
        }
        menu_row(root, "Iklan standby", sub, val, col);
    }
    menu_row(root, "Printer", "Belum dipasang", "Tidak ada", COL_BAD);
    menu_row(root, "Antrean sinkron", "Transaksi saat offline", "0 tertunda", COL_OK_INK);
    /* Harga, akun, iklan, riwayat, dan laporan diurus server (app.insaf.id). */
    {
        char wifi_sub[72];
        const char *wifi_val = "Atur";
        lv_color_t wifi_col = COL_BLUE;
        if (net_state() == NET_CONNECTED) {
            snprintf(wifi_sub, sizeof wifi_sub, "Terhubung %s / %s", net_ssid_active(), net_ip());
            wifi_val = "Online";
            wifi_col = COL_OK_INK;
        } else if (net_saved_ssid()[0]) {
            snprintf(wifi_sub, sizeof wifi_sub, "Tersimpan: %s", net_saved_ssid());
        } else {
            snprintf(wifi_sub, sizeof wifi_sub, "Pindai jaringan dan isi sandi");
        }
        lv_obj_t *wifi_row = menu_row(root, "Koneksi WiFi", wifi_sub, wifi_val, wifi_col);
        lv_obj_add_flag(wifi_row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(wifi_row, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_WIFI);
        char insaf_sub[72];
        const char *insaf_val = "Atur";
        lv_color_t insaf_col = COL_BLUE;
        if (insaf_logged_in()) {
            snprintf(insaf_sub, sizeof insaf_sub, "%s · %s", insaf_user_name(), insaf_device_id());
            insaf_val = "Masuk";
            insaf_col = COL_OK_INK;
        } else {
            snprintf(insaf_sub, sizeof insaf_sub, "ID mesin dan akun petugas app.insaf.id");
        }
        lv_obj_t *insaf_row = menu_row(root, "Akun Insaf", insaf_sub, insaf_val, insaf_col);
        lv_obj_add_flag(insaf_row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(insaf_row, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_INSAF);
    }
    if (ins_auth_can_maintenance()) {
        lv_obj_t *care = menu_row(root, "Perawatan", "Uji pompa, katup, dan bilas", "Buka", COL_BLUE);
        lv_obj_add_flag(care, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(care, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_DOWN);
    }
    if (ins_auth_can_maintenance()) {
        lv_obj_t *diag = menu_row(root, "Diagnostik sistem", "Koneksi mesin, journal, memori, uptime", "Buka", COL_BLUE);
        lv_obj_add_flag(diag, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(diag, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_DIAGNOSTICS);
    }

    lv_obj_t *grow = ui_box(root);
    lv_obj_set_flex_grow(grow, 1);
    lv_obj_t *row = ui_box(root);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    lv_obj_t *out = ui_btn(row, "Ganti petugas", COL_CARD, COL_INK2);
    lv_obj_set_width(out, LV_PCT(48));
    lv_obj_add_event_cb(out, staff_exit_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *back = ui_btn(row, "Ke pelanggan", COL_CARD, COL_INK2);
    lv_obj_set_width(back, LV_PCT(48));
    lv_obj_add_event_cb(back, staff_exit_cb, LV_EVENT_CLICKED, NULL);
}

/* ---------- User management (administrator only) ---------- */
static lv_obj_t *users_username_ta, *users_name_ta, *users_pin_ta, *users_role_dd;
static lv_obj_t *users_status_label;
static char users_disable_names[5][16];
static char users_notice[96];
static ins_user_t users_selected;
static void kb_case_toggle_cb(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_target(e);
    uint32_t id = lv_buttonmatrix_get_selected_button(kb);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE) {
        return;
    }
    const char *txt = lv_buttonmatrix_get_button_text(kb, id);
    if (!txt) {
        return;
    }
    if (strcmp(txt, LV_SYMBOL_KEYBOARD) != 0 && strcmp(txt, LV_SYMBOL_CLOSE) != 0) {
        return;
    }
    lv_keyboard_mode_t mode = lv_keyboard_get_mode(kb);
    if (mode == LV_KEYBOARD_MODE_NUMBER) {
        return;
    }
    lv_keyboard_set_mode(kb, mode == LV_KEYBOARD_MODE_TEXT_UPPER
        ? LV_KEYBOARD_MODE_TEXT_LOWER
        : LV_KEYBOARD_MODE_TEXT_UPPER);
    lv_event_stop_processing(e);
}

static void users_textarea_focus_cb(lv_event_t *e) {
    lv_obj_t *ta = lv_event_get_target(e);
    lv_obj_t *kb = (lv_obj_t *)lv_event_get_user_data(e);
    if (!kb) return;
    lv_keyboard_set_textarea(kb, ta);
    lv_keyboard_set_mode(kb, ta == users_pin_ta ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
}
static void copy_trim(char *dst, size_t n, const char *src)
{
    while (src && (*src == ' ' || *src == '\t')) {
        src++;
    }
    size_t len = src ? strlen(src) : 0;
    while (len && (src[len - 1] == ' ' || src[len - 1] == '\t')) {
        len--;
    }
    if (len >= n) {
        len = n - 1;
    }
    if (len && src) {
        memcpy(dst, src, len);
    }
    dst[len] = '\0';
}

static bool username_chars_ok(const char *s)
{
    size_t n = strlen(s);
    if (n < 3 || n > 15) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

static void users_create_cb(lv_event_t *e) {
    LV_UNUSED(e);
    if (!users_status_label) return;
    if (!ins_auth_can_manage_users()) {
        lv_label_set_text(users_status_label, "Sesi admin habis. Masuk lagi sebagai administrator.");
        return;
    }
    char username[16], display[24], pin[9];
    copy_trim(username, sizeof username, lv_textarea_get_text(users_username_ta));
    copy_trim(display, sizeof display, lv_textarea_get_text(users_name_ta));
    copy_trim(pin, sizeof pin, lv_textarea_get_text(users_pin_ta));
    if (!username[0] || !display[0] || !pin[0]) {
        lv_label_set_text(users_status_label, "Username, nama, dan PIN wajib diisi.");
        return;
    }
    if (!username_chars_ok(username) || strcmp(username, "admin") == 0) {
        lv_label_set_text(users_status_label, "Username 3 sampai 15 huruf atau angka, tanpa spasi. Jangan pakai admin.");
        return;
    }
    size_t pn = strlen(pin);
    bool pin_digit = pn >= 6 && pn <= 8;
    for (size_t i = 0; pin_digit && i < pn; i++) {
        if (pin[i] < '0' || pin[i] > '9') pin_digit = false;
    }
    if (!pin_digit) {
        lv_label_set_text(users_status_label, "PIN harus 6 sampai 8 angka. PIN 4 angka tidak diterima.");
        return;
    }
    uint16_t role_idx = lv_dropdown_get_selected(users_role_dd);
    ins_role_t role = role_idx == 0 ? INS_ROLE_OPERATOR : INS_ROLE_TECHNICIAN;
    bool ok = ins_user_create(username, display, role, pin);
    if (!ok) {
        lv_label_set_text(users_status_label, "Gagal menyimpan. Username sudah ada atau memori penuh.");
        ESP_LOGI(TAG_UI, "buat akun gagal user=%s pin_len=%u", username, (unsigned)pn);
        return;
    }
    snprintf(users_notice, sizeof users_notice, "Akun %s berhasil dibuat.", username);
    ui_show(SCR_USERS);
}
static lv_obj_t *users_shade(void)
{
    lv_obj_t *dim = lv_obj_create(ui_current());
    lv_obj_add_flag(dim, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(dim, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dim, lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL));
    lv_obj_set_pos(dim, 0, 0);
    lv_obj_set_style_bg_color(dim, COL_NIGHT, 0);
    lv_obj_set_style_bg_opa(dim, LV_OPA_50, 0);
    lv_obj_set_style_border_width(dim, 0, 0);
    lv_obj_set_style_radius(dim, 0, 0);
    lv_obj_set_style_shadow_width(dim, 0, 0);
    return dim;
}

static lv_obj_t *users_sheet(lv_obj_t *dim)
{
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
    lv_obj_set_style_pad_row(card, ui_u(16), 0);
    return card;
}

static void users_sheet_line(lv_obj_t *card, const char *text, lv_color_t color)
{
    lv_obj_t *lab = ui_label(card, text, FONT_BODY, color);
    lv_obj_set_width(lab, LV_PCT(100));
    lv_label_set_long_mode(lab, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(lab, LV_TEXT_ALIGN_CENTER, 0);
}

static void users_close_popup(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    lv_obj_t *dim = (lv_obj_t *)lv_event_get_user_data(e);
    if (dim) lv_obj_delete_async(dim);
}

static void users_disable_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if (!users_selected.username[0] || !ins_auth_can_manage_users()) return;
    bool ok = ins_user_disable(users_selected.username);
    snprintf(users_notice, sizeof users_notice, ok ? "Akun %s dihapus." : "Akun %s tidak dapat dihapus.", users_selected.username);
    ui_show(SCR_USERS);
}

static void users_confirm_delete_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if (!users_selected.username[0]) return;
    lv_obj_t *dim = users_shade();
    lv_obj_t *card = users_sheet(dim);
    ui_label(card, "HAPUS AKUN", FONT_LABEL, COL_BAD);
    char question[80];
    const char *who = users_selected.display_name[0] ? users_selected.display_name : users_selected.username;
    snprintf(question, sizeof question, "Hapus akun %s?", who);
    users_sheet_line(card, question, COL_INK);
    users_sheet_line(card, "Akun yang dihapus tidak bisa dipakai untuk masuk.", COL_MUTED);
    lv_obj_t *row = ui_box(card);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    lv_obj_t *no = ui_btn(row, "Tidak", COL_CARD, COL_INK2);
    lv_obj_set_width(no, LV_PCT(42));
    lv_obj_set_height(no, ui_u(100));
    lv_obj_add_event_cb(no, users_close_popup, LV_EVENT_CLICKED, dim);
    lv_obj_t *yes = ui_btn(row, "Ya, hapus", COL_BAD, lv_color_white());
    lv_obj_set_width(yes, LV_PCT(54));
    lv_obj_set_height(yes, ui_u(100));
    lv_obj_add_event_cb(yes, users_disable_cb, LV_EVENT_CLICKED, NULL);
}

static void users_detail_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const char *username = (const char *)lv_event_get_user_data(e);
    if (!username) return;
    bool found = false;
    for (uint8_t i = 0; i < 5; i++) {
        ins_user_t user;
        if (!ins_user_read(i, &user)) continue;
        if (strcmp(user.username, username) == 0) {
            users_selected = user;
            found = true;
            break;
        }
    }
    if (!found) return;
    lv_obj_t *dim = users_shade();
    lv_obj_t *card = users_sheet(dim);
    ui_label(card, "KETERANGAN AKUN", FONT_LABEL, COL_BLUE);
    char line[80];
    snprintf(line, sizeof line, "Username: %s", users_selected.username);
    users_sheet_line(card, line, COL_INK);
    snprintf(line, sizeof line, "Nama: %s", users_selected.display_name);
    users_sheet_line(card, line, COL_INK);
    snprintf(line, sizeof line, "Peran: %s", users_selected.role == INS_ROLE_OPERATOR ? "Operator" : "Teknisi");
    users_sheet_line(card, line, COL_INK);
    users_sheet_line(card, "Status: aktif", COL_OK_INK);
    lv_obj_t *close = ui_btn(card, "Tutup", COL_CARD, COL_INK);
    lv_obj_set_height(close, ui_u(100));
    lv_obj_add_event_cb(close, users_close_popup, LV_EVENT_CLICKED, dim);
    if (strcmp(users_selected.username, ins_auth_username()) != 0) {
        lv_obj_t *del = ui_btn(card, "Hapus akun", COL_BAD, lv_color_white());
        lv_obj_set_height(del, ui_u(100));
        lv_obj_add_event_cb(del, users_confirm_delete_cb, LV_EVENT_CLICKED, NULL);
    }
}
static void users_change_pin_cb(lv_event_t *e) {
    LV_UNUSED(e);
    const char *pin = lv_textarea_get_text(users_pin_ta);
    bool ok = ins_user_change_pin(ins_auth_username(), pin);
        lv_label_set_text(users_status_label, ok ? "PIN akun aktif berhasil diubah." : "Gagal mengubah PIN. Gunakan 6 sampai 8 digit.");
    if (ok) lv_textarea_set_text(users_pin_ta, "");
}
static void show_users(void) {
    if (!ins_auth_can_manage_users()) { staff_auth_return = SCR_USERS; show_staff_auth(); return; }
    lv_obj_t *root = ui_root(COL_BG); lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ui_bar(root, "MANAJEMEN AKUN", COL_BLUE); ui_h1(root, "Pengguna mesin");
    ui_note(root, "Maksimal 5 akun. Username 3 sampai 15 huruf atau angka, tanpa spasi. PIN 6 sampai 8 angka.");
    lv_obj_t *card = lv_obj_create(root);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, COL_CARD, 0);
    lv_obj_set_style_radius(card, ui_u(24), 0);
    lv_obj_set_style_pad_all(card, 16, 0);
    lv_obj_set_style_pad_row(card, 12, 0);
    lv_obj_set_style_border_color(card, COL_LINE, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    ui_label(card, "Buat akun baru", FONT_BODY, COL_INK);
    users_username_ta = lv_textarea_create(card); lv_obj_set_width(users_username_ta, LV_PCT(100)); lv_textarea_set_one_line(users_username_ta, true); lv_textarea_set_max_length(users_username_ta, 15); lv_textarea_set_placeholder_text(users_username_ta, "Username, contoh rina");
    users_name_ta = lv_textarea_create(card); lv_obj_set_width(users_name_ta, LV_PCT(100)); lv_textarea_set_one_line(users_name_ta, true); lv_textarea_set_max_length(users_name_ta, 23); lv_textarea_set_placeholder_text(users_name_ta, "Nama tampilan");
    users_pin_ta = lv_textarea_create(card); lv_obj_set_width(users_pin_ta, LV_PCT(100)); lv_textarea_set_one_line(users_pin_ta, true); lv_textarea_set_password_mode(users_pin_ta, true); lv_textarea_set_max_length(users_pin_ta, 8); lv_textarea_set_placeholder_text(users_pin_ta, "PIN 6 sampai 8 angka");
    users_role_dd = lv_dropdown_create(card); lv_obj_set_width(users_role_dd, LV_PCT(100)); lv_dropdown_set_options(users_role_dd, "Operator\nTeknisi");
    lv_obj_t *create = ui_btn(card, "Buat akun", COL_BLUE, lv_color_white()); lv_obj_set_height(create, ui_u(88)); lv_obj_add_event_cb(create, users_create_cb, LV_EVENT_CLICKED, NULL);
    users_status_label = ui_label(card, users_notice[0] ? users_notice : " ", FONT_SMALL, COL_WARN_INK);
    lv_obj_set_width(users_status_label, LV_PCT(100));
    lv_label_set_long_mode(users_status_label, LV_LABEL_LONG_WRAP);
    users_notice[0] = '\0';
    lv_obj_t *kb = lv_keyboard_create(root); lv_obj_set_size(kb, LV_PCT(100), ui_u(300)); lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(kb, kb_case_toggle_cb, LV_EVENT_VALUE_CHANGED | LV_EVENT_PREPROCESS, NULL);
    lv_obj_add_event_cb(users_username_ta, users_textarea_focus_cb, LV_EVENT_FOCUSED, kb); lv_obj_add_event_cb(users_name_ta, users_textarea_focus_cb, LV_EVENT_FOCUSED, kb); lv_obj_add_event_cb(users_pin_ta, users_textarea_focus_cb, LV_EVENT_FOCUSED, kb);
    if (strcmp(ins_auth_username(), "admin") != 0) { lv_obj_t *change = ui_btn(root, "Ubah PIN akun yang sedang masuk", COL_SOFT, COL_INK); lv_obj_add_event_cb(change, users_change_pin_cb, LV_EVENT_CLICKED, NULL); }
    ui_label(root, "Akun aktif", FONT_BODY, COL_INK);
    uint8_t count = 0;
    for (uint8_t i = 0; i < 5; i++) { ins_user_t user; if (!ins_user_read(i, &user)) continue; snprintf(users_disable_names[count], sizeof(users_disable_names[count]), "%s", user.username);
        char desc[80]; snprintf(desc, sizeof(desc), "%s | %s", user.display_name, user.role == INS_ROLE_OPERATOR ? "Operator" : "Teknisi");
        lv_obj_t *row = menu_row(root, user.username, desc, "Lihat", COL_BLUE); lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(row, users_detail_cb, LV_EVENT_CLICKED, users_disable_names[count]); count++;
    }
    if (!count) ui_note(root, "Belum ada akun tambahan.");
    lv_obj_t *back = ui_btn(root, "Kembali", COL_CARD, COL_INK); lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
}

static void apply_settings_to_packages(void) {
    if (app_settings.package_count > INS_PACKAGE_MAX) app_settings.package_count = INS_PACKAGE_MAX;
}

static lv_obj_t *settings_depot_ta;
static lv_obj_t *settings_kb;
static lv_obj_t *pkg_lab[INS_PACKAGE_MAX];
static lv_obj_t *pkg_ml[INS_PACKAGE_MAX];
static lv_obj_t *pkg_rp[INS_PACKAGE_MAX];
static int pkg_form_n;
static char settings_notice[120];

static bool read_u32(const char *s, uint32_t *out)
{
    if (!s || !s[0] || !out) return false;
    uint32_t v = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return false;
        if (v > 1000000UL) return false;
        v = v * 10U + (uint32_t)(*s - '0');
    }
    *out = v;
    return true;
}

static void settings_collect(void)
{
    if (settings_depot_ta) {
        const char *name = lv_textarea_get_text(settings_depot_ta);
        if (name && name[0]) snprintf(app_settings.depot_name, sizeof app_settings.depot_name, "%s", name);
    }
    int n = pkg_form_n;
    if (n > package_count()) n = package_count();
    for (int i = 0; i < n; i++) {
        if (!pkg_lab[i] || !pkg_ml[i] || !pkg_rp[i]) continue;
        const char *lab = lv_textarea_get_text(pkg_lab[i]);
        if (lab && lab[0]) snprintf(app_settings.package[i].label, sizeof app_settings.package[i].label, "%s", lab);
        uint32_t v = 0;
        if (read_u32(lv_textarea_get_text(pkg_ml[i]), &v)) app_settings.package[i].ml = v;
        if (read_u32(lv_textarea_get_text(pkg_rp[i]), &v)) app_settings.package[i].price = v;
    }
}

static void settings_misc_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    settings_collect();
    intptr_t op = (intptr_t)lv_event_get_user_data(e);
    if (op == 0 && app_settings.rinse_seconds >= 1) app_settings.rinse_seconds--;
    if (op == 1 && app_settings.rinse_seconds < 300) app_settings.rinse_seconds++;
    if (op == 2 && app_settings.brightness >= 5) app_settings.brightness -= 5;
    if (op == 3 && app_settings.brightness <= 95) app_settings.brightness += 5;
    ui_show(SCR_SETTINGS);
}
static void settings_field_focus_cb(lv_event_t *e);

static void settings_bind_field(lv_obj_t *ta, int numeric)
{
    /* Jangan masuk grup fokus. Kalau tidak, layar baru langsung membuka keypad di belakang kartu. */
    lv_group_remove_obj(ta);
    lv_obj_clear_flag(ta, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_clear_state(ta, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(ta, settings_field_focus_cb, LV_EVENT_CLICKED, (void *)(intptr_t)numeric);
}

static void settings_field_focus_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || !settings_kb) return;
    int numeric = (int)(intptr_t)lv_event_get_user_data(e);
    lv_keyboard_set_mode(settings_kb, numeric ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(settings_kb, lv_event_get_target(e));
    lv_obj_clear_flag(settings_kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(settings_kb);
}
static void settings_kb_ready_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_READY && code != LV_EVENT_CANCEL) return;
    if (settings_kb) {
        lv_keyboard_set_textarea(settings_kb, NULL);
        lv_obj_add_flag(settings_kb, LV_OBJ_FLAG_HIDDEN);
    }
}
static void settings_add_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    settings_collect();
    if (app_settings.package_count >= INS_PACKAGE_MAX) {
        snprintf(settings_notice, sizeof settings_notice, "Maksimal 6 paket.");
        ui_show(SCR_SETTINGS);
        return;
    }
    int i = app_settings.package_count++;
    snprintf(app_settings.package[i].label, sizeof app_settings.package[i].label, "Ukuran baru");
    app_settings.package[i].ml = 1000;
    app_settings.package[i].price = 1000;
    settings_notice[0] = '\0';
    ui_show(SCR_SETTINGS);
}
static void settings_remove_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    settings_collect();
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= package_count()) return;
    for (int i = idx; i < package_count() - 1; i++) app_settings.package[i] = app_settings.package[i + 1];
    app_settings.package_count--;
    settings_notice[0] = '\0';
    ui_show(SCR_SETTINGS);
}
static void settings_cancel_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    (void)ins_settings_load(&app_settings);
    settings_notice[0] = '\0';
    ui_show(SCR_STAFF);
}
static void settings_save_cb(lv_event_t *e) {
    LV_UNUSED(e);
    settings_collect();
    if (!ins_settings_save(&app_settings)) {
        snprintf(settings_notice, sizeof settings_notice, "Gagal simpan. Nama wajib. Volume 50 sampai 20000 ml. Harga sampai Rp 1000000.");
        ESP_LOGE(TAG_UI, "Simpan pengaturan gagal");
        ui_show(SCR_SETTINGS);
        return;
    }
    settings_notice[0] = '\0';
    ui_show(SCR_STAFF);
}

static void show_settings(void) {
    if(!ins_auth_can_manage_settings()) { staff_auth_return=SCR_SETTINGS; show_staff_auth(); return; }
    lv_obj_t *root=ui_root(COL_BG); lv_obj_add_flag(root,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root,LV_DIR_VER); ui_bar(root,"PENGATURAN",COL_BLUE); ui_h1(root,"Paket & harga");
    ui_note(root,"Maksimal 6 paket. Isi nama, mililiter, dan harga. Tambah atau hapus paket, lalu simpan.");
    if (settings_notice[0]) ui_note(root, settings_notice);
    lv_obj_t *depot_card = lv_obj_create(root); lv_obj_set_width(depot_card, LV_PCT(100)); lv_obj_set_height(depot_card, ui_u(150)); lv_obj_set_style_bg_color(depot_card, COL_CARD, 0); lv_obj_set_style_radius(depot_card, ui_u(22), 0); lv_obj_set_style_pad_all(depot_card, ui_u(14), 0); lv_obj_set_style_border_color(depot_card, COL_LINE, 0);
    ui_label(depot_card, "Nama depo", FONT_BODY, COL_INK);
    settings_depot_ta = lv_textarea_create(depot_card); lv_obj_set_size(settings_depot_ta, LV_PCT(100), ui_u(62)); lv_textarea_set_one_line(settings_depot_ta, true); lv_textarea_set_max_length(settings_depot_ta, 39); lv_textarea_set_text(settings_depot_ta, app_settings.depot_name); lv_obj_align(settings_depot_ta, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    settings_bind_field(settings_depot_ta, 0);
    settings_kb = NULL;
    char misc[80]; snprintf(misc, sizeof(misc), "Durasi bilas: %u detik", (unsigned)app_settings.rinse_seconds); ui_label(root, misc, FONT_BODY, COL_INK);
    lv_obj_t *rinse_row = ui_box(root); lv_obj_set_flex_flow(rinse_row, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(rinse_row, ui_u(12), 0);
    lv_obj_t *rminus = ui_btn(rinse_row, "Bilas -1s", COL_SOFT, COL_INK); lv_obj_add_event_cb(rminus, settings_misc_cb, LV_EVENT_CLICKED, (void *)(intptr_t)0);
    lv_obj_t *rplus = ui_btn(rinse_row, "Bilas +1s", COL_BLUE, lv_color_white()); lv_obj_add_event_cb(rplus, settings_misc_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    snprintf(misc, sizeof(misc), "Kecerahan: %u%%", (unsigned)app_settings.brightness); ui_label(root, misc, FONT_BODY, COL_INK);
    ui_note(root, "Nilai kecerahan tersimpan. Penerapan dimming hardware memerlukan API backlight yang sesuai dengan revisi board.");
    lv_obj_t *bright_row = ui_box(root); lv_obj_set_flex_flow(bright_row, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(bright_row, ui_u(12), 0);
    lv_obj_t *bminus = ui_btn(bright_row, "Terang -5%", COL_SOFT, COL_INK); lv_obj_add_event_cb(bminus, settings_misc_cb, LV_EVENT_CLICKED, (void *)(intptr_t)2);
    lv_obj_t *bplus = ui_btn(bright_row, "Terang +5%", COL_BLUE, lv_color_white()); lv_obj_add_event_cb(bplus, settings_misc_cb, LV_EVENT_CLICKED, (void *)(intptr_t)3);
    memset(pkg_lab, 0, sizeof pkg_lab);
    memset(pkg_ml, 0, sizeof pkg_ml);
    memset(pkg_rp, 0, sizeof pkg_rp);
    pkg_form_n = package_count();
    if (pkg_form_n <= 0) ui_note(root, "Belum ada paket. Ketuk Tambah paket.");
    for (int i = 0; i < pkg_form_n; i++) {
        char head[24], ml_buf[16], rp_buf[16];
        snprintf(head, sizeof head, "Paket %d", i + 1);
        snprintf(ml_buf, sizeof ml_buf, "%lu", (unsigned long)app_settings.package[i].ml);
        snprintf(rp_buf, sizeof rp_buf, "%lu", (unsigned long)app_settings.package[i].price);
        lv_obj_t *card = lv_obj_create(root);
        lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_width(card, LV_PCT(100));
        lv_obj_set_height(card, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(card, COL_CARD, 0);
        lv_obj_set_style_radius(card, ui_u(28), 0);
        lv_obj_set_style_border_color(card, COL_LINE, 0);
        lv_obj_set_style_border_width(card, 2, 0);
        lv_obj_set_style_pad_all(card, 16, 0);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(card, 8, 0);
        ui_label(card, head, FONT_LABEL, COL_MUTED);
        ui_label(card, "Nama", FONT_LABEL, COL_MUTED);
        pkg_lab[i] = lv_textarea_create(card);
        lv_obj_set_width(pkg_lab[i], LV_PCT(100));
        lv_textarea_set_one_line(pkg_lab[i], true);
        lv_textarea_set_max_length(pkg_lab[i], 23);
        lv_textarea_set_text(pkg_lab[i], app_settings.package[i].label);
        settings_bind_field(pkg_lab[i], 0);
        ui_label(card, "Volume (ml)", FONT_LABEL, COL_MUTED);
        pkg_ml[i] = lv_textarea_create(card);
        lv_obj_set_width(pkg_ml[i], LV_PCT(100));
        lv_textarea_set_one_line(pkg_ml[i], true);
        lv_textarea_set_max_length(pkg_ml[i], 6);
        lv_textarea_set_accepted_chars(pkg_ml[i], "0123456789");
        lv_textarea_set_text(pkg_ml[i], ml_buf);
        settings_bind_field(pkg_ml[i], 1);
        ui_label(card, "Harga (Rp)", FONT_LABEL, COL_MUTED);
        pkg_rp[i] = lv_textarea_create(card);
        lv_obj_set_width(pkg_rp[i], LV_PCT(100));
        lv_textarea_set_one_line(pkg_rp[i], true);
        lv_textarea_set_max_length(pkg_rp[i], 7);
        lv_textarea_set_accepted_chars(pkg_rp[i], "0123456789");
        lv_textarea_set_text(pkg_rp[i], rp_buf);
        settings_bind_field(pkg_rp[i], 1);
        lv_obj_t *del = ui_btn(card, "Hapus paket", COL_WARN_50, COL_WARN_INK);
        lv_obj_set_height(del, ui_u(88));
        lv_obj_add_event_cb(del, settings_remove_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    if (pkg_form_n < INS_PACKAGE_MAX) {
        lv_obj_t *add = ui_btn(root, "Tambah paket", COL_CARD, COL_INK);
        lv_obj_add_event_cb(add, settings_add_cb, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_t *save=ui_btn(root,"Simpan pengaturan",COL_OK,lv_color_white()); lv_obj_add_event_cb(save,settings_save_cb,LV_EVENT_CLICKED,NULL);
    lv_obj_t *back=ui_btn(root,"Batal",COL_CARD,COL_INK); lv_obj_add_event_cb(back,settings_cancel_cb,LV_EVENT_CLICKED,NULL);
    settings_kb = lv_keyboard_create(ui_current());
    lv_obj_set_size(settings_kb, LV_PCT(100), ui_u(300));
    lv_obj_add_flag(settings_kb, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(settings_kb, LV_ALIGN_BOTTOM_MID, 0, -ui_u(128));
    lv_obj_add_event_cb(settings_kb, settings_kb_ready_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(settings_kb, settings_kb_ready_cb, LV_EVENT_CANCEL, NULL);
    lv_obj_add_event_cb(settings_kb, kb_case_toggle_cb, LV_EVENT_VALUE_CHANGED | LV_EVENT_PREPROCESS, NULL);
}

static void show_history(void) {
    if(!ins_auth_is_unlocked()) { staff_auth_return=SCR_HISTORY; show_staff_auth(); return; }
    lv_obj_t *root=ui_root(COL_BG); lv_obj_add_flag(root,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root,LV_DIR_VER); ui_bar(root,"RIWAYAT",COL_BLUE); ui_h1(root,"Transaksi terakhir");
    uint8_t count=ins_tx_count(); char line[180];
    if(!count) ui_note(root,"Belum ada transaksi tersimpan.");
    for(uint8_t i=0;i<count;i++) {
        ins_transaction_t tx; if(!ins_tx_read_latest(i,&tx)) continue;
        const char *state="Pending"; switch(tx.state) { case INS_TX_PAID: state="Dibayar"; break; case INS_TX_DISPENSING: state="Mengisi"; break; case INS_TX_DONE: state="Selesai"; break; case INS_TX_FAILED: state="Gagal"; break; case INS_TX_REFUND_REVIEW: state="Perlu pemeriksaan"; break; default: break; }
        snprintf(line,sizeof(line),"%s\nRp %lu | %lu/%lu ml | %s",tx.order_id,(unsigned long)tx.amount,(unsigned long)tx.delivered_ml,(unsigned long)tx.target_ml,state);
        lv_obj_t *row=menu_row(root,tx.order_id,line,state,tx.state==INS_TX_DONE?COL_OK_INK:COL_WARN_INK); LV_UNUSED(row);
    }
    lv_obj_t *back=ui_btn(root,"Kembali ke pengelola",COL_CARD,COL_INK); lv_obj_add_event_cb(back,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_STAFF);
}


static void show_report(void) {
    if (!ins_auth_is_unlocked()) { staff_auth_return = SCR_REPORT; show_staff_auth(); return; }
    ins_tx_report_t r;
    if (!ins_tx_report_read(&r)) { ui_note(ui_root(COL_BG), "Laporan tidak dapat dibaca dari penyimpanan."); return; }
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ui_bar(root, "LAPORAN", COL_BLUE); ui_h1(root, "Ringkasan transaksi");
    char line[128];
    snprintf(line, sizeof(line), "Transaksi tersimpan: %u dari maksimal 20", r.total_records);
    menu_row(root, "Cakupan laporan", line, "LOKAL", COL_BLUE);
    snprintf(line, sizeof(line), "Rp %lu", (unsigned long)r.completed_revenue);
    menu_row(root, "Omzet transaksi selesai", "Hanya transaksi berstatus DONE", line, COL_OK_INK);
    snprintf(line, sizeof(line), "%lu liter", (unsigned long)(r.delivered_ml / 1000UL));
    menu_row(root, "Volume tercatat", "Akumulasi DONE dan transaksi perlu review", line, COL_BLUE);
    snprintf(line, sizeof(line), "%u", r.done_count); menu_row(root, "Selesai", "Status DONE", line, COL_OK_INK);
    snprintf(line, sizeof(line), "%u", r.failed_count); menu_row(root, "Gagal", "Status FAILED", line, COL_BAD);
    snprintf(line, sizeof(line), "%u | Rp %lu", r.review_count, (unsigned long)r.review_amount);
    menu_row(root, "Perlu pemeriksaan", "PAID / DISPENSING / REFUND REVIEW", line, COL_WARN_INK);
    snprintf(line, sizeof(line), "%u", r.active_count); menu_row(root, "Belum terverifikasi", "Status PENDING", line, COL_WARN_INK);
    if (r.unreadable_records) {
      snprintf(line, sizeof(line), "%u record tidak terbaca", r.unreadable_records);
      menu_row(root, "Peringatan integritas", line, "PERIKSA", COL_BAD);
    }
    ui_note(root, "Laporan ini hanya mencakup maksimal 20 transaksi lokal terakhir. Bukan laporan periode akuntansi dan bukan rekonsiliasi pembayaran provider.");
    lv_obj_t *history = ui_btn(root, "Lihat detail transaksi", COL_SOFT, COL_INK); lv_obj_add_event_cb(history, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_HISTORY);
    lv_obj_t *back = ui_btn(root, "Kembali", COL_CARD, COL_INK); lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
}

static void backup_create_cb(lv_event_t *e) {
    LV_UNUSED(e);
    bool ok=ins_backup_create();
    lv_obj_t *m=ui_root(COL_BG); ui_bar(m,"CADANGAN",COL_BLUE);
    ui_h1(m,ok?"Checkpoint tersimpan":"Checkpoint gagal");
    ui_note(m,ok?"Salinan konfigurasi berhasil disimpan di penyimpanan internal perangkat ini.":"Tidak dapat membuat checkpoint. Periksa autentikasi dan penyimpanan.");
    lv_obj_t *b=ui_btn(m,"Kembali ke diagnostik",COL_BLUE,lv_color_white()); lv_obj_add_event_cb(b,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_DIAGNOSTICS);
}
static void backup_restore_cb(lv_event_t *e) {
    LV_UNUSED(e);
    bool ok=ins_backup_restore();
    if(ok) { (void)ins_settings_load(&app_settings); apply_settings_to_packages(); }
    lv_obj_t *m=ui_root(COL_BG); ui_bar(m,"PEMULIHAN",COL_BLUE);
    ui_h1(m,ok?"Konfigurasi dipulihkan":"Pemulihan gagal");
    ui_note(m,ok?"Konfigurasi kembali ke checkpoint terakhir. Akun, PIN, dan transaksi tidak diubah.":"Checkpoint tidak tersedia atau tidak valid. Tidak ada perubahan yang diterapkan.");
    lv_obj_t *b=ui_btn(m,"Kembali ke diagnostik",COL_BLUE,lv_color_white()); lv_obj_add_event_cb(b,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_DIAGNOSTICS);
}
static void show_diagnostics(void) {
    if(!ins_auth_can_maintenance()) { staff_auth_return=SCR_DIAGNOSTICS; show_staff_auth(); return; }
    lv_obj_t *root=ui_root(COL_BG); lv_obj_add_flag(root,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root,LV_DIR_VER);
    ui_bar(root,"DIAGNOSTIK",COL_BLUE); ui_h1(root,"Kondisi sistem");
    const mesin_status_t *ms=mesin_get();
    char line[128];
    snprintf(line,sizeof(line),"ESP32-C3: %s | state: %s",ms->linked?"Terhubung":"Tidak terhubung",ms->state[0]?ms->state:"-");
    menu_row(root,"Komunikasi UART",line,ms->linked?"ONLINE":"OFFLINE",ms->linked?COL_OK_INK:COL_BAD);
    snprintf(line,sizeof(line),"Firmware: %s | pesan: %s",ms->fw[0]?ms->fw:"belum diketahui",ms->msg[0]?ms->msg:"-");
    menu_row(root,"Status mesin",line,mesin_is_ready()?"SIAP":"PERIKSA",mesin_is_ready()?COL_OK_INK:COL_WARN_INK);
    ins_storage_health_t health = {0};
    (void)ins_storage_health_read(&health);
    snprintf(line,sizeof(line),"Valid: %u | rusak/tidak terbaca: %u | total: %u",health.transaction_valid,health.transaction_corrupt,(unsigned)ins_tx_count());
    menu_row(root,"Journal transaksi",line,health.transaction_ok?"NORMAL":"PERIKSA",health.transaction_ok?COL_OK_INK:COL_BAD);
    snprintf(line,sizeof(line),"Valid: %u | rusak/tidak terbaca: %u",health.audit_valid,health.audit_corrupt);
    menu_row(root,"Audit trail",line,health.audit_ok?"NORMAL":"PERIKSA",health.audit_ok?COL_OK_INK:COL_BAD);
    snprintf(line,sizeof(line),"Heap bebas: %lu byte",(unsigned long)esp_get_free_heap_size());
    menu_row(root,"Memori internal",line,"INFO",COL_BLUE);
    snprintf(line,sizeof(line),"Uptime: %lu detik",(unsigned long)(millis()/1000UL));
    menu_row(root,"Waktu operasi",line,"INFO",COL_BLUE);
    ui_note(root,"Pemeriksaan LCD dan touchscreen hanya menunjukkan firmware berjalan; belum tersedia self-test elektrik untuk kedua komponen.");
    if(ins_auth_can_manage_users()) {
      lv_obj_t *backup=ui_btn(root,"Buat checkpoint konfigurasi",COL_BLUE,lv_color_white()); lv_obj_add_event_cb(backup,backup_create_cb,LV_EVENT_CLICKED,NULL);
      lv_obj_t *restore=ui_btn(root,"Pulihkan checkpoint terakhir",COL_WARN,lv_color_white()); lv_obj_add_event_cb(restore,backup_restore_cb,LV_EVENT_CLICKED,NULL);
      ui_note(root,"Checkpoint disimpan di NVS perangkat yang sama. Bukan ekspor USB/PC dan tidak mencakup akun, PIN, maupun transaksi.");
    }
    lv_obj_t *audit=ui_btn(root,"Lihat audit aktivitas",COL_SOFT,COL_INK); lv_obj_add_event_cb(audit,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_AUDIT);
    lv_obj_t *back=ui_btn(root,"Kembali",COL_CARD,COL_INK); lv_obj_add_event_cb(back,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_STAFF);
}
static void audit_clear_yes_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    (void)ins_audit_clear();
    ui_show(SCR_AUDIT);
}

static void audit_clear_ask_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    lv_obj_t *dim = users_shade();
    lv_obj_t *card = users_sheet(dim);
    ui_label(card, "HAPUS LOG", FONT_LABEL, COL_BAD);
    users_sheet_line(card, "Hapus semua catatan aktivitas?", COL_INK);
    users_sheet_line(card, "Log yang dihapus tidak bisa dikembalikan.", COL_MUTED);
    lv_obj_t *row = ui_box(card);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(16), 0);
    lv_obj_t *no = ui_btn(row, "Tidak", COL_CARD, COL_INK2);
    lv_obj_set_width(no, LV_PCT(42));
    lv_obj_set_height(no, ui_u(100));
    lv_obj_add_event_cb(no, users_close_popup, LV_EVENT_CLICKED, dim);
    lv_obj_t *yes = ui_btn(row, "Ya, hapus", COL_BAD, lv_color_white());
    lv_obj_set_width(yes, LV_PCT(54));
    lv_obj_set_height(yes, ui_u(100));
    lv_obj_add_event_cb(yes, audit_clear_yes_cb, LV_EVENT_CLICKED, NULL);
}

static void show_audit(void) {
    if(!ins_auth_is_unlocked()) { staff_auth_return=SCR_AUDIT; show_staff_auth(); return; }
    lv_obj_t *root=ui_root(COL_BG); lv_obj_add_flag(root,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root,LV_DIR_VER);
    ui_bar(root,"AUDIT",COL_BLUE); ui_h1(root,"Aktivitas terakhir");
    ui_note(root,"Waktu dicatat sebagai uptime sejak perangkat menyala, bukan tanggal/jam kalender.");
    lv_obj_t *clear = ui_btn(root, "Hapus log", COL_BAD, lv_color_white());
    lv_obj_set_height(clear, ui_u(100));
    lv_obj_add_event_cb(clear, audit_clear_ask_cb, LV_EVENT_CLICKED, NULL);
    uint8_t count=ins_audit_count(); char detail[120];
    if(!count) ui_note(root,"Belum ada aktivitas tercatat.");
    for(uint8_t i=0;i<count;i++) {
      ins_audit_entry_t a; if(!ins_audit_read_latest(i,&a)) continue;
      snprintf(detail,sizeof(detail),"%s | %s | uptime %lu dtk",a.username,a.detail,(unsigned long)(a.uptime_ms/1000UL));
      menu_row(root,a.action,detail,"LOG",COL_BLUE);
    }
    lv_obj_t *back=ui_btn(root,"Kembali",COL_CARD,COL_INK); lv_obj_add_event_cb(back,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_STAFF);
}

static void maintenance_refresh_cb(lv_event_t *e) {
    LV_UNUSED(e); (void)mesin_request_status(); ui_show(SCR_DOWN);
}
static void show_down(void)
{
    if(!ins_auth_can_maintenance()) { staff_auth_return=SCR_DOWN; show_staff_auth(); return; }
    const mesin_status_t *ms=mesin_get();
    lv_obj_t *root=ui_root(COL_BG); lv_obj_add_flag(root,LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(root,LV_DIR_VER);
    ui_bar(root,"PERAWATAN",COL_BLUE); ui_h1(root,"Pusat perawatan mesin");
    char line[128];
    snprintf(line,sizeof(line),"Koneksi controller: %s",ms->linked?"Terhubung":"Terputus");
    menu_row(root,"ESP32-C3",line,ms->linked?"ONLINE":"OFFLINE",ms->linked?COL_OK_INK:COL_BAD);
    snprintf(line,sizeof(line),"State: %s | Volume terakhir: %lu ml",ms->state[0]?ms->state:"-",(unsigned long)ms->ml);
    menu_row(root,"Status controller",line,mesin_is_ready()?"SIAP":"PERIKSA",mesin_is_ready()?COL_OK_INK:COL_WARN_INK);
    snprintf(line,sizeof(line),"Firmware: %s | %s",ms->fw[0]?ms->fw:"belum diketahui",ms->msg[0]?ms->msg:"tanpa pesan");
    menu_row(root,"Informasi firmware",line,"INFO",COL_BLUE);
    ui_note(root,"Firmware P4 belum menerima telemetri terpisah untuk pompa, katup, sensor flow, dan level air. Jangan jalankan uji aktuator dari layar ini sebelum endpoint diagnostik C3 dan prosedur keselamatan diverifikasi.");
    lv_obj_t *refresh=ui_btn(root,"Minta status terbaru",COL_BLUE,lv_color_white()); lv_obj_add_event_cb(refresh,maintenance_refresh_cb,LV_EVENT_CLICKED,NULL);
    lv_obj_t *diag=ui_btn(root,"Diagnostik lengkap",COL_SOFT,COL_INK); lv_obj_add_event_cb(diag,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_DIAGNOSTICS);
    lv_obj_t *back=ui_btn(root,"Kembali ke pengelola",COL_CARD,COL_INK); lv_obj_add_event_cb(back,on_go,LV_EVENT_CLICKED,(void*)(intptr_t)SCR_STAFF);
}

static int g_wifi_sel = -1;
static lv_obj_t *g_wifi_ta;
static lv_obj_t *g_wifi_status;

static void wifi_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    if (g_screen != SCR_WIFI || !g_wifi_status) {
        return;
    }
    char st[160];
    const char *fail = net_fail_message();
    const char *hint = net_scan_hint();
    if (net_state() == NET_CONNECTING) {
        snprintf(st, sizeof st, "Menyambung ke %s...", net_ssid_active());
        lv_obj_set_style_text_color(g_wifi_status, COL_MUTED, 0);
    } else if (net_scan_count() <= 0 && hint && hint[0]) {
        snprintf(st, sizeof st, "%s", hint);
        lv_obj_set_style_text_color(g_wifi_status, COL_BAD, 0);
    } else if (net_state() == NET_FAILED && fail && fail[0]) {
        snprintf(st, sizeof st, "%s", fail);
        lv_obj_set_style_text_color(g_wifi_status, COL_BAD, 0);
    } else if (net_state() == NET_CONNECTED) {
        snprintf(st, sizeof st, "Terhubung %s / %s", net_ssid_active(), net_ip());
        lv_obj_set_style_text_color(g_wifi_status, COL_OK_INK, 0);
    } else {
        snprintf(st, sizeof st, "%s / %s", net_status_text(), net_ip());
        lv_obj_set_style_text_color(g_wifi_status, COL_MUTED, 0);
    }
    lv_label_set_text(g_wifi_status, st);
}

static void wifi_pick_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx == -2) {
        g_wifi_sel = -1;
        go(SCR_WIFI);
        return;
    }
    if (idx < 0) {
        if (g_wifi_status) {
            lv_label_set_text(g_wifi_status, "Memindai jaringan...");
            lv_refr_now(NULL);
        }
        net_scan();
        g_wifi_sel = -1;
        go(SCR_WIFI);
        return;
    }
    if (net_scan_is_open(idx)) {
        net_save(net_scan_ssid(idx), "");
        net_connect(net_scan_ssid(idx), "");
        g_wifi_sel = -1;
        go(SCR_WIFI);
        return;
    }
    g_wifi_sel = idx;
    go(SCR_WIFI);
}

static void wifi_connect_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || g_wifi_sel < 0) {
        return;
    }
    const char *pass = g_wifi_ta ? lv_textarea_get_text(g_wifi_ta) : "";
    const char *ssid = net_scan_ssid(g_wifi_sel);
    net_save(ssid, pass);
    net_connect(ssid, pass);
    g_wifi_sel = -1;
    go(SCR_WIFI);
}

static void show_wifi(void)
{
    if (!ins_auth_can_manage_settings()) {
        staff_auth_return = SCR_WIFI;
        show_staff_auth();
        return;
    }
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ui_h1(root, "Koneksi WiFi");
    g_wifi_status = ui_label(root, "Memeriksa...", FONT_SMALL, COL_MUTED);
    lv_obj_set_width(g_wifi_status, LV_PCT(100));
    lv_label_set_long_mode(g_wifi_status, LV_LABEL_LONG_WRAP);
    wifi_tick(NULL);

    if (g_wifi_sel >= 0 && g_wifi_sel < net_scan_count()) {
        ui_label(root, net_scan_ssid(g_wifi_sel), FONT_BODY, COL_INK);
        g_wifi_ta = lv_textarea_create(root);
        lv_obj_set_width(g_wifi_ta, LV_PCT(100));
        lv_obj_set_height(g_wifi_ta, 72);
        lv_textarea_set_one_line(g_wifi_ta, true);
        lv_textarea_set_password_mode(g_wifi_ta, true);
        lv_textarea_set_max_length(g_wifi_ta, NET_PASS_MAX);
        lv_textarea_set_placeholder_text(g_wifi_ta, "Sandi WiFi");
        if (strcmp(net_saved_ssid(), net_scan_ssid(g_wifi_sel)) == 0) {
            lv_textarea_set_text(g_wifi_ta, net_saved_pass());
        }
        lv_obj_t *kb = lv_keyboard_create(root);
        lv_obj_set_width(kb, LV_PCT(100));
        lv_obj_set_height(kb, ui_u(300));
        lv_obj_set_flex_grow(kb, 0);
        lv_keyboard_set_textarea(kb, g_wifi_ta);
        lv_obj_add_event_cb(kb, kb_case_toggle_cb, LV_EVENT_VALUE_CHANGED | LV_EVENT_PREPROCESS, NULL);
        lv_obj_t *ok = ui_btn(root, "Sambungkan", COL_BLUE, lv_color_white());
        lv_obj_add_event_cb(ok, wifi_connect_cb, LV_EVENT_CLICKED, NULL);
        lv_obj_t *back = ui_btn(root, "Kembali", COL_CARD, COL_INK);
        lv_obj_add_event_cb(back, wifi_pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(-2));
    } else {
        g_wifi_ta = NULL;
        lv_obj_t *scan = ui_btn(root, "Pindai jaringan", COL_BLUE, lv_color_white());
        lv_obj_add_event_cb(scan, wifi_pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(-1));
        int n = net_scan_count();
        if (n <= 0) {
            const char *hint = net_scan_hint();
            ui_note(root, hint[0] ? hint : "Belum ada daftar jaringan. Ketuk Pindai jaringan.");
        }
        for (int i = 0; i < n; i++) {
            char sub[40];
            snprintf(sub, sizeof sub, "Sinyal %d dBm", net_scan_rssi(i));
            lv_obj_t *row = menu_row(root, net_scan_ssid(i), sub,
                                     net_scan_is_open(i) ? "Terbuka" : "Sandi", COL_INK);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(row, wifi_pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
        lv_obj_t *back = ui_btn(root, "Kembali", COL_CARD, COL_INK);
        lv_obj_add_event_cb(back, on_go, LV_EVENT_CLICKED, (void *)(intptr_t)SCR_STAFF);
    }
    ui_set_timer(wifi_tick, 1000);
}

static lv_obj_t *ads_ta;
static lv_obj_t *ads_kb;
static lv_obj_t *ads_status;

static void ads_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    if (g_screen != SCR_ADS || !ads_status) {
        return;
    }
    lv_label_set_text(ads_status, ad_fetch_status());
}

static void ads_focus_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || !ads_kb) {
        return;
    }
    lv_keyboard_set_mode(ads_kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(ads_kb, ads_ta);
    lv_obj_clear_flag(ads_kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(ads_kb);
}

static void ads_kb_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if ((code != LV_EVENT_READY && code != LV_EVENT_CANCEL) || !ads_kb) {
        return;
    }
    lv_keyboard_set_textarea(ads_kb, NULL);
    lv_obj_add_flag(ads_kb, LV_OBJ_FLAG_HIDDEN);
}

static void ads_save_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || !ads_ta) {
        return;
    }
    ad_fetch_save(lv_textarea_get_text(ads_ta));
    if (ads_status) {
        lv_label_set_text(ads_status, ad_fetch_status());
    }
}

static void ads_go_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || !ads_ta) {
        return;
    }
    if (!ad_fetch_save(lv_textarea_get_text(ads_ta))) {
        if (ads_status) {
            lv_label_set_text(ads_status, ad_fetch_status());
        }
        return;
    }
    ad_fetch_start();
    if (ads_status) {
        lv_label_set_text(ads_status, ad_fetch_status());
    }
}

static void show_ads(void)
{
    if (!ins_auth_can_manage_settings()) {
        staff_auth_return = SCR_ADS;
        show_staff_auth();
        return;
    }
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ui_h1(root, "Pembaruan iklan");
    lv_obj_t *note = ui_label(root,
        "URL daftar di kompak.fun. Satu baris satu JPEG, misalnya: 10 iklan-01.jpg. Gambar potret 800x1280, di bawah 1 MB.",
        FONT_SMALL, COL_MUTED);
    lv_obj_set_width(note, LV_PCT(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);

    char url[160];
    ad_fetch_load(url, sizeof url);
    ads_ta = lv_textarea_create(root);
    lv_obj_set_width(ads_ta, LV_PCT(100));
    lv_textarea_set_one_line(ads_ta, true);
    lv_textarea_set_max_length(ads_ta, 159);
    lv_textarea_set_text(ads_ta, url);
    lv_textarea_set_placeholder_text(ads_ta, "http://kompak.fun/iklan/daftar.txt");
    lv_group_remove_obj(ads_ta);
    lv_obj_clear_flag(ads_ta, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_add_event_cb(ads_ta, ads_focus_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *save = ui_btn(root, "Simpan URL", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(save, ads_save_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *go_btn = ui_btn(root, "Unduh iklan sekarang", COL_BLUE, lv_color_white());
    lv_obj_add_event_cb(go_btn, ads_go_cb, LV_EVENT_CLICKED, NULL);

    ads_status = ui_label(root, ad_fetch_status(), FONT_BODY, COL_INK);
    lv_obj_set_width(ads_status, LV_PCT(100));
    lv_label_set_long_mode(ads_status, LV_LABEL_LONG_WRAP);
    ui_set_timer(ads_tick, 500);

    ads_kb = lv_keyboard_create(ui_current());
    lv_obj_set_width(ads_kb, LV_PCT(100));
    lv_obj_set_height(ads_kb, ui_u(300));
    lv_obj_align(ads_kb, LV_ALIGN_BOTTOM_MID, 0, -ui_u(128));
    lv_obj_add_flag(ads_kb, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(ads_kb, ads_kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(ads_kb, ads_kb_cb, LV_EVENT_CANCEL, NULL);
    lv_obj_add_event_cb(ads_kb, kb_case_toggle_cb, LV_EVENT_VALUE_CHANGED | LV_EVENT_PREPROCESS, NULL);
}

static lv_obj_t *insaf_dev;
static lv_obj_t *insaf_mail;
static lv_obj_t *insaf_pass;
static lv_obj_t *insaf_kb;
static lv_obj_t *insaf_status_label;

static void insaf_tick(lv_timer_t *timer)
{
    LV_UNUSED(timer);
    if (g_screen != SCR_INSAF || !insaf_status_label) {
        return;
    }
    lv_label_set_text(insaf_status_label, insaf_status());
}

static void insaf_focus_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || !insaf_kb) {
        return;
    }
    lv_obj_t *ta = lv_event_get_target(e);
    lv_keyboard_set_mode(insaf_kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(insaf_kb, ta);
    lv_obj_clear_flag(insaf_kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(insaf_kb);
}

static void insaf_kb_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if ((code != LV_EVENT_READY && code != LV_EVENT_CANCEL) || !insaf_kb) {
        return;
    }
    lv_keyboard_set_textarea(insaf_kb, NULL);
    lv_obj_add_flag(insaf_kb, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *insaf_field(lv_obj_t *root, const char *label, const char *text, const char *hint, bool secret)
{
    ui_label(root, label, FONT_SMALL, COL_MUTED);
    lv_obj_t *ta = lv_textarea_create(root);
    lv_obj_set_width(ta, LV_PCT(100));
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, secret ? 63 : 63);
    lv_textarea_set_password_mode(ta, secret);
    lv_textarea_set_text(ta, text ? text : "");
    lv_textarea_set_placeholder_text(ta, hint);
    lv_group_remove_obj(ta);
    lv_obj_clear_flag(ta, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_add_event_cb(ta, insaf_focus_cb, LV_EVENT_CLICKED, NULL);
    return ta;
}

static void insaf_login_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || !insaf_dev || !insaf_mail || !insaf_pass) {
        return;
    }
    insaf_login_start(lv_textarea_get_text(insaf_dev),
                      lv_textarea_get_text(insaf_mail),
                      lv_textarea_get_text(insaf_pass));
    if (insaf_status_label) {
        lv_label_set_text(insaf_status_label, insaf_status());
    }
}

static void insaf_logout_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    insaf_logout();
    if (insaf_status_label) {
        lv_label_set_text(insaf_status_label, insaf_status());
    }
}

static void show_insaf(void)
{
    if (!ins_auth_can_manage_settings()) {
        staff_auth_return = SCR_INSAF;
        show_staff_auth();
        return;
    }
    lv_obj_t *root = ui_root(COL_BG);
    lv_obj_add_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    ui_h1(root, "Akun Insaf");
    lv_obj_t *note = ui_label(root,
        "Sama seperti pratinjau. Isi ID mesin, email, dan sandi petugas app.insaf.id. WiFi harus sudah tersambung.",
        FONT_SMALL, COL_MUTED);
    lv_obj_set_width(note, LV_PCT(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);

    char device[32];
    char email[64];
    char pass[64];
    insaf_session_load(device, sizeof device, email, sizeof email, pass, sizeof pass);
    insaf_dev = insaf_field(root, "ID perangkat", device, "device002", false);
    insaf_mail = insaf_field(root, "Email petugas", email, "petugas@insaf.id", false);
    insaf_pass = insaf_field(root, "Kata sandi", pass, "Sandi akun", true);

    lv_obj_t *go_btn = ui_btn(root, "Masuk ke server", COL_BLUE, lv_color_white());
    lv_obj_add_event_cb(go_btn, insaf_login_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *out = ui_btn(root, "Putuskan sesi", COL_CARD, COL_INK2);
    lv_obj_add_event_cb(out, insaf_logout_cb, LV_EVENT_CLICKED, NULL);

    insaf_status_label = ui_label(root, insaf_status(), FONT_BODY, COL_INK);
    lv_obj_set_width(insaf_status_label, LV_PCT(100));
    lv_label_set_long_mode(insaf_status_label, LV_LABEL_LONG_WRAP);
    ui_set_timer(insaf_tick, 500);

    insaf_kb = lv_keyboard_create(ui_current());
    lv_obj_set_width(insaf_kb, LV_PCT(100));
    lv_obj_set_height(insaf_kb, ui_u(300));
    lv_obj_align(insaf_kb, LV_ALIGN_BOTTOM_MID, 0, -ui_u(128));
    lv_obj_add_flag(insaf_kb, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(insaf_kb, insaf_kb_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(insaf_kb, insaf_kb_cb, LV_EVENT_CANCEL, NULL);
    lv_obj_add_event_cb(insaf_kb, kb_case_toggle_cb, LV_EVENT_VALUE_CHANGED | LV_EVENT_PREPROCESS, NULL);
}

void ui_init(void)
{
    memset(&kiosk, 0, sizeof kiosk);
    snprintf(kiosk.email, sizeof kiosk.email, "%s", "");
    snprintf(kiosk.who, sizeof kiosk.who, "%s", "Petugas");
    if (ins_settings_load(&app_settings)) apply_settings_to_packages();
    kiosk.pkg = 0;
    {
        const ins_package_t *first = package_at(0);
        kiosk.price = first ? (int)first->price : 0;
        kiosk.target_tenths = first ? (int)(first->ml / 100U) : 190;
        if (kiosk.target_tenths < 1) kiosk.target_tenths = 1;
    }
    kiosk.qr_sec = 7 * 60;
    kiosk.rinse_left = (int)(app_settings.rinse_seconds ? app_settings.rinse_seconds : 10);
    kiosk.rinse_session = 1;
    ui_show(SCR_IDLE);
}
