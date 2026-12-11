#pragma once

#include "lvgl.h"

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INSAF_QR_IDLE = 0,
    INSAF_QR_WAIT,
    INSAF_QR_READY,
    INSAF_QR_PAID,
    INSAF_QR_FAIL
} insaf_qr_phase_t;

/* Batalkan permintaan yang sedang berjalan. Pemanggilan berikutnya membuat QR baru. */
void insaf_qris_reset(void);

/* Satu panggilan GET /generate-qris. Tidak diulang otomatis. */
void insaf_qris_begin(int price_idr);

insaf_qr_phase_t insaf_qris_phase(void);
void insaf_qris_message(char *dst, size_t n);
bool insaf_qris_copy_qr(char *dst, size_t n);
void insaf_qris_order(char *dst, size_t n);
/** Gambar QR dari qrUrl, atau null bila yang ada adalah teks EMV. */
const lv_image_dsc_t *insaf_qris_image(void);
/** Berkas JPEG/PNG di drive A: dari qrUrl, atau null bila memakai teks EMV. */
const char *insaf_qris_file_src(void);

#ifdef __cplusplus
}
#endif
