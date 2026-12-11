#pragma once
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INS_ADMIN_HOME = 0,
    INS_ADMIN_STAFF,
    INS_ADMIN_WIFI,
    INS_ADMIN_SETTINGS,
    INS_ADMIN_MAINTENANCE,
    INS_ADMIN_HISTORY,
    INS_ADMIN_RECOVERY
} ins_admin_page_t;

lv_obj_t *ins_screen_admin_create(void);
lv_obj_t *ins_screen_admin_page_create(ins_admin_page_t page);
#ifdef __cplusplus
}
#endif
