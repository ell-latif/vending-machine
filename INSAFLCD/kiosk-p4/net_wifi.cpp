#include "net_wifi.h"
#include "settings.h"

#include <WiFi.h>
#include <stdio.h>
#include <string.h>
#include <esp_log.h>

static const char *TAG = "wifi";

static net_state_t g_state = NET_OFF;
static char g_ip[20];
static char g_active_ssid[NET_SSID_MAX + 1];
static uint32_t g_connect_started_ms;
static char g_scan_ssid[NET_SCAN_MAX][NET_SSID_MAX + 1];
static int g_scan_rssi[NET_SCAN_MAX];
static uint8_t g_scan_open[NET_SCAN_MAX];
static int g_scan_n;

static char g_fail_msg[96];
static bool g_fail_auth;
static bool g_event_hooked;

static void set_fail(const char *msg, bool auth)
{
    snprintf(g_fail_msg, sizeof g_fail_msg, "%s", msg ? msg : "Gagal tersambung");
    g_fail_auth = auth;
    g_state = NET_FAILED;
    g_ip[0] = '\0';
    ESP_LOGW(TAG, "fail auth=%d: %s", (int)auth, g_fail_msg);
}

static void on_wifi_arduino(arduino_event_id_t event, arduino_event_info_t info)
{
    if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        return;
    }
    /* Hanya tangani saat sedang berusaha menyambung */
    if (g_state != NET_CONNECTING) {
        if (g_state == NET_CONNECTED) {
            set_fail("Koneksi WiFi terputus", false);
        }
        return;
    }

    uint8_t reason = info.wifi_sta_disconnected.reason;
    if (!reason) {
        reason = WIFI_REASON_UNSPECIFIED;
    }
    ESP_LOGW(TAG, "disconnect reason=%u", (unsigned)reason);

    switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_802_1X_AUTH_FAILED:
    case WIFI_REASON_MIC_FAILURE:
    case 210: /* WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY */
    case 211: /* WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD */
        set_fail("Sandi WiFi salah atau sudah diubah", true);
        break;
    case WIFI_REASON_NO_AP_FOUND:
        set_fail("Jaringan tidak ditemukan (di luar jangkauan)", false);
        break;
    case WIFI_REASON_BEACON_TIMEOUT:
        set_fail("Sinyal lemah / beacon hilang", false);
        break;
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_CONNECTION_FAIL:
        set_fail("Gagal bergabung ke jaringan", false);
        break;
    case WIFI_REASON_ASSOC_LEAVE:
        /* disconnect manual — jangan timpa pesan */
        break;
    default:
        /* Banyak kegagalan sandi dilaporkan sebagai alasan generik */
        set_fail("Gagal tersambung: cek sandi atau sinyal", true);
        break;
    }
}

void net_radio_on(void)
{
    wifi_mode_t mode = WiFi.getMode();
    if (mode == WIFI_MODE_NULL) {
        WiFi.mode(WIFI_STA);
        WiFi.disconnect(false, false);
        delay(250);
    } else if (mode != WIFI_MODE_STA && mode != WIFI_MODE_APSTA) {
        WiFi.mode(WIFI_STA);
        delay(120);
    }
}

void net_begin(void)
{
    g_ip[0] = '\0';
    g_active_ssid[0] = '\0';
    g_scan_n = 0;
    g_fail_msg[0] = '\0';
    g_fail_auth = false;

    if (!g_event_hooked) {
        WiFi.onEvent(on_wifi_arduino);
        g_event_hooked = true;
    }

    settings_t *s = settings_get();
    if (!s->wifi_ssid[0]) {
        WiFi.mode(WIFI_OFF);
        g_state = NET_OFF;
        return;
    }
    net_connect(s->wifi_ssid, s->wifi_pass);
}

void net_connect(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) {
        net_disconnect();
        return;
    }
    net_clear_fail();
    net_radio_on();
    WiFi.disconnect(false, false);
    delay(80);
    snprintf(g_active_ssid, sizeof g_active_ssid, "%s", ssid);
    g_ip[0] = '\0';
    g_state = NET_CONNECTING;
    g_connect_started_ms = millis();
    ESP_LOGI(TAG, "connect ssid=%s pass=%s", ssid, (pass && pass[0]) ? "yes" : "no");
    if (pass && pass[0]) {
        WiFi.begin(ssid, pass);
    } else {
        WiFi.begin(ssid);
    }
}

void net_disconnect(void)
{
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    g_state = NET_OFF;
    g_ip[0] = '\0';
    g_active_ssid[0] = '\0';
    net_clear_fail();
}

void net_poll(void)
{
    if (g_state != NET_CONNECTING && g_state != NET_CONNECTED) {
        return;
    }
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
        if (g_state != NET_CONNECTED) {
            ESP_LOGI(TAG, "connected ip=%s", WiFi.localIP().toString().c_str());
            net_clear_fail();
        }
        g_state = NET_CONNECTED;
        snprintf(g_ip, sizeof g_ip, "%s", WiFi.localIP().toString().c_str());
        return;
    }
    if (g_state == NET_CONNECTING) {
        if (st == WL_CONNECT_FAILED) {
            if (!g_fail_msg[0]) {
                set_fail("Sandi WiFi salah atau sudah diubah", true);
            } else {
                g_state = NET_FAILED;
            }
            return;
        }
        if (st == WL_NO_SSID_AVAIL) {
            if (!g_fail_msg[0]) {
                set_fail("Jaringan tidak ditemukan", false);
            } else {
                g_state = NET_FAILED;
            }
            return;
        }
        /* Timeout lebih cepat agar user dapat notifikasi */
        if (millis() - g_connect_started_ms > 15000) {
            if (!g_fail_msg[0]) {
                set_fail("Waktu habis: cek sandi atau sinyal WiFi", true);
            } else {
                g_state = NET_FAILED;
            }
            WiFi.disconnect(false, false);
        }
        return;
    }
    if (g_state == NET_CONNECTED && st != WL_CONNECTED) {
        if (!g_fail_msg[0]) {
            set_fail("Koneksi WiFi terputus", false);
        } else {
            g_state = NET_FAILED;
            g_ip[0] = '\0';
        }
    }
}

net_state_t net_state(void)
{
    return g_state;
}

const char *net_status_text(void)
{
    switch (g_state) {
    case NET_OFF:
        return "WiFi mati";
    case NET_CONNECTING:
        return "Menyambung...";
    case NET_CONNECTED:
        return "Terhubung";
    case NET_FAILED:
        return g_fail_msg[0] ? g_fail_msg : "Gagal / putus";
    default:
        return "?";
    }
}

const char *net_ip(void)
{
    return g_ip[0] ? g_ip : "(belum)";
}

const char *net_ssid_active(void)
{
    return g_active_ssid[0] ? g_active_ssid : "(belum)";
}

const char *net_fail_message(void)
{
    return g_fail_msg;
}

bool net_fail_auth(void)
{
    return g_fail_auth;
}

void net_clear_fail(void)
{
    g_fail_msg[0] = '\0';
    g_fail_auth = false;
}

static int scan_once(void)
{
    int n = WiFi.scanNetworks(/*async=*/false, /*show_hidden=*/true);
    ESP_LOGI(TAG, "scan result n=%d", n);
    return n;
}

int net_scan(void)
{
    g_scan_n = 0;
    net_radio_on();
    delay(150);

    int n = scan_once();
    if (n <= 0) {
        delay(400);
        WiFi.scanDelete();
        n = scan_once();
    }
    if (n < 0) {
        ESP_LOGW(TAG, "scan gagal %d", n);
        WiFi.scanDelete();
        return 0;
    }
    if (n > NET_SCAN_MAX) {
        n = NET_SCAN_MAX;
    }
    for (int i = 0; i < n; i++) {
        String id = WiFi.SSID(i);
        if (id.length() == 0) {
            snprintf(g_scan_ssid[i], sizeof g_scan_ssid[i], "(tersembunyi)");
        } else {
            snprintf(g_scan_ssid[i], sizeof g_scan_ssid[i], "%s", id.c_str());
        }
        g_scan_rssi[i] = WiFi.RSSI(i);
        wifi_auth_mode_t auth = WiFi.encryptionType(i);
        g_scan_open[i] = (auth == WIFI_AUTH_OPEN) ? 1 : 0;
    }
    g_scan_n = n;
    WiFi.scanDelete();
    ESP_LOGI(TAG, "scan stored %d jaringan", g_scan_n);
    return g_scan_n;
}

int net_scan_count(void)
{
    return g_scan_n;
}

const char *net_scan_ssid(int index)
{
    if (index < 0 || index >= g_scan_n) {
        return "";
    }
    return g_scan_ssid[index];
}

int net_scan_rssi(int index)
{
    if (index < 0 || index >= g_scan_n) {
        return 0;
    }
    return g_scan_rssi[index];
}

bool net_scan_is_open(int index)
{
    if (index < 0 || index >= g_scan_n) {
        return false;
    }
    return g_scan_open[index] != 0;
}
