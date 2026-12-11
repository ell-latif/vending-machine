#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mount partisi ffat (app3M_fat9M_16MB) tanpa format ulang jika sudah pernah siap.
 * Pulihkan playlist iklan, lalu daftarkan drive LVGL "A:".
 * Panggil sesudah lv_init() dan sebelum ui_init().
 */
bool ins_ad_board_begin(void);
bool ins_ad_board_ready(void);
int ins_ad_board_file_count(void);
uint32_t ins_ad_board_free_kb(void);

#ifdef __cplusplus
}
#endif
