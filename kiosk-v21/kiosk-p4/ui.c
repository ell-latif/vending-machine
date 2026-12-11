#include "ui.h"

#include <stdio.h>
#include <string.h>

kiosk_t kiosk;

static lv_timer_t *tick;
static lv_obj_t *live;
static const lv_font_t *fonts[7];

static void load_fonts(void)
{
    int wide = lv_display_get_horizontal_resolution(NULL) >= 700;
    if (wide) {
        fonts[FONT_DISPLAY] = &lv_font_montserrat_48;
        fonts[FONT_H1] = &lv_font_montserrat_40;
        fonts[FONT_PRICE] = &lv_font_montserrat_36;
        fonts[FONT_BTN] = &lv_font_montserrat_28;
        fonts[FONT_BODY] = &lv_font_montserrat_22;
        fonts[FONT_SMALL] = &lv_font_montserrat_18;
        fonts[FONT_LABEL] = &lv_font_montserrat_14;
    } else {
        fonts[FONT_DISPLAY] = &lv_font_montserrat_48;
        fonts[FONT_H1] = &lv_font_montserrat_28;
        fonts[FONT_PRICE] = &lv_font_montserrat_28;
        fonts[FONT_BTN] = &lv_font_montserrat_18;
        fonts[FONT_BODY] = &lv_font_montserrat_16;
        fonts[FONT_SMALL] = &lv_font_montserrat_14;
        fonts[FONT_LABEL] = &lv_font_montserrat_12;
    }
}

int32_t ui_u(int tenths_cqw)
{
    return (lv_display_get_horizontal_resolution(NULL) * tenths_cqw) / 1000;
}

const lv_font_t *ui_font(int role)
{
    if (role < 0 || role > FONT_LABEL) {
        role = FONT_BODY;
    }
    return fonts[role];
}

void ui_flat(lv_obj_t *obj)
{
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

static void nav_back_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ui_nav_back();
    }
}

static void nav_home_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ui_nav_home();
    }
}

static lv_obj_t *nav_key(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_height(btn, ui_u(88));
    lv_obj_set_style_radius(btn, ui_u(28), 0);
    lv_obj_set_style_bg_color(btn, COL_SOFT, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_t *lab = lv_label_create(btn);
    lv_label_set_text(lab, text);
    lv_obj_set_style_text_font(lab, ui_font(FONT_BTN), 0);
    lv_obj_set_style_text_color(lab, COL_INK, 0);
    lv_obj_center(lab);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

static bool nav_hidden_for(ui_screen_t id)
{
    return id == SCR_IDLE || id == SCR_FILL || id == SCR_RINSE_RUN;
}

static void nav_bar(lv_obj_t *scr)
{
    if (nav_hidden_for(ui_screen())) {
        return;
    }
    lv_obj_t *bar = lv_obj_create(scr);
    ui_flat(bar);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, ui_u(128));
    lv_obj_set_flex_grow(bar, 0);
    lv_obj_set_style_bg_color(bar, COL_CARD, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(bar, 2, 0);
    lv_obj_set_style_border_color(bar, COL_LINE, 0);
    lv_obj_set_style_pad_hor(bar, ui_u(24), 0);
    lv_obj_set_style_pad_ver(bar, ui_u(16), 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bar, ui_u(16), 0);
    nav_key(bar, "Back", nav_back_cb);
    nav_key(bar, "Home", nav_home_cb);
}

lv_obj_t *ui_root(lv_color_t bg)
{
    if (!fonts[FONT_BODY]) {
        load_fonts();
    }
    lv_obj_t *scr = lv_obj_create(NULL);
    ui_flat(scr);
    lv_obj_set_style_bg_color(scr, bg, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_text_font(scr, ui_font(FONT_BODY), 0);
    lv_obj_set_style_text_color(scr, COL_INK, 0);

    lv_obj_t *body = lv_obj_create(scr);
    ui_flat(body);
    lv_obj_set_width(body, LV_PCT(100));
    /* Tinggi tetap, bukan SIZE_CONTENT dan bukan 0. Keduanya membuat
       hitungan flex berputar sampai task watchdog mereset chip. */
    int32_t body_h = lv_display_get_vertical_resolution(NULL);
    if (!nav_hidden_for(ui_screen())) {
        body_h -= ui_u(128);
    }
    if (body_h < 100) {
        body_h = lv_display_get_vertical_resolution(NULL);
    }
    lv_obj_set_height(body, body_h);
    lv_obj_set_flex_grow(body, 0);
    lv_obj_set_style_min_height(body, 0, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(body, ui_u(40), 0);
    lv_obj_set_style_pad_row(body, ui_u(28), 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    nav_bar(scr);
    lv_screen_load(scr);
    live = scr;
    return body;
}

lv_obj_t *ui_box(lv_obj_t *parent)
{
    lv_obj_t *box = lv_obj_create(parent);
    ui_flat(box);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE); /* jangan makan event tombol di dalamnya */
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    return box;
}

lv_obj_t *ui_label(lv_obj_t *parent, const char *text, int role, lv_color_t color)
{
    lv_obj_t *lab = lv_label_create(parent);
    lv_label_set_text(lab, text);
    lv_obj_set_style_text_font(lab, ui_font(role), 0);
    lv_obj_set_style_text_color(lab, color, 0);
    return lab;
}

void ui_money(char *dst, size_t n, int rupiah)
{
    int a = rupiah / 1000;
    int b = rupiah % 1000;
    if (a > 0) {
        snprintf(dst, n, "Rp %d.%03d", a, b);
    } else {
        snprintf(dst, n, "Rp %d", b);
    }
}

void ui_liter(char *dst, size_t n, int tenths)
{
    snprintf(dst, n, "%d,%d", tenths / 10, tenths % 10);
}

void ui_h1(lv_obj_t *parent, const char *text)
{
    lv_obj_t *lab = ui_label(parent, text, FONT_H1, COL_INK);
    lv_label_set_recolor(lab, true);
    lv_obj_set_width(lab, LV_PCT(100));
    lv_label_set_long_mode(lab, LV_LABEL_LONG_WRAP);
}

void ui_bar(lv_obj_t *parent, const char *pill, lv_color_t dot)
{
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *brand = lv_obj_create(row);
    ui_flat(brand);
    lv_obj_set_size(brand, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(brand, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(brand, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(brand, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(brand, ui_u(16), 0);

    lv_obj_t *mark = lv_obj_create(brand);
    lv_obj_remove_flag(mark, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(mark, ui_u(72), ui_u(72));
    lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(mark, COL_BLUE, 0);
    lv_obj_set_style_border_width(mark, 0, 0);
    lv_obj_set_style_shadow_width(mark, 0, 0);
    lv_obj_t *drop = ui_label(mark, LV_SYMBOL_DOWN, FONT_LABEL, lv_color_white());
    lv_obj_center(drop);

    lv_obj_t *names = lv_obj_create(brand);
    ui_flat(names);
    lv_obj_set_size(names, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(names, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(names, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *title = ui_label(names, "Insaf #2563eb Air#", FONT_BTN, COL_INK);
    lv_label_set_recolor(title, true);
    ui_label(names, "ISI ULANG MANDIRI", FONT_LABEL, COL_FAINT);

    if (pill && pill[0]) {
        lv_obj_t *chip = lv_obj_create(row);
        lv_obj_remove_flag(chip, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_height(chip, ui_u(64));
        lv_obj_set_width(chip, LV_SIZE_CONTENT);
        lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(chip, COL_CARD, 0);
        lv_obj_set_style_border_color(chip, COL_LINE, 0);
        lv_obj_set_style_border_width(chip, 2, 0);
        lv_obj_set_style_pad_hor(chip, ui_u(18), 0);
        lv_obj_set_style_shadow_width(chip, 0, 0);
        lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(chip, ui_u(10), 0);
        lv_obj_t *d = lv_obj_create(chip);
        lv_obj_remove_flag(d, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(d, ui_u(16), ui_u(16));
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(d, dot, 0);
        lv_obj_set_style_border_width(d, 0, 0);
        lv_obj_set_style_shadow_width(d, 0, 0);
        ui_label(chip, pill, FONT_LABEL, COL_INK2);
    }
}

void ui_steps(lv_obj_t *parent, int done)
{
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, ui_u(12), 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *bar = lv_obj_create(row);
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_height(bar, ui_u(12));
        lv_obj_set_flex_grow(bar, 1);
        lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(bar, i < done ? COL_BLUE : COL_LINE, 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_shadow_width(bar, 0, 0);
    }
}

lv_obj_t *ui_btn(lv_obj_t *parent, const char *text, lv_color_t bg, lv_color_t fg)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_width(btn, LV_PCT(100));
    lv_obj_set_height(btn, ui_u(170));
    lv_obj_set_style_radius(btn, ui_u(50), 0);
    lv_obj_set_style_bg_color(btn, bg, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, lv_color_eq(bg, COL_CARD) ? 2 : 0, 0);
    lv_obj_set_style_border_color(btn, COL_LINE, 0);
    lv_obj_t *lab = lv_label_create(btn);
    lv_label_set_text(lab, text);
    lv_obj_set_style_text_font(lab, ui_font(FONT_BTN), 0);
    lv_obj_set_style_text_color(lab, fg, 0);
    lv_obj_center(lab);
    return btn;
}

void ui_note(lv_obj_t *parent, const char *text)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(box, COL_SOFT, 0);
    lv_obj_set_style_radius(box, ui_u(40), 0);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_shadow_width(box, 0, 0);
    lv_obj_set_style_pad_all(box, ui_u(24), 0);
    lv_obj_t *lab = ui_label(box, text, FONT_SMALL, COL_INK2);
    lv_obj_set_width(lab, LV_PCT(100));
    lv_label_set_long_mode(lab, LV_LABEL_LONG_WRAP);
}

void ui_set_timer(lv_timer_cb_t cb, uint32_t ms)
{
    ui_stop_timer();
    tick = lv_timer_create(cb, ms, NULL);
}

void ui_stop_timer(void)
{
    if (tick) {
        lv_timer_delete(tick);
        tick = NULL;
    }
}

lv_obj_t *ui_take_live(void)
{
    lv_obj_t *prev = live;
    live = NULL;
    return prev;
}

lv_obj_t *ui_current(void)
{
    return live;
}
