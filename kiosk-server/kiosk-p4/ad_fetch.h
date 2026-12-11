#pragma once

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* URL tersimpan. Kosong di NVS memakai http://kompak.fun/iklan/daftar.txt */
void ad_fetch_load(char *dst, size_t n);
bool ad_fetch_save(const char *url);
bool ad_fetch_busy(void);
const char *ad_fetch_status(void);
/* Simpan URL dulu. false bila WiFi putus, URL ditolak, atau unduhan masih jalan. */
bool ad_fetch_start(void);

#ifdef __cplusplus
}
#endif
