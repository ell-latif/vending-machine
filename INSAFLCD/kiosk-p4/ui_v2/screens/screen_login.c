#include "screen_login.h"
#include "../components/ui_components.h"
#include "../theme/ui_theme.h"

#include <stdio.h>
#include <string.h>

static lv_obj_t *g_user_ta;
static lv_obj_t *g_pass_ta;
static lv_obj_t *g_msg;

static void set_msg(const char *text, uint32_t color)
{
    if (!g_msg) {
        return;
    }
    lv_label_set_text(g_msg, text ? text : "");
    lv_obj_set_style_text_color(g_msg, lv_color_hex(color), 0);
}

static void on_login(lv_event_t *e)
{
    LV_UNUSED(e);
    const char *user = g_user_ta ? lv_textarea_get_text(g_user_ta) : "";
    const char *pass = g_pass_ta ? lv_textarea_get_text(g_pass_ta) : "";

    /* Prototipe: jangan izinkan masuk tanpa isi. Auth sungguhan menyusul. */
    if (!user || !user[0] || !pass || !pass[0]) {
        set_msg("Isi username dan password terlebih dahulu.", INS_COL_DANGER);
        return;
    }
    set_msg("Autentikasi belum terhubung (prototipe UI).", INS_COL_WARNING);
}

static lv_obj_t *make_field(lv_obj_t *parent, const char *caption, bool password)
{
    ins_ui_label(parent, caption, &lv_font_montserrat_14, INS_COL_MUTED);
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_obj_set_width(ta, LV_PCT(100));
    lv_obj_set_height(ta, 72);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, password ? 32 : 24);
    lv_textarea_set_password_mode(ta, password);
    lv_textarea_set_placeholder_text(ta, password ? "Password" : "Username");
    lv_obj_set_style_radius(ta, 16, 0);
    lv_obj_set_style_border_color(ta, lv_color_hex(INS_COL_LINE), 0);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_pad_all(ta, 16, 0);
    lv_obj_set_style_text_font(ta, &lv_font_montserrat_22, 0);
    return ta;
}

lv_obj_t *ins_screen_login_create(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(INS_COL_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 28, 0);
    lv_obj_set_style_pad_row(screen, 18, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(screen, LV_DIR_VER);

    /* Jangan biarkan tap di area kosong “melewati” login */
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_CLICKABLE);

    ins_ui_header(screen, "MASUK PETUGAS", "PROTOTIPE");
    ins_ui_label(screen, "Login pengelola", &lv_font_montserrat_36, INS_COL_NAVY);
    ins_ui_label(screen, "Gunakan username dan password yang terdaftar di mesin ini.",
                 &lv_font_montserrat_16, INS_COL_MUTED);

    lv_obj_t *card = ins_ui_card(screen, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 12, 0);

    g_user_ta = make_field(card, "Username", false);
    g_pass_ta = make_field(card, "Password", true);

    g_msg = ins_ui_label(card, " ", &lv_font_montserrat_14, INS_COL_MUTED);
    lv_obj_set_width(g_msg, LV_PCT(100));

    lv_obj_t *btn = ins_ui_button(card, "Masuk", true);
    lv_obj_add_event_cb(btn, on_login, LV_EVENT_CLICKED, NULL);

    ins_ui_label(screen, "Lupa password? Minta reset ke administrator.",
                 &lv_font_montserrat_14, INS_COL_MUTED);
    return screen;
}
