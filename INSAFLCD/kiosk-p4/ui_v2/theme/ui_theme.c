#include "ui_theme.h"

void ins_ui_theme_init(void)
{
    lv_obj_t *scr = lv_screen_active();
    if (!scr) return;
    lv_obj_set_style_bg_color(scr, lv_color_hex(INS_COL_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(scr, lv_color_hex(INS_COL_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(scr, &lv_font_montserrat_22, LV_PART_MAIN);
}
