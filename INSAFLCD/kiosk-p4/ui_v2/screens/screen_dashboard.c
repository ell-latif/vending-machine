#include "screen_dashboard.h"
#include "../components/ui_components.h"
#include "../theme/ui_theme.h"

static lv_obj_t *metric(lv_obj_t *parent, const char *caption, const char *value, const char *foot)
{
    lv_obj_t *card = ins_ui_card(parent, 150);
    ins_ui_label(card, caption, &lv_font_montserrat_14, INS_COL_MUTED);
    /* montserrat_32 tidak aktif di lv_conf — pakai 36 */
    lv_obj_t *v = ins_ui_label(card, value, &lv_font_montserrat_36, INS_COL_NAVY);
    lv_obj_set_style_pad_top(v, 10, 0);
    ins_ui_label(card, foot, &lv_font_montserrat_14, INS_COL_MUTED);
    return card;
}

lv_obj_t *ins_screen_dashboard_create(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(INS_COL_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 28, 0);
    lv_obj_set_style_pad_row(screen, 20, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(screen, LV_DIR_VER);
    ins_ui_header(screen, "DASHBOARD PENGELOLA", "DEMO UI");
    ins_ui_label(screen, "Ringkasan operasional", &lv_font_montserrat_32, INS_COL_NAVY);
    ins_ui_label(screen, "Pantau aktivitas depo dan status perangkat.", &lv_font_montserrat_16, INS_COL_MUTED);

    lv_obj_t *grid = lv_obj_create(screen);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_pad_all(grid, 0, 0);
    lv_obj_set_style_pad_row(grid, 14, 0);
    lv_obj_set_style_pad_column(grid, 14, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    metric(grid, "TRANSAKSI HARI INI", "128", "Data contoh / belum terhubung");
    metric(grid, "VOLUME TERJUAL", "846 L", "Data contoh / belum terhubung");
    metric(grid, "PENDAPATAN", "Rp 1,2 jt", "Data contoh / belum terhubung");
    metric(grid, "STATUS MESIN", "Siaga", "Status C3 belum diikat");

    lv_obj_t *activity = ins_ui_card(screen, LV_SIZE_CONTENT);
    ins_ui_label(activity, "Status layanan", &lv_font_montserrat_22, INS_COL_NAVY);
    ins_ui_badge(activity, "UI PROTOTYPE", INS_COL_WARNING);
    ins_ui_label(activity, "Angka dan status pada layar ini adalah data dummy. Jangan digunakan untuk laporan operasional.", &lv_font_montserrat_16, INS_COL_MUTED);
    return screen;
}
