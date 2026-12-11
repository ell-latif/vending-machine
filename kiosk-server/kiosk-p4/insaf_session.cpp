#include "insaf_session.h"

#include "net_wifi.h"

#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *kUrl = "https://app.insaf.id/api/login";

static char g_device[32];
static char g_email[64];
static char g_pass[64];
static char g_token[280];
static char g_name[48];
static char g_status[160] = "Belum masuk ke server Insaf.";
static int g_user_id;
static bool g_loaded;
static volatile bool g_busy;
static SemaphoreHandle_t g_mu;

static void lock(void)
{
    if (!g_mu) {
        g_mu = xSemaphoreCreateMutex();
    }
    if (g_mu) {
        xSemaphoreTake(g_mu, portMAX_DELAY);
    }
}

static void unlock(void)
{
    if (g_mu) {
        xSemaphoreGive(g_mu);
    }
}

static void set_status(const char *text)
{
    lock();
    snprintf(g_status, sizeof g_status, "%s", text ? text : "");
    unlock();
    Serial0.println(g_status);
}

static void trim_copy(char *dst, size_t n, const char *src)
{
    while (src && (*src == ' ' || *src == '\t')) {
        src++;
    }
    snprintf(dst, n, "%s", src ? src : "");
    size_t len = strlen(dst);
    while (len > 0 && (dst[len - 1] == ' ' || dst[len - 1] == '\t')) {
        dst[--len] = '\0';
    }
}

static void persist(void)
{
    Preferences prefs;
    if (!prefs.begin("insafapi", false)) {
        return;
    }
    prefs.putString("dev", g_device);
    prefs.putString("mail", g_email);
    prefs.putString("pass", g_pass);
    prefs.putString("tok", g_token);
    prefs.putString("name", g_name);
    prefs.putInt("uid", g_user_id);
    prefs.end();
}

static void ensure_loaded(void)
{
    if (g_loaded) {
        return;
    }
    g_loaded = true;
    Preferences prefs;
    if (!prefs.begin("insafapi", true)) {
        return;
    }
    snprintf(g_device, sizeof g_device, "%s", prefs.getString("dev", "").c_str());
    snprintf(g_email, sizeof g_email, "%s", prefs.getString("mail", "").c_str());
    snprintf(g_pass, sizeof g_pass, "%s", prefs.getString("pass", "").c_str());
    snprintf(g_token, sizeof g_token, "%s", prefs.getString("tok", "").c_str());
    snprintf(g_name, sizeof g_name, "%s", prefs.getString("name", "").c_str());
    g_user_id = prefs.getInt("uid", 0);
    prefs.end();
    if (g_token[0] && g_user_id > 0) {
        snprintf(g_status, sizeof g_status, "Masuk: %s · %s",
                 g_name[0] ? g_name : g_email, g_device);
    }
}

static const char *after_key(const char *json, const char *key)
{
    char pat[40];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) {
        return nullptr;
    }
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    if (*p != ':') {
        return nullptr;
    }
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    return p;
}

static void copy_json_string(const char *p, char *out, size_t n)
{
    if (!out || n == 0) {
        return;
    }
    out[0] = '\0';
    if (!p || *p != '"') {
        return;
    }
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < n) {
        if (*p == '\\' && p[1]) {
            p++;
            out[i++] = (*p == 'n') ? '\n' : *p;
        } else {
            out[i++] = *p;
        }
        p++;
    }
    out[i] = '\0';
}

static bool device_allowed(const char *json, const char *device, char *err, size_t err_n)
{
    const char *scan = strstr(json, "\"allowDevice\"");
    if (!scan) {
        snprintf(err, err_n, "Server tidak mengirim daftar mesin.");
        return false;
    }
    bool saw = false;
    while ((scan = strstr(scan, "\"id_device\"")) != nullptr) {
        const char *value = after_key(scan, "id_device");
        char id[40];
        copy_json_string(value, id, sizeof id);
        if (!id[0]) {
            scan += 11;
            continue;
        }
        saw = true;
        if (strcasecmp(id, "all") == 0) {
            return true;
        }
        if (strcmp(id, device) == 0) {
            const char *window_end = scan + 180;
            const char *status_at = strstr(scan, "\"status\"");
            char status[24];
            status[0] = '\0';
            if (status_at && status_at < window_end) {
                copy_json_string(after_key(status_at, "status"), status, sizeof status);
            }
            if (strcasecmp(status, "allow") == 0) {
                return true;
            }
            char note[80];
            note[0] = '\0';
            const char *ket = strstr(scan, "\"keterangan\"");
            if (ket && ket < window_end) {
                copy_json_string(after_key(ket, "keterangan"), note, sizeof note);
            }
            snprintf(err, err_n, "%s", note[0] ? note : "Mesin tidak tersedia untuk akun ini.");
            return false;
        }
        scan += 11;
    }
    snprintf(err, err_n, "%s", saw ? "Akun tidak terdaftar di mesin ini."
                                   : "Server tidak mengirim daftar mesin.");
    return false;
}

static void json_escape(char *dst, size_t n, const char *src)
{
    size_t i = 0;
    if (!src) {
        src = "";
    }
    while (*src && i + 2 < n) {
        if (*src == '"' || *src == '\\') {
            dst[i++] = '\\';
        }
        dst[i++] = *src++;
    }
    dst[i] = '\0';
}

static void login_task(void *)
{
    char device[32];
    char email[64];
    char pass[64];
    lock();
    snprintf(device, sizeof device, "%s", g_device);
    snprintf(email, sizeof email, "%s", g_email);
    snprintf(pass, sizeof pass, "%s", g_pass);
    unlock();

    char email_e[96];
    char pass_e[96];
    json_escape(email_e, sizeof email_e, email);
    json_escape(pass_e, sizeof pass_e, pass);
    char body[220];
    snprintf(body, sizeof body, "{\"email\":\"%s\",\"password\":\"%s\"}", email_e, pass_e);

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(20000);
    if (!http.begin(client, kUrl)) {
        set_status("Server Insaf tidak bisa dibuka.");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    http.addHeader("Accept", "application/json");
    http.addHeader("Content-Type", "application/json");
    int code = http.POST((uint8_t *)body, strlen(body));
    String body_text = http.getString();
    http.end();
    if (code <= 0) {
        set_status("Tidak terjangkau app.insaf.id. Cek WiFi.");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    if (body_text.length() > 12000) {
        set_status("Jawaban server terlalu panjang.");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    char *payload = (char *)malloc(body_text.length() + 1);
    if (!payload) {
        set_status("Memori tidak cukup untuk jawaban server.");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    memcpy(payload, body_text.c_str(), body_text.length() + 1);

    if (code != 200) {
        char message[100];
        copy_json_string(after_key(payload, "message"), message, sizeof message);
        if (code == 401) {
            set_status(message[0] ? message : "Login gagal. Email atau sandi salah.");
        } else if (code == 403) {
            set_status(message[0] ? message : "Akun ini tidak boleh masuk.");
        } else {
            char line[140];
            snprintf(line, sizeof line, "Server menjawab %d. %s", code, message);
            set_status(line);
        }
        free(payload);
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }

    char token[sizeof g_token];
    char name[sizeof g_name];
    copy_json_string(after_key(payload, "access_token"), token, sizeof token);
    const char *user = strstr(payload, "\"user\"");
    const char *id_at = user ? strstr(user, "\"id\"") : nullptr;
    int user_id = id_at ? atoi(after_key(id_at, "id")) : 0;
    const char *name_at = user ? strstr(user, "\"name\"") : nullptr;
    copy_json_string(name_at ? after_key(name_at, "name") : nullptr, name, sizeof name);

    char err[120];
    if (!token[0] || user_id <= 0) {
        set_status("Jawaban login tidak berisi token atau id petugas.");
        free(payload);
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    if (!device_allowed(payload, device, err, sizeof err)) {
        set_status(err);
        free(payload);
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    free(payload);

    lock();
    snprintf(g_token, sizeof g_token, "%s", token);
    snprintf(g_name, sizeof g_name, "%s", name[0] ? name : email);
    g_user_id = user_id;
    char line[160];
    snprintf(line, sizeof line, "Masuk: %s · %s", g_name, g_device);
    snprintf(g_status, sizeof g_status, "%s", line);
    persist();
    unlock();
    Serial0.println(line);
    g_busy = false;
    vTaskDelete(nullptr);
}

void insaf_session_load(char *device, size_t device_n, char *email, size_t email_n, char *pass, size_t pass_n)
{
    ensure_loaded();
    lock();
    if (device && device_n) {
        snprintf(device, device_n, "%s", g_device);
    }
    if (email && email_n) {
        snprintf(email, email_n, "%s", g_email);
    }
    if (pass && pass_n) {
        snprintf(pass, pass_n, "%s", g_pass);
    }
    unlock();
}

bool insaf_login_start(const char *device, const char *email, const char *pass)
{
    ensure_loaded();
    if (g_busy) {
        set_status("Login masih berjalan.");
        return false;
    }
    if (net_state() != NET_CONNECTED) {
        set_status("Sambungkan WiFi dulu.");
        return false;
    }
    char device_b[32];
    char email_b[64];
    char pass_b[64];
    trim_copy(device_b, sizeof device_b, device);
    trim_copy(email_b, sizeof email_b, email);
    trim_copy(pass_b, sizeof pass_b, pass);
    if (!device_b[0]) {
        set_status("Isi ID perangkat dulu.");
        return false;
    }
    if (!email_b[0] || !pass_b[0]) {
        set_status("Email dan kata sandi wajib.");
        return false;
    }
    lock();
    snprintf(g_device, sizeof g_device, "%s", device_b);
    snprintf(g_email, sizeof g_email, "%s", email_b);
    snprintf(g_pass, sizeof g_pass, "%s", pass_b);
    persist();
    unlock();
    g_busy = true;
    set_status("Menghubungi app.insaf.id...");
    if (xTaskCreate(login_task, "insaf", 12288, nullptr, 1, nullptr) != pdPASS) {
        g_busy = false;
        set_status("Gagal memulai login.");
        return false;
    }
    return true;
}

void insaf_logout(void)
{
    ensure_loaded();
    lock();
    g_token[0] = '\0';
    g_name[0] = '\0';
    g_user_id = 0;
    snprintf(g_status, sizeof g_status, "Sesi server diputus. ID mesin dan email tetap tersimpan.");
    persist();
    unlock();
}

bool insaf_busy(void)
{
    return g_busy;
}

const char *insaf_status(void)
{
    ensure_loaded();
    return g_status;
}

bool insaf_logged_in(void)
{
    ensure_loaded();
    return g_token[0] && g_user_id > 0 && g_device[0];
}

const char *insaf_user_name(void)
{
    ensure_loaded();
    return g_name;
}

int insaf_user_id(void)
{
    ensure_loaded();
    return g_user_id;
}

const char *insaf_device_id(void)
{
    ensure_loaded();
    return g_device;
}

const char *insaf_token(void)
{
    ensure_loaded();
    return g_token;
}
