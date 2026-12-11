#include "net_wifi.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp_wifi.h>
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
static bool g_scanning;
static int g_scan_result = -2;
static char g_saved_ssid[NET_SSID_MAX + 1];
static char g_saved_pass[NET_PASS_MAX + 1];
static char g_try_ssid[NET_SSID_MAX + 1];
static char g_try_pass[NET_PASS_MAX + 1];
static int g_attempt;
static uint8_t g_last_reason;
static bool g_retry_pending;
static bool g_user_off;
static uint32_t g_retry_after;
static uint32_t g_suppress_until;
static uint32_t g_next_auto;
static bool g_radio_ready;

static void load_saved(void)
{
    Preferences prefs;
    prefs.begin("wifi", true);
    String ssid = prefs.getString("ssid", "");
    String pass = prefs.getString("pass", "");
    prefs.end();
    snprintf(g_saved_ssid, sizeof g_saved_ssid, "%s", ssid.c_str());
    snprintf(g_saved_pass, sizeof g_saved_pass, "%s", pass.c_str());
}

void net_save(const char *ssid, const char *pass)
{
    snprintf(g_saved_ssid, sizeof g_saved_ssid, "%s", ssid ? ssid : "");
    snprintf(g_saved_pass, sizeof g_saved_pass, "%s", pass ? pass : "");
    Preferences prefs;
    prefs.begin("wifi", false);
    prefs.putString("ssid", g_saved_ssid);
    prefs.putString("pass", g_saved_pass);
    prefs.end();
}

const char *net_saved_ssid(void)
{
    return g_saved_ssid;
}

const char *net_saved_pass(void)
{
    return g_saved_pass;
}

static void set_fail(const char *msg, bool auth)
{
    snprintf(g_fail_msg, sizeof g_fail_msg, "%s", msg ? msg : "Gagal tersambung");
    g_fail_auth = auth;
    g_state = NET_FAILED;
    g_ip[0] = '\0';
    ESP_LOGW(TAG, "fail auth=%d: %s", (int)auth, g_fail_msg);
}

static bool reason_is_auth(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_802_1X_AUTH_FAILED:
    case WIFI_REASON_MIC_FAILURE:
    case WIFI_REASON_AUTH_EXPIRE:
    case 210: /* WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY */
    case 211: /* WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD */
        return true;
    default:
        return false;
    }
}

static void finish_fail(void)
{
    if (reason_is_auth(g_last_reason)) {
        set_fail("Sandi WiFi salah atau sudah diubah", true);
    } else if (g_last_reason == WIFI_REASON_NO_AP_FOUND) {
        set_fail("Jaringan tidak ditemukan (di luar jangkauan)", false);
    } else if (g_last_reason == WIFI_REASON_BEACON_TIMEOUT) {
        set_fail("Sinyal lemah / beacon hilang", false);
    } else if (g_last_reason == WIFI_REASON_ASSOC_FAIL || g_last_reason == WIFI_REASON_CONNECTION_FAIL) {
        set_fail("Gagal bergabung ke jaringan", false);
    } else {
        set_fail("Gagal tersambung: cek sandi atau sinyal", g_last_reason != 0);
    }
    g_retry_pending = false;
    if (!g_user_off && g_saved_ssid[0]) {
        g_next_auto = millis() + 20000;
    }
}

static void arm_begin(void)
{
    g_attempt++;
    net_clear_fail();
    net_radio_on();
    snprintf(g_active_ssid, sizeof g_active_ssid, "%s", g_try_ssid);
    g_ip[0] = '\0';
    g_state = NET_CONNECTING;
    g_connect_started_ms = millis();
    g_retry_pending = false;
    /* Putus dari WiFi.disconnect() sendiri sering datang terlambat.
       Jangan persempit jendela abaikan, nanti dihitung sebagai gagal. */
    g_suppress_until = millis() + 2500;
    if (g_attempt > 1) {
        WiFi.disconnect(false, false);
        delay(150);
    }
    Serial0.printf("wifi menyambung percobaan %d ssid=%s\n", g_attempt, g_try_ssid);
    if (g_try_pass[0]) {
        WiFi.begin(g_try_ssid, g_try_pass);
    } else {
        WiFi.begin(g_try_ssid);
    }
}

static void on_wifi_arduino(arduino_event_id_t event, arduino_event_info_t info)
{
    if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        return;
    }
    /* Pemindaian memutus percobaan sambung. Jangan anggap itu SSID hilang. */
    if (g_scanning || millis() < g_suppress_until) {
        return;
    }

    uint8_t reason = info.wifi_sta_disconnected.reason;
    if (!reason) {
        reason = WIFI_REASON_UNSPECIFIED;
    }
    if (reason == WIFI_REASON_ASSOC_LEAVE) {
        return;
    }
    Serial0.printf("wifi putus alasan=%u percobaan=%d\n", (unsigned)reason, g_attempt);
    g_last_reason = reason;

    if (g_state == NET_CONNECTED && !g_user_off && g_saved_ssid[0]) {
        g_state = NET_CONNECTING;
        g_attempt = 0;
        g_connect_started_ms = millis();
        g_retry_pending = true;
        g_retry_after = millis() + 1000;
        return;
    }
    if (g_state != NET_CONNECTING) {
        return;
    }
    /* Percobaan pertama pada C6 sering putus sekali, percobaan berikutnya berhasil. */
    if (g_attempt < 3) {
        g_retry_pending = true;
        g_retry_after = millis() + 700;
        return;
    }
    finish_fail();
}

static bool sta_mac_ready(uint8_t mac[6])
{
    memset(mac, 0, 6);
    if (esp_wifi_get_mac(WIFI_IF_STA, mac) != ESP_OK) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (mac[i]) {
            return true;
        }
    }
    return false;
}

void net_radio_on(void)
{
    if (g_radio_ready) {
        return;
    }
    /* Jangan WiFi.mode(WIFI_OFF): pada P4 itu memutus koprosesor C6,
       dan pindaian berikutnya kembali kosong. */
    wifi_mode_t mode = WiFi.getMode();
    if (mode != WIFI_MODE_STA && mode != WIFI_MODE_APSTA) {
        WiFi.persistent(false);
        WiFi.setAutoReconnect(false);
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);
    } else {
        WiFi.persistent(false);
        WiFi.setAutoReconnect(false);
        WiFi.setSleep(false);
    }

    uint8_t mac[6];
    uint32_t t0 = millis();
    while (!sta_mac_ready(mac) && millis() - t0 < 8000) {
        delay(200);
    }
    Serial0.printf("wifi mac %02X:%02X:%02X:%02X:%02X:%02X\n",
                   mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    /* 80 * 0,25 dBm = 20 dBm. Nilai 0 membuat daya pancar 0 dBm. */
    wifi_country_t country = {};
    memcpy(country.cc, "ID", 2);
    country.schan = 1;
    country.nchan = 13;
    country.max_tx_power = 80;
    country.policy = WIFI_COUNTRY_POLICY_MANUAL;
    esp_err_t err = esp_wifi_set_country(&country);
    wifi_country_t got = {};
    esp_wifi_get_country(&got);
    Serial0.printf("wifi country err=%d cc=%c%c nchan=%u pwr=%d\n",
                   (int)err, got.cc[0], got.cc[1], (unsigned)got.nchan, (int)got.max_tx_power);
    g_radio_ready = sta_mac_ready(mac);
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

    load_saved();
    g_user_off = false;
    if (!g_saved_ssid[0]) {
        g_state = NET_OFF;
        return;
    }
    net_connect(g_saved_ssid, g_saved_pass);
}

void net_connect(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) {
        net_disconnect();
        return;
    }
    g_user_off = false;
    g_next_auto = 0;
    snprintf(g_try_ssid, sizeof g_try_ssid, "%s", ssid);
    snprintf(g_try_pass, sizeof g_try_pass, "%s", pass ? pass : "");
    g_attempt = 0;
    g_last_reason = 0;
    g_retry_pending = false;
    arm_begin();
}

void net_disconnect(void)
{
    g_user_off = true;
    g_retry_pending = false;
    g_next_auto = 0;
    WiFi.disconnect(true, true);
    g_state = NET_OFF;
    g_ip[0] = '\0';
    g_active_ssid[0] = '\0';
    net_clear_fail();
}

void net_poll(void)
{
    if (g_user_off || g_scanning) {
        return;
    }
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
        if (g_state != NET_CONNECTED) {
            Serial0.printf("wifi terhubung ip=%s\n", WiFi.localIP().toString().c_str());
            net_clear_fail();
        }
        g_state = NET_CONNECTED;
        g_attempt = 0;
        g_retry_pending = false;
        g_next_auto = 0;
        snprintf(g_ip, sizeof g_ip, "%s", WiFi.localIP().toString().c_str());
        return;
    }
    if (g_state == NET_CONNECTING) {
        bool timed = millis() - g_connect_started_ms > 8000;
        if ((g_retry_pending && millis() >= g_retry_after) || timed) {
            if (g_attempt < 3) {
                arm_begin();
            } else {
                finish_fail();
                WiFi.disconnect(false, false);
            }
        }
        return;
    }
    if (g_state == NET_CONNECTED) {
        g_state = NET_CONNECTING;
        g_attempt = 0;
        g_connect_started_ms = millis();
        g_retry_pending = true;
        g_retry_after = millis() + 1000;
        g_ip[0] = '\0';
        return;
    }
    if (g_state == NET_FAILED && g_saved_ssid[0] && g_next_auto && millis() >= g_next_auto) {
        net_connect(g_saved_ssid, g_saved_pass);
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

static int scan_raw(const char *tag, uint8_t channel, bool passive)
{
    wifi_scan_config_t config;
    memset(&config, 0, sizeof config);
    config.channel = channel;
    config.show_hidden = true;
    if (passive) {
        config.scan_type = WIFI_SCAN_TYPE_PASSIVE;
        config.scan_time.passive = channel ? 300 : 360;
    } else {
        config.scan_type = WIFI_SCAN_TYPE_ACTIVE;
        config.scan_time.active.min = 100;
        config.scan_time.active.max = channel ? 200 : 280;
    }
    uint32_t t0 = millis();
    esp_err_t err = esp_wifi_scan_start(&config, true);
    uint16_t ap_num = 0;
    if (err == ESP_OK) {
        esp_wifi_scan_get_ap_num(&ap_num);
    }
    Serial0.printf("wifi %s ch=%u err=%s n=%u dt=%lu\n",
                   tag, (unsigned)channel, esp_err_to_name(err), (unsigned)ap_num,
                   (unsigned long)(millis() - t0));
    if (err != ESP_OK) {
        return -2;
    }
    if (ap_num == 0) {
        return 0;
    }
    uint16_t n = ap_num;
    if (n > NET_SCAN_MAX) {
        n = NET_SCAN_MAX;
    }
    wifi_ap_record_t *recs = (wifi_ap_record_t *)calloc(n, sizeof(wifi_ap_record_t));
    if (!recs) {
        return 0;
    }
    if (esp_wifi_scan_get_ap_records(&n, recs) != ESP_OK) {
        free(recs);
        return 0;
    }
    g_scan_n = 0;
    for (uint16_t i = 0; i < n && g_scan_n < NET_SCAN_MAX; i++) {
        int slot = g_scan_n;
        if (recs[i].ssid[0] == 0) {
            snprintf(g_scan_ssid[slot], sizeof g_scan_ssid[slot], "(tersembunyi)");
        } else {
            snprintf(g_scan_ssid[slot], sizeof g_scan_ssid[slot], "%s", (const char *)recs[i].ssid);
        }
        g_scan_rssi[slot] = recs[i].rssi;
        g_scan_open[slot] = (recs[i].authmode == WIFI_AUTH_OPEN) ? 1 : 0;
        Serial0.printf("wifi ap %d ch=%u rssi=%d %s\n",
                       slot, (unsigned)recs[i].primary, recs[i].rssi, g_scan_ssid[slot]);
        g_scan_n++;
    }
    free(recs);
    return g_scan_n;
}

int net_scan(void)
{
    g_scan_n = 0;
    g_scanning = true;
    net_clear_fail();
    if (g_state == NET_CONNECTING || g_state == NET_FAILED) {
        WiFi.disconnect(false, false);
        g_state = NET_OFF;
        delay(200);
    }
    net_radio_on();
    /* Hentikan sambungan yang sedang jalan. Jangan hapus sandi tersimpan. */
    WiFi.disconnect(false, false);
    delay(400);
    Serial0.printf("wifi status sebelum pindai=%d\n", (int)WiFi.status());

    int n = scan_raw("pasif", 0, true);
    if (n <= 0) {
        delay(800);
        WiFi.disconnect(false, false);
        delay(300);
        n = scan_raw("pasif2", 0, true);
    }
    g_scanning = false;
    g_scan_result = n;
    if (n < 0) {
        g_scan_n = 0;
        return 0;
    }
    return g_scan_n;
}

const char *net_scan_hint(void)
{
    if (g_scan_result == -2) {
        return "";
    }
    if (g_scan_result < 0) {
        return "Pemindaian gagal. Radio belum siap, ketuk Pindai jaringan lagi.";
    }
    if (g_scan_result == 0) {
        return "Radio menyala, tetapi tidak ada WiFi 2,4 GHz yang tertangkap. Nyalakan pita 2,4 GHz di router, lalu pindai lagi.";
    }
    return "";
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
