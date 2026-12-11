#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Bangun payload QRIS dinamis (EMVCo MPM) dari QR statis merchant.
 * - Ganti POI 01: 11 → 12
 * - Sisipkan/update tag 54 (nominal IDR)
 * - Hitung ulang CRC-16/CCITT-FALSE di tag 63
 *
 * @return true jika out terisi string valid (diawali 000201, diakhiri CRC)
 */
bool qris_make_dynamic(const char *static_payload, int amount_idr,
                       char *out, size_t out_len);

#ifdef __cplusplus
}
#endif
