#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

typedef enum {
    SCR_LOGIN = 0,
    SCR_IDLE,
    SCR_PICK,
    SCR_QRIS,
    SCR_OFFLINE,
    SCR_RINSE_READY,
    SCR_RINSE_RUN,
    SCR_PLACE,
    SCR_FILL,
    SCR_DONE,
    SCR_STAFF,
    SCR_DOWN,
    SCR_PIN,
    SCR_SET_PRICES,
    SCR_SET_RATE,
    SCR_SET_TANK,
    SCR_SET_PIN,
    SCR_SET_WIFI,
    SCR_COUNT
} ui_screen_t;

enum {
    FONT_DISPLAY = 0,
    FONT_H1,
    FONT_PRICE,
    FONT_BTN,
    FONT_BODY,
    FONT_SMALL,
    FONT_LABEL
};

typedef struct {
    int pkg;
    int offline;
    int ask_cash;
    int paid_cash;
    int price;
    int target_tenths;
    int filled_tenths;
    int rinse_left;
    int rinse_session;
    int rinse_gap;
    int paused;
    int qr_sec;
    char email[48];
    char who[16];
    char order[40];
    char mesin_err[64];
    char qr_text[512]; /* payload EMVCo/QRIS untuk lv_qrcode */
    int fill_base_tenths; /* liter tenths sudah terisi sebelum resume C3 */
} kiosk_t;

extern kiosk_t kiosk;

void ui_init(void);
void ui_show(ui_screen_t id);
ui_screen_t ui_screen(void);
/** Dipanggil dari touch saat jari lepas — fallback jika LVGL miss-click. */
void ui_on_touch_tap(int16_t x, int16_t y);
int32_t ui_u(int tenths_cqw);
const lv_font_t *ui_font(int role);
void ui_flat(lv_obj_t *obj);
lv_obj_t *ui_root(lv_color_t bg);
lv_obj_t *ui_box(lv_obj_t *parent);
lv_obj_t *ui_label(lv_obj_t *parent, const char *text, int role, lv_color_t color);
void ui_money(char *dst, size_t n, int rupiah);
void ui_liter(char *dst, size_t n, int tenths);
/** Ganti '-' di string tampilan (glif strip sering kosong/kotak di font Montserrat subset). */
void ui_fix_dashes(char *s);
void ui_label_set(lv_obj_t *lab, const char *text);
void ui_bar(lv_obj_t *parent, const char *pill, lv_color_t dot);
/** Header seperti browser: brand + tombol Beli / Menu. menu_on=1 → Menu aktif. */
void ui_nav(lv_obj_t *parent, int menu_on, lv_event_cb_t on_beli, lv_event_cb_t on_menu);
void ui_steps(lv_obj_t *parent, int done);
void ui_h1(lv_obj_t *parent, const char *text);
lv_obj_t *ui_btn(lv_obj_t *parent, const char *text, lv_color_t bg, lv_color_t fg);
void ui_note(lv_obj_t *parent, const char *text);
void ui_set_timer(lv_timer_cb_t cb, uint32_t ms);
void ui_stop_timer(void);
lv_obj_t *ui_take_live(void);
lv_obj_t *ui_current(void);

#define COL_BLUE lv_color_hex(0x2563EB)
#define COL_INDIGO lv_color_hex(0x4338CA)
#define COL_NAVY lv_color_hex(0x0A4B8F)
#define COL_BLUE_50 lv_color_hex(0xEFF6FF)
#define COL_INK lv_color_hex(0x1E293B)
#define COL_INK2 lv_color_hex(0x334155)
#define COL_MUTED lv_color_hex(0x64748B)
#define COL_FAINT lv_color_hex(0x94A3B8)
#define COL_LINE lv_color_hex(0xE2E8F0)
#define COL_SOFT lv_color_hex(0xF1F5F9)
#define COL_BG lv_color_hex(0xF8FAFC)
#define COL_CARD lv_color_hex(0xFFFFFF)
#define COL_NIGHT lv_color_hex(0x0F172A)
#define COL_OK lv_color_hex(0x10B981)
#define COL_OK_50 lv_color_hex(0xECFDF5)
#define COL_OK_INK lv_color_hex(0x047857)
#define COL_WARN lv_color_hex(0xF59E0B)
#define COL_WARN_50 lv_color_hex(0xFFFBEB)
#define COL_WARN_INK lv_color_hex(0x92400E)
#define COL_BAD lv_color_hex(0xF43F5E)

#ifdef __cplusplus
}
#endif
