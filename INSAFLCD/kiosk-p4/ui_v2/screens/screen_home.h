#pragma once
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif

/** Prototipe home pelanggan: brand + CTA Beli. */
lv_obj_t *ins_screen_home_create(lv_event_cb_t on_beli, lv_event_cb_t on_menu);

#ifdef __cplusplus
}
#endif
