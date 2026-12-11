#include "ui_components.h"
#include "../theme/ui_theme.h"

static void no_scroll(lv_obj_t *obj)
{
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t *ins_ui_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text ? text : "");
    lv_obj_set_style_text_font(label, font ? font : &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    return label;
}

lv_obj_t *ins_ui_card(lv_obj_t *parent, int32_t height)
{
    lv_obj_t *card = lv_obj_create(parent);
    no_scroll(card);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, height > 0 ? height : LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, lv_color_hex(INS_COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(INS_COL_LINE), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_shadow_width(card, 8, 0);
    lv_obj_set_style_shadow_opa(card, LV_OPA_10, 0);
    lv_obj_set_style_pad_all(card, 24, 0);
    return card;
}

lv_obj_t *ins_ui_button(lv_obj_t *parent, const char *text, bool primary)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_width(button, LV_PCT(100));
    lv_obj_set_height(button, 76);
    lv_obj_set_style_radius(button, 18, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(primary ? INS_COL_PRIMARY : INS_COL_CARD), 0);
    lv_obj_set_style_border_width(button, primary ? 0 : 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(INS_COL_LINE), 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text ? text : "");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(primary ? INS_COL_CARD : INS_COL_TEXT), 0);
    lv_obj_center(label);
    return button;
}

void ins_ui_badge(lv_obj_t *parent, const char *text, uint32_t color)
{
    lv_obj_t *badge = lv_obj_create(parent);
    no_scroll(badge);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, 38);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_20, 0);
    lv_obj_set_style_border_width(badge, 0, 0);
    lv_obj_set_style_pad_hor(badge, 14, 0);
    lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ins_ui_label(badge, text, &lv_font_montserrat_14, color);
}

lv_obj_t *ins_ui_header(lv_obj_t *parent, const char *subtitle, const char *status)
{
    lv_obj_t *header = lv_obj_create(parent);
    no_scroll(header);
    lv_obj_set_width(header, LV_PCT(100));
    lv_obj_set_height(header, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *brand = lv_obj_create(header);
    no_scroll(brand);
    lv_obj_set_size(brand, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(brand, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(brand, 0, 0);
    lv_obj_set_style_pad_all(brand, 0, 0);
    lv_obj_set_flex_flow(brand, LV_FLEX_FLOW_COLUMN);
    ins_ui_label(brand, "INSAF AIR", &lv_font_montserrat_28, INS_COL_NAVY);
    ins_ui_label(brand, subtitle, &lv_font_montserrat_14, INS_COL_MUTED);
    ins_ui_badge(header, status, INS_COL_SUCCESS);
    return header;
}
