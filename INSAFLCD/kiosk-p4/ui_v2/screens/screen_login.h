#pragma once
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif

/** Prototipe login petugas (username + password). Belum terhubung NVS/auth. */
lv_obj_t *ins_screen_login_create(void);

#ifdef __cplusplus
}
#endif
