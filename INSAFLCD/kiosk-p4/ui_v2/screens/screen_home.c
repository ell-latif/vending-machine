#include "screen_home.h"
#include "../components/ui_components.h"
#include "../theme/ui_theme.h"

lv_obj_t *ins_screen_home_create(lv_event_cb_t on_beli, lv_event_cb_t on_menu)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(INS_COL_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 28, 0);
    lv_obj_set_style_pad_row(screen, 20, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(screen, LV_DIR_VER);

    lv_obj_t *top = lv_obj_create(screen);
    lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_height(top, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *brand = lv_obj_create(top);
    lv_obj_remove_flag(brand, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(brand, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(brand, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(brand, 0, 0);
    lv_obj_set_style_pad_all(brand, 0, 0);
    lv_obj_set_flex_flow(brand, LV_FLEX_FLOW_COLUMN);
    ins_ui_label(brand, "INSAF AIR", &lv_font_montserrat_36, INS_COL_NAVY);
    ins_ui_label(brand, "Isi ulang air minum", &lv_font_montserrat_16, INS_COL_MUTED);

    lv_obj_t *nav = lv_obj_create(top);
    lv_obj_remove_flag(nav, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(nav, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(nav, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(nav, 0, 0);
    lv_obj_set_style_pad_all(nav, 0, 0);
    lv_obj_set_style_pad_column(nav, 10, 0);
    lv_obj_set_flex_flow(nav, LV_FLEX_FLOW_ROW);

    lv_obj_t *beli_nav = ins_ui_button(nav, "Beli", true);
    lv_obj_set_width(beli_nav, 140);
    lv_obj_set_height(beli_nav, 56);
    if (on_beli) {
        lv_obj_add_event_cb(beli_nav, on_beli, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t *menu_nav = ins_ui_button(nav, "Menu", false);
    lv_obj_set_width(menu_nav, 140);
    lv_obj_set_height(menu_nav, 56);
    if (on_menu) {
        lv_obj_add_event_cb(menu_nav, on_menu, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t *hero = ins_ui_card(screen, 420);
    lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(hero, 16, 0);
    lv_obj_set_style_bg_color(hero, lv_color_hex(INS_COL_PRIMARY), 0);
    ins_ui_label(hero, "Siap mengisi", &lv_font_montserrat_28, INS_COL_CARD);
    ins_ui_label(hero, "Pilih ukuran, bayar, lalu letakkan galon di bawah keran.",
                 &lv_font_montserrat_18, INS_COL_CARD);

    lv_obj_t *cta = ins_ui_button(screen, "Mulai beli", true);
    if (on_beli) {
        lv_obj_add_event_cb(cta, on_beli, LV_EVENT_CLICKED, NULL);
    }

    ins_ui_badge(screen, "UI PROTOTYPE", INS_COL_WARNING);
    return screen;
}
