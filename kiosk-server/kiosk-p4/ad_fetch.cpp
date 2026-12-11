#include "ad_fetch.h"

#include "net_wifi.h"

#include <FFat.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>

static const char *kDefaultUrl = "http://kompak.fun/iklan/daftar.txt";
static const char *kSlots[] = {
    "/assets/ads/iklan-01.jpg",
    "/assets/ads/iklan-02.jpg",
    "/assets/ads/iklan-03.jpg",
};
static const char *kPngSlot = "/assets/ads/iklan-01.png";
static const char *kPart = "/assets/ads/part.jpg";

static char g_url[160];
static char g_status[180] = "Belum diunduh.";
static bool g_url_loaded = false;
static volatile bool g_busy = false;
static SemaphoreHandle_t g_mu = nullptr;
static WiFiClient g_plain;
static WiFiClientSecure g_secure;
static bool g_secure_ready = false;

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
    Serial0.println(g_status);
    unlock();
}

static void trim_copy(char *dst, size_t n, const char *src)
{
    while (src && (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n')) {
        src++;
    }
    snprintf(dst, n, "%s", src ? src : "");
    size_t len = strlen(dst);
    while (len > 0 && (dst[len - 1] == ' ' || dst[len - 1] == '\t' ||
                       dst[len - 1] == '\r' || dst[len - 1] == '\n')) {
        dst[--len] = '\0';
    }
}

static bool url_ok(const char *url)
{
    if (!url || strlen(url) < 12 || strlen(url) >= sizeof g_url) {
        return false;
    }
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
        return false;
    }
    return strchr(url, ' ') == nullptr;
}

static void ensure_loaded(void)
{
    if (g_url_loaded) {
        return;
    }
    Preferences prefs;
    prefs.begin("ads", true);
    String stored = prefs.getString("url", kDefaultUrl);
    prefs.end();
    trim_copy(g_url, sizeof g_url, stored.c_str());
    if (!url_ok(g_url)) {
        snprintf(g_url, sizeof g_url, "%s", kDefaultUrl);
    }
    g_url_loaded = true;
}

void ad_fetch_load(char *dst, size_t n)
{
    ensure_loaded();
    if (!dst || n == 0) {
        return;
    }
    snprintf(dst, n, "%s", g_url);
}

bool ad_fetch_save(const char *url)
{
    char clean[sizeof g_url];
    trim_copy(clean, sizeof clean, url);
    if (!url_ok(clean)) {
        set_status("URL harus diawali http:// atau https://, tanpa spasi.");
        return false;
    }
    Preferences prefs;
    if (!prefs.begin("ads", false)) {
        set_status("Gagal menyimpan URL.");
        return false;
    }
    size_t wrote = prefs.putString("url", clean);
    prefs.end();
    if (wrote == 0) {
        set_status("Gagal menyimpan URL.");
        return false;
    }
    snprintf(g_url, sizeof g_url, "%s", clean);
    g_url_loaded = true;
    set_status("URL tersimpan.");
    return true;
}

bool ad_fetch_busy(void)
{
    return g_busy;
}

const char *ad_fetch_status(void)
{
    static char copy[sizeof g_status];
    lock();
    snprintf(copy, sizeof copy, "%s", g_status);
    unlock();
    return copy;
}

static bool ends_with_jpg(const char *s)
{
    size_t n = strlen(s);
    return n >= 4 && strcasecmp(s + n - 4, ".jpg") == 0;
}

static bool ensure_dirs(void)
{
    if (!FFat.exists("/assets") && !FFat.mkdir("/assets")) {
        return false;
    }
    if (!FFat.exists("/assets/ads") && !FFat.mkdir("/assets/ads")) {
        return false;
    }
    return true;
}

static bool resolve_item(const char *base, const char *item, char *out, size_t n)
{
    if (strncmp(item, "http://", 7) == 0 || strncmp(item, "https://", 8) == 0) {
        return url_ok(item) && ends_with_jpg(item) && snprintf(out, n, "%s", item) > 0;
    }
    if (item[0] == '/' || strstr(item, "..") || strchr(item, '\\') || strchr(item, ' ')) {
        return false;
    }
    for (const char *p = item; *p; p++) {
        char c = *p;
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    if (!ends_with_jpg(item)) {
        return false;
    }
    const char *slash = strrchr(base, '/');
    if (!slash || slash < base + 8) {
        return false;
    }
    size_t prefix = (size_t)(slash - base + 1);
    if (prefix + strlen(item) + 1 > n) {
        return false;
    }
    memcpy(out, base, prefix);
    snprintf(out + prefix, n - prefix, "%s", item);
    return url_ok(out);
}

static int parse_manifest(const char *base, const char *text, char urls[][180], int max_n)
{
    int count = 0;
    const char *p = text;
    while (*p && count < max_n) {
        char line[180];
        size_t i = 0;
        while (*p && *p != '\n' && i + 1 < sizeof line) {
            if (*p != '\r') {
                line[i++] = *p;
            }
            p++;
        }
        line[i] = '\0';
        if (*p == '\n') {
            p++;
        }
        char *s = line;
        while (*s == ' ' || *s == '\t') {
            s++;
        }
        if (*s == '\0' || *s == '#') {
            continue;
        }
        char *item = s;
        if (*s >= '0' && *s <= '9') {
            char *sp = strchr(s, ' ');
            if (!sp) {
                sp = strchr(s, '\t');
            }
            if (sp) {
                item = sp + 1;
                while (*item == ' ' || *item == '\t') {
                    item++;
                }
            }
        }
        if (resolve_item(base, item, urls[count], 180)) {
            count++;
        }
    }
    return count;
}

static bool http_save(const char *url, const char *dest, char *err, size_t err_n)
{
    if (!g_secure_ready) {
        g_secure.setInsecure();
        g_secure_ready = true;
    }
    HTTPClient http;
    http.setTimeout(20000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    bool https = strncmp(url, "https://", 8) == 0;
    if (!(https ? http.begin(g_secure, url) : http.begin(g_plain, url))) {
        snprintf(err, err_n, "URL tidak bisa dibuka.");
        return false;
    }
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        snprintf(err, err_n, "Server menjawab %d.", code);
        http.end();
        return false;
    }
    int len = http.getSize();
    if (len == 0 || len > (int)(1024 * 1024)) {
        snprintf(err, err_n, "Ukuran gambar ditolak.");
        http.end();
        return false;
    }
    WiFiClient *stream = http.getStreamPtr();
    File out = FFat.open(dest, FILE_WRITE);
    if (!out) {
        snprintf(err, err_n, "Gagal menulis penyimpanan.");
        http.end();
        return false;
    }
    uint8_t buf[1024];
    size_t got = 0;
    bool jpeg = false;
    uint32_t start = millis();
    while (http.connected() || stream->available()) {
        if ((uint32_t)(millis() - start) > 25000UL) {
            out.close();
            FFat.remove(dest);
            snprintf(err, err_n, "Unduhan terlalu lama.");
            http.end();
            return false;
        }
        int avail = stream->available();
        if (avail <= 0) {
            delay(10);
            continue;
        }
        int n = stream->readBytes(buf, avail > (int)sizeof buf ? (int)sizeof buf : avail);
        if (n <= 0) {
            break;
        }
        if (!jpeg) {
            jpeg = n >= 2 && buf[0] == 0xFF && buf[1] == 0xD8;
            if (!jpeg) {
                out.close();
                FFat.remove(dest);
                snprintf(err, err_n, "Berkas bukan JPEG.");
                http.end();
                return false;
            }
        }
        if (got + (size_t)n > 1024UL * 1024UL) {
            out.close();
            FFat.remove(dest);
            snprintf(err, err_n, "Gambar lebih dari 1 MB.");
            http.end();
            return false;
        }
        if (out.write(buf, (size_t)n) != (size_t)n) {
            out.close();
            FFat.remove(dest);
            snprintf(err, err_n, "Penyimpanan penuh.");
            http.end();
            return false;
        }
        got += (size_t)n;
        if (len > 0 && (int)got >= len) {
            break;
        }
    }
    out.close();
    http.end();
    if (!jpeg || got < 32) {
        FFat.remove(dest);
        snprintf(err, err_n, "Gambar tidak lengkap.");
        return false;
    }
    return true;
}

static void clear_slots(void)
{
    for (size_t i = 0; i < sizeof kSlots / sizeof kSlots[0]; i++) {
        if (FFat.exists(kSlots[i])) {
            FFat.remove(kSlots[i]);
        }
    }
    if (FFat.exists(kPngSlot)) {
        FFat.remove(kPngSlot);
    }
    if (FFat.exists(kPart)) {
        FFat.remove(kPart);
    }
}

static void fetch_task(void *)
{
    char base[sizeof g_url];
    snprintf(base, sizeof base, "%s", g_url);
    char err[80];
    err[0] = '\0';

    if (!FFat.exists("/ads") && !FFat.exists("/")) {
        set_status("Penyimpanan iklan belum terpasang.");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }
    if (!ensure_dirs()) {
        set_status("Folder iklan gagal dibuat.");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }

    char urls[3][180];
    int count = 0;
    if (ends_with_jpg(base)) {
        snprintf(urls[0], sizeof urls[0], "%s", base);
        count = 1;
    } else {
        set_status("Mengunduh daftar...");
        HTTPClient http;
        http.setTimeout(15000);
        http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
        bool https = strncmp(base, "https://", 8) == 0;
        bool opened = https ? http.begin(g_secure, base) : http.begin(g_plain, base);
        if (!opened) {
            set_status("Daftar tidak bisa dibuka.");
            g_busy = false;
            vTaskDelete(nullptr);
            return;
        }
        int code = http.GET();
        if (code != HTTP_CODE_OK) {
            char msg[80];
            snprintf(msg, sizeof msg, "Daftar ditolak, kode %d.", code);
            set_status(msg);
            http.end();
            g_busy = false;
            vTaskDelete(nullptr);
            return;
        }
        String body = http.getString();
        http.end();
        if (body.length() == 0 || body.length() > 3000) {
            set_status("Daftar kosong atau terlalu panjang.");
            g_busy = false;
            vTaskDelete(nullptr);
            return;
        }
        count = parse_manifest(base, body.c_str(), urls, 3);
    }

    if (count < 1) {
        set_status("Daftar tidak berisi JPEG. Contoh baris: 10 iklan-01.jpg");
        g_busy = false;
        vTaskDelete(nullptr);
        return;
    }

    clear_slots();
    int saved = 0;
    for (int i = 0; i < count; i++) {
        char msg[96];
        snprintf(msg, sizeof msg, "Mengunduh gambar %d/%d...", i + 1, count);
        set_status(msg);
        if (!http_save(urls[i], kPart, err, sizeof err)) {
            set_status(err[0] ? err : "Gambar gagal diunduh.");
            if (FFat.exists(kPart)) {
                FFat.remove(kPart);
            }
            g_busy = false;
            vTaskDelete(nullptr);
            return;
        }
        if (FFat.exists(kSlots[i])) {
            FFat.remove(kSlots[i]);
        }
        if (!FFat.rename(kPart, kSlots[i])) {
            FFat.remove(kPart);
            set_status("Gagal menyimpan gambar.");
            g_busy = false;
            vTaskDelete(nullptr);
            return;
        }
        saved++;
    }

    char done[96];
    snprintf(done, sizeof done, "%d gambar tersimpan. Buka layar utama.", saved);
    set_status(done);
    g_busy = false;
    vTaskDelete(nullptr);
}

bool ad_fetch_start(void)
{
    ensure_loaded();
    if (g_busy) {
        set_status("Unduhan masih berjalan.");
        return false;
    }
    if (net_state() != NET_CONNECTED) {
        set_status("WiFi belum terhubung.");
        return false;
    }
    if (!url_ok(g_url)) {
        set_status("URL belum valid.");
        return false;
    }
    g_busy = true;
    set_status("Mulai mengunduh...");
    if (xTaskCreate(fetch_task, "adfetch", 16384, nullptr, 1, nullptr) != pdPASS) {
        g_busy = false;
        set_status("Task unduhan gagal dibuat.");
        return false;
    }
    return true;
}
