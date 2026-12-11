#pragma once
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif
lv_obj_t *ins_ui_card(lv_obj_t *parent, int32_t height);
lv_obj_t *ins_ui_button(lv_obj_t *parent, const char *text, bool primary);
lv_obj_t *ins_ui_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);
lv_obj_t *ins_ui_header(lv_obj_t *parent, const char *subtitle, const char *status);
void ins_ui_badge(lv_obj_t *parent, const char *text, uint32_t color);
#ifdef __cplusplus
}
#endif
