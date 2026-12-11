#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NET_SSID_MAX 32
#define NET_PASS_MAX 64
#define NET_SCAN_MAX 12

typedef enum {
    NET_OFF = 0,
    NET_CONNECTING,
    NET_CONNECTED,
    NET_FAILED
} net_state_t;

void net_begin(void);
void net_save(const char *ssid, const char *pass);
const char *net_saved_ssid(void);
const char *net_saved_pass(void);
void net_connect(const char *ssid, const char *pass);
void net_disconnect(void);
void net_poll(void);

net_state_t net_state(void);
const char *net_status_text(void);
const char *net_ip(void);
const char *net_ssid_active(void);

/** Pesan gagal terakhir (Bahasa Indonesia). Kosong jika tidak ada. */
const char *net_fail_message(void);
/** true jika gagal kemungkinan karena sandi salah / diubah. */
bool net_fail_auth(void);
void net_clear_fail(void);

void net_radio_on(void);
int net_scan(void);
/** Kosong jika belum dipindai atau pemindaian menemukan daftar. */
const char *net_scan_hint(void);
int net_scan_count(void);
const char *net_scan_ssid(int index);
int net_scan_rssi(int index);
bool net_scan_is_open(int index);

#ifdef __cplusplus
}
#endif
