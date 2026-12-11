#include "insaf_qris.h"

#include "insaf_session.h"
#include "net_wifi.h"

#include "libs/tjpgd/tjpgd.h"

extern "C" unsigned lodepng_decode32(unsigned char ** out, unsigned * w, unsigned * h,
                                     const unsigned char * in, size_t insize);
extern "C" const char *lodepng_error_text(unsigned code);

#include <FFat.h>
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <esp_cache.h>
#include <esp_heap_caps.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *kBase = "https://app.insaf.id/api";

static SemaphoreHandle_t g_mu;
static volatile int g_gen;
static insaf_qr_phase_t g_phase = INSAF_QR_IDLE;
static char g_qr[8192];
static char g_order[40];
static char g_message[160] = "Mengambil QR dari server Insaf...";
static uint8_t *g_px;
static lv_image_dsc_t g_dsc;
static char g_file_lv[48];

static void qris_remove_files(void)
{
    g_file_lv[0] = '\0';
    if (FFat.exists("/assets/qris.png")) {
        FFat.remove("/assets/qris.png");
    }
    if (FFat.exists("/assets/qris.jpg")) {
        FFat.remove("/assets/qris.jpg");
    }
    if (FFat.exists("/assets/qris.part")) {
        FFat.remove("/assets/qris.part");
    }
}

static void clear_image_locked(void)
{
    if (g_px) {
        heap_caps_free(g_px);
        g_px = nullptr;
    }
    memset(&g_dsc, 0, sizeof g_dsc);
    qris_remove_files();
}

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

static bool live(int gen)
{
    return gen == g_gen;
}

static void set_progress(int gen, const char *text)
{
    lock();
    if (live(gen)) {
        snprintf(g_message, sizeof g_message, "%s", text ? text : "");
    }
    unlock();
}

static void set_fail(int gen, const char *text)
{
    lock();
    if (live(gen)) {
        g_phase = INSAF_QR_FAIL;
        snprintf(g_message, sizeof g_message, "%s", text ? text : "QRIS gagal.");
        g_qr[0] = '\0';
    }
    unlock();
    Serial0.println(text ? text : "QRIS gagal.");
}

static const char *after_key(const char *json, const char *key)
{
    char pat[48];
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

static bool copy_json_string(const char *p, char *out, size_t n)
{
    if (!out || n == 0) {
        return false;
    }
    out[0] = '\0';
    if (!p || *p != '"') {
        return false;
    }
    p++;
    size_t i = 0;
    while (*p && *p != '"') {
        char ch;
        if (*p == '\\' && p[1]) {
            p++;
            ch = (*p == 'n') ? '\n' : *p;
        } else {
            ch = *p;
        }
        if (i + 1 >= n) {
            out[0] = '\0';
            return false;
        }
        out[i++] = ch;
        p++;
    }
    out[i] = '\0';
    return *p == '"';
}

static void url_encode(char *dst, size_t n, const char *src)
{
    static const char *hex = "0123456789ABCDEF";
    size_t i = 0;
    if (!src) {
        src = "";
    }
    for (; *src && i + 1 < n; src++) {
        unsigned char c = (unsigned char)*src;
        bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        if (plain) {
            dst[i++] = (char)c;
        } else if (i + 3 < n) {
            dst[i++] = '%';
            dst[i++] = hex[c >> 4];
            dst[i++] = hex[c & 15];
        }
    }
    dst[i] = '\0';
}

static char *http_get(const char *url, const char *token, int *code_out)
{
    *code_out = 0;
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(20000);
    if (!http.begin(client, url)) {
        return nullptr;
    }
    http.addHeader("Accept", "application/json");
    if (token && token[0]) {
        char auth[360];
        snprintf(auth, sizeof auth, "Bearer %s", token);
        http.addHeader("Authorization", auth);
    }
    int code = http.GET();
    *code_out = code;
    if (code <= 0) {
        http.end();
        return nullptr;
    }
    String body = http.getString();
    http.end();
    if (body.length() == 0 || body.length() > 48000) {
        return nullptr;
    }
    char *payload = (char *)malloc(body.length() + 1);
    if (!payload) {
        return nullptr;
    }
    memcpy(payload, body.c_str(), body.length() + 1);
    return payload;
}

static bool status_ok(const char *json)
{
    char status[24];
    copy_json_string(after_key(json, "status"), status, sizeof status);
    return strcasecmp(status, "sukses") == 0 || strcasecmp(status, "success") == 0;
}

static void copy_message(const char *json, char *dst, size_t n, const char *fallback)
{
    char message[120];
    message[0] = '\0';
    copy_json_string(after_key(json, "message"), message, sizeof message);
    if (!message[0]) {
        copy_json_string(after_key(json, "error"), message, sizeof message);
    }
    snprintf(dst, n, "%s", message[0] ? message : fallback);
}

static bool paid_status(const char *status)
{
    return strcasecmp(status, "success") == 0 || strcasecmp(status, "paid") == 0 ||
           strcasecmp(status, "settlement") == 0;
}

static bool dead_status(const char *status)
{
    return strcasecmp(status, "failed") == 0 || strcasecmp(status, "cancelled") == 0 ||
           strcasecmp(status, "canceled") == 0 || strcasecmp(status, "expired") == 0 ||
           strcasecmp(status, "expire") == 0;
}

static const char *object_end(const char *p)
{
    if (!p || *p != '{') {
        return nullptr;
    }
    int depth = 0;
    bool in_str = false;
    for (; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) {
                p++;
                continue;
            }
            if (*p == '"') {
                in_str = false;
            }
            continue;
        }
        if (*p == '"') {
            in_str = true;
        } else if (*p == '{') {
            depth++;
        } else if (*p == '}') {
            if (--depth == 0) {
                return p;
            }
        }
    }
    return nullptr;
}

static bool take_string(const char *start, const char *end, const char *key, char *out, size_t n)
{
    if (out && n) {
        out[0] = '\0';
    }
    if (!start || !end || end <= start || !key) {
        return false;
    }
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    size_t pat_len = strlen(pat);
    for (const char *p = start; p + pat_len < end; p++) {
        if (memcmp(p, pat, pat_len) != 0) {
            continue;
        }
        const char *value = after_key(p, key);
        if (!value || value >= end) {
            return false;
        }
        return copy_json_string(value, out, n);
    }
    return false;
}

static bool is_http_url(const char *text)
{
    return text && (strncmp(text, "https://", 8) == 0 || strncmp(text, "http://", 7) == 0);
}

static bool is_data_image_url(const char *text)
{
    return text && strncmp(text, "data:image", 10) == 0;
}

static bool is_emv_payload(const char *text)
{
    return text && strncmp(text, "000201", 6) == 0 && strlen(text) >= 20;
}

static bool json_pick_string(const char *json, const char *key, char *out, size_t n,
                             bool (*accept)(const char *))
{
    if (!json || !key || !out || n == 0) {
        return false;
    }
    out[0] = '\0';
    char pat[40];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    size_t pat_len = strlen(pat);
    bool ok = false;
    for (const char *scan = json; (scan = strstr(scan, pat)) != nullptr; scan += pat_len) {
        char tmp[8192];
        tmp[0] = '\0';
        if (!copy_json_string(after_key(scan, key), tmp, sizeof tmp) || !tmp[0]) {
            continue;
        }
        if (accept && !accept(tmp)) {
            continue;
        }
        snprintf(out, n, "%s", tmp);
        ok = true;
        if (accept == is_emv_payload) {
            break;
        }
    }
    return ok;
}

static bool emv_from_bytes(const uint8_t *bytes, size_t len, char *out, size_t n)
{
    if (!bytes || !len || !out || n == 0) {
        return false;
    }
    const char *hay = (const char *)bytes;
    const char *found = strstr(hay, "000201");
    if (!found) {
        return false;
    }
    size_t off = (size_t)(found - hay);
    if (off > 256) {
        return false;
    }
    size_t i = 0;
    while (found[i] && i + 1 < n) {
        unsigned char c = (unsigned char)found[i];
        if (c < 32 || c > 126) {
            break;
        }
        out[i++] = (char)c;
    }
    out[i] = '\0';
    return is_emv_payload(out);
}

static int b64_value(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    return -1;
}

static uint8_t *decode_data_url(const char *url, size_t *out_n)
{
    *out_n = 0;
    const char *comma = strchr(url, ',');
    if (!comma) {
        return nullptr;
    }
    comma++;
    size_t txt_len = strlen(comma);
    size_t max = (txt_len * 3U) / 4U + 4U;
    uint8_t *buf = (uint8_t *)heap_caps_malloc(max, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        return nullptr;
    }
    size_t o = 0;
    int acc = 0;
    int bits = 0;
    for (const char *p = comma; *p; p++) {
        if (*p == '=') {
            break;
        }
        int v = b64_value(*p);
        if (v < 0) {
            continue;
        }
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o < max) {
                buf[o++] = (uint8_t)((acc >> bits) & 0xFF);
            }
        }
    }
    if (o < 32) {
        heap_caps_free(buf);
        return nullptr;
    }
    *out_n = o;
    return buf;
}

static bool debug_blob_save(const char *path, const void *data, size_t len)
{
    if (!path || !data || len == 0) {
        return false;
    }
    if (len > 65536) {
        len = 65536;
    }
    if (!FFat.exists("/assets")) {
        FFat.mkdir("/assets");
    }
    File f = FFat.open(path, FILE_WRITE);
    if (!f) {
        Serial0.printf("QRIS_DBG gagal tulis %s\n", path);
        return false;
    }
    size_t wrote = f.write((const uint8_t *)data, len);
    f.close();
    Serial0.printf("QRIS_DBG simpan %s (%u/%u byte)\n", path, (unsigned)wrote, (unsigned)len);
    return wrote == len;
}

static void debug_log_bytes(const char *tag, const uint8_t *data, size_t len)
{
    if (!data || !len) {
        Serial0.printf("%s kosong\n", tag);
        return;
    }
    Serial0.printf("%s len=%u tipe=", tag, (unsigned)len);
    if (len >= 4 && data[0] == 'R' && data[1] == 'I' && data[2] == 'F' && data[3] == 'F') {
        Serial0.print("RIFF/WebP?");
    } else if (len >= 3 && data[0] == 'G' && data[1] == 'I' && data[2] == 'F') {
        Serial0.print("GIF");
    } else if (len >= 8 && data[0] == 0x89 && data[1] == 'P') {
        Serial0.print("PNG");
    } else if (len >= 2 && data[0] == 0xFF && data[1] == 0xD8) {
        Serial0.print("JPEG");
    } else if (data[0] == '<') {
        Serial0.print("HTML/XML");
    } else if (data[0] == '{') {
        Serial0.print("JSON/teks");
    } else {
        Serial0.print("lain");
    }
    Serial0.printf(" awal=%02X%02X%02X%02X\n", data[0], len > 1 ? data[1] : 0, len > 2 ? data[2] : 0,
                   len > 3 ? data[3] : 0);
    char line[121];
    size_t show = len < 200 ? len : 200;
    for (size_t i = 0; i < show; i += 120) {
        size_t n = show - i;
        if (n > 120) {
            n = 120;
        }
        memcpy(line, data + i, n);
        line[n] = '\0';
        Serial0.printf("%s_txt|%s\n", tag, line);
    }
}

static void debug_log_field(const char *name, const char *value)
{
    if (!value || !value[0]) {
        Serial0.printf("QRIS_FLD %s=(kosong)\n", name);
        return;
    }
    size_t len = strlen(value);
    Serial0.printf("QRIS_FLD %s len=%u emv=%d url=%d\n", name, (unsigned)len,
                   is_emv_payload(value) ? 1 : 0, is_http_url(value) ? 1 : 0);
    size_t show = len < 160 ? len : 160;
    char head[161];
    memcpy(head, value, show);
    head[show] = '\0';
    Serial0.printf("QRIS_FLD %s|%s\n", name, head);
    if (len > show) {
        Serial0.printf("QRIS_FLD %s|...(+%u)\n", name, (unsigned)(len - show));
    }
}

static bool qris_write_asset_file(const uint8_t *data, size_t len, const char *ff_path)
{
    if (!data || len < 16 || !ff_path) {
        return false;
    }
    if (!FFat.exists("/assets")) {
        FFat.mkdir("/assets");
    }
    File f = FFat.open("/assets/qris.part", FILE_WRITE);
    if (!f) {
        return false;
    }
    size_t wrote = f.write(data, len);
    f.close();
    if (wrote != len) {
        FFat.remove("/assets/qris.part");
        return false;
    }
    if (!FFat.rename("/assets/qris.part", ff_path)) {
        FFat.remove("/assets/qris.part");
        return false;
    }
    Serial0.printf("QRIS file saved %s (%u bytes)\n", ff_path, (unsigned)len);
    return true;
}

static bool qris_save_file(const uint8_t *data, size_t len, const char *lv_path, const char *ff_path)
{
    if (!qris_write_asset_file(data, len, ff_path)) {
        return false;
    }
    snprintf(g_file_lv, sizeof g_file_lv, "%s", lv_path ? lv_path : "");
    return g_file_lv[0] != '\0';
}

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static int hex_nibble(int c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* Winpay mengirim Transfer-Encoding: chunked. Baca stream mentah jadi
 * "f8d\\r\\n" + PNG + "\\r\\n<ukuran>\\r\\n" di tengah file → CRC PNG rusak. */
static uint8_t *http_dechunk(const uint8_t *in, size_t n, size_t *out_n)
{
    *out_n = 0;
    if (!in || n < 8 || hex_nibble(in[0]) < 0) {
        return nullptr;
    }
    uint8_t *out = (uint8_t *)heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!out) {
        out = (uint8_t *)malloc(n);
    }
    if (!out) {
        return nullptr;
    }
    size_t i = 0;
    size_t w = 0;
    while (i < n) {
        size_t chunk = 0;
        bool any = false;
        while (i < n) {
            int h = hex_nibble(in[i]);
            if (h < 0) {
                break;
            }
            any = true;
            chunk = (chunk << 4) + (size_t)h;
            if (chunk > n) {
                heap_caps_free(out);
                return nullptr;
            }
            i++;
        }
        if (!any) {
            heap_caps_free(out);
            return nullptr;
        }
        while (i + 1 < n && !(in[i] == '\r' && in[i + 1] == '\n')) {
            i++;
        }
        if (i + 1 >= n || in[i] != '\r' || in[i + 1] != '\n') {
            heap_caps_free(out);
            return nullptr;
        }
        i += 2;
        if (chunk == 0) {
            break;
        }
        if (i + chunk > n) {
            heap_caps_free(out);
            return nullptr;
        }
        memcpy(out + w, in + i, chunk);
        w += chunk;
        i += chunk;
        if (i + 1 < n && in[i] == '\r' && in[i + 1] == '\n') {
            i += 2;
        }
    }
    if (w < 32) {
        heap_caps_free(out);
        return nullptr;
    }
    *out_n = w;
    return out;
}

static uint8_t *download_url(const char *url, size_t *out_n)
{
    *out_n = 0;
    bool https = strncmp(url, "https://", 8) == 0;
    WiFiClientSecure secure;
    WiFiClient plain;
    HTTPClient http;
    http.setTimeout(20000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    bool begun = https ? (secure.setInsecure(), http.begin(secure, url)) : http.begin(plain, url);
    if (!begun) {
        return nullptr;
    }
    http.addHeader("Accept", "image/png,image/jpeg,application/octet-stream,*/*");
    http.setUserAgent("Insaf-Kiosk/1.0");
    int code = http.GET();
    if (code != 200) {
        Serial0.printf("QRIS download http=%d\n", code);
        http.end();
        return nullptr;
    }
    int total = http.getSize();
    const size_t cap = 512000;
    size_t want = (total > 0 && (size_t)total <= cap) ? (size_t)total : cap;
    WiFiClient *stream = http.getStreamPtr();
    uint8_t *buf = (uint8_t *)heap_caps_malloc(want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        buf = (uint8_t *)malloc(want);
    }
    if (!buf || !stream) {
        heap_caps_free(buf);
        http.end();
        return nullptr;
    }
    size_t n = 0;
    uint32_t last = millis();
    while (n < want && (millis() - last) < 25000) {
        if (stream->available()) {
            int got = stream->readBytes((char *)buf + n, want - n);
            if (got > 0) {
                n += (size_t)got;
                last = millis();
            }
        } else if (!http.connected() && !stream->available()) {
            break;
        } else if (total > 0 && n >= (size_t)total) {
            break;
        } else {
            delay(5);
        }
    }
    http.end();
    Serial0.printf("QRIS download bytes=%u magic=%02X%02X%02X%02X\n",
                   (unsigned)n, n > 0 ? buf[0] : 0, n > 1 ? buf[1] : 0, n > 2 ? buf[2] : 0,
                   n > 3 ? buf[3] : 0);
    if (n < 32) {
        heap_caps_free(buf);
        return nullptr;
    }
    bool png = n >= 8 && buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G';
    bool jpg = n >= 2 && buf[0] == 0xFF && buf[1] == 0xD8;
    if (!png && !jpg) {
        size_t dn = 0;
        uint8_t *clean = http_dechunk(buf, n, &dn);
        if (clean) {
            heap_caps_free(buf);
            buf = clean;
            n = dn;
            Serial0.printf("QRIS dechunk bytes=%u magic=%02X%02X%02X%02X\n", (unsigned)n, buf[0],
                           n > 1 ? buf[1] : 0, n > 2 ? buf[2] : 0, n > 3 ? buf[3] : 0);
        }
    }
    *out_n = n;
    return buf;
}

typedef struct {
    const uint8_t *data;
    size_t len;
    size_t pos;
    uint16_t *dst;
    uint32_t w;
} jpg_mem_t;

static size_t jpg_input(JDEC *jd, uint8_t *buff, size_t ndata)
{
    jpg_mem_t *mem = (jpg_mem_t *)jd->device;
    if (!mem || mem->pos >= mem->len) {
        return 0;
    }
    size_t n = ndata;
    if (mem->pos + n > mem->len) {
        n = mem->len - mem->pos;
    }
    if (buff) {
        memcpy(buff, mem->data + mem->pos, n);
    }
    mem->pos += n;
    return n;
}

static int jpg_output(JDEC *jd, void *bitmap, JRECT *rect)
{
    jpg_mem_t *mem = (jpg_mem_t *)jd->device;
    if (!mem || !bitmap || !rect || rect->right < rect->left || rect->bottom < rect->top) {
        return 0;
    }
    const uint8_t *src = (const uint8_t *)bitmap;
    for (int y = rect->top; y <= rect->bottom; y++) {
        uint16_t *row = mem->dst + (uint32_t)y * mem->w + (uint32_t)rect->left;
        int count = rect->right - rect->left + 1;
        for (int x = 0; x < count; x++) {
            row[x] = rgb565(src[0], src[1], src[2]);
            src += 3;
        }
    }
    return 1;
}

static uint8_t *decode_jpeg(const uint8_t *bytes, size_t len, uint32_t *w_out, uint32_t *h_out)
{
    uint8_t *pool = (uint8_t *)heap_caps_malloc(16 * 1024, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!pool) {
        pool = (uint8_t *)heap_caps_malloc(16 * 1024, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!pool) {
        return nullptr;
    }
    jpg_mem_t mem = { bytes, len, 0, nullptr, 0 };
    JDEC jd;
    JRESULT prep = jd_prepare(&jd, jpg_input, pool, 16 * 1024, &mem);
    if (prep != JDR_OK || jd.width < 8 || jd.height < 8) {
        Serial0.printf("QRIS JPEG prepare=%d w=%u\n", (int)prep, (unsigned)jd.width);
        heap_caps_free(pool);
        return nullptr;
    }
    uint8_t scale = 0;
    while (scale < 3 && ((jd.width >> scale) > 640 || (jd.height >> scale) > 640)) {
        scale++;
    }
    uint32_t w = jd.width >> scale;
    uint32_t h = jd.height >> scale;
    uint8_t *px = (uint8_t *)heap_caps_malloc((size_t)w * h * 2U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!px) {
        heap_caps_free(pool);
        return nullptr;
    }
    mem.dst = (uint16_t *)px;
    mem.w = w;
    if (jd_decomp(&jd, jpg_output, scale) != JDR_OK) {
        heap_caps_free(pool);
        heap_caps_free(px);
        return nullptr;
    }
    heap_caps_free(pool);
    *w_out = w;
    *h_out = h;
    return px;
}

/* Perbesar utuh (tanpa blur) dan rapikan tepi abu-abu jadi hitam/putih
 * supaya modul QR tetap kotak dan mudah dipindai. */
static uint8_t *scale_qr_sharp(const uint8_t *src, unsigned w, unsigned h, unsigned *ow, unsigned *oh)
{
    const unsigned factor = 2;
    unsigned dw = w * factor;
    unsigned dh = h * factor;
    if (!src || dw > 800 || dh > 1200) {
        return nullptr;
    }
    uint8_t *out = (uint8_t *)heap_caps_malloc((size_t)dw * dh * 2U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!out) {
        return nullptr;
    }
    const uint16_t *s = (const uint16_t *)src;
    uint16_t *d = (uint16_t *)out;
    for (unsigned y = 0; y < h; y++) {
        if ((y & 15U) == 0U) {
            taskYIELD();
        }
        for (unsigned x = 0; x < w; x++) {
            uint16_t p = s[y * w + x];
            int r8 = ((p >> 11) & 0x1F) << 3;
            int g8 = ((p >> 5) & 0x3F) << 2;
            int b8 = (p & 0x1F) << 3;
            int mx = r8 > g8 ? r8 : g8;
            int mn = r8 < g8 ? r8 : g8;
            if (b8 > mx) {
                mx = b8;
            }
            if (b8 < mn) {
                mn = b8;
            }
            if (mx - mn < 28) {
                int luma = (r8 * 3 + g8 * 6 + b8) / 10;
                p = luma < 160 ? 0x0000 : 0xFFFF;
            }
            for (unsigned fy = 0; fy < factor; fy++) {
                uint16_t *row = d + ((size_t)(y * factor + fy) * dw + (size_t)x * factor);
                for (unsigned fx = 0; fx < factor; fx++) {
                    row[fx] = p;
                }
            }
        }
    }
    *ow = dw;
    *oh = dh;
    return out;
}

static uint8_t *decode_png(const uint8_t *bytes, size_t len, uint32_t *w_out, uint32_t *h_out)
{
    unsigned char *rgba = nullptr;
    unsigned w = 0;
    unsigned h = 0;
    unsigned err = lodepng_decode32(&rgba, &w, &h, bytes, len);
    if (err || !rgba || w < 8 || h < 8 || w > 2000 || h > 2000) {
        Serial0.printf("QRIS PNG gagal err=%u %s w=%u h=%u\n", err,
                       lodepng_error_text(err), w, h);
        free(rgba);
        return nullptr;
    }
    unsigned step = 1;
    while ((w / step) > 640 || (h / step) > 640) {
        step++;
    }
    unsigned ow = w / step;
    unsigned oh = h / step;
    uint8_t *px = (uint8_t *)heap_caps_malloc((size_t)ow * oh * 2U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!px) {
        free(rgba);
        return nullptr;
    }
    uint16_t *dst = (uint16_t *)px;
    for (unsigned y = 0; y < oh; y++) {
        if ((y & 15U) == 0U) {
            taskYIELD();
        }
        for (unsigned x = 0; x < ow; x++) {
            const unsigned char *p = rgba + ((size_t)(y * step) * w + (size_t)(x * step)) * 4U;
            unsigned a = p[3];
            uint8_t r = (uint8_t)((p[0] * a + 255U * (255U - a)) / 255U);
            uint8_t g = (uint8_t)((p[1] * a + 255U * (255U - a)) / 255U);
            uint8_t b = (uint8_t)((p[2] * a + 255U * (255U - a)) / 255U);
            dst[y * ow + x] = rgb565(r, g, b);
        }
    }
    free(rgba);
    uint8_t *sharp = scale_qr_sharp(px, ow, oh, &ow, &oh);
    if (sharp) {
        heap_caps_free(px);
        px = sharp;
        dst = (uint16_t *)px;
    }
    size_t nbytes = (size_t)ow * oh * 2U;
    unsigned dark = 0;
    unsigned light = 0;
    unsigned samples = 0;
    for (size_t i = 0; i < (size_t)ow * oh; i += 16) {
        uint16_t p = dst[i];
        samples++;
        if (p < 0x2104) {
            dark++;
        } else if (p > 0xDEF7) {
            light++;
        }
    }
    esp_cache_msync(px, nbytes,
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA |
                        ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    Serial0.printf("QRIS px %ux%u sampel gelap=%u terang=%u / %u\n", ow, oh, dark, light, samples);
    *w_out = ow;
    *h_out = oh;
    return px;
}

static int image_payload_offset(const uint8_t *data, size_t len)
{
    if (!data || len < 8) {
        return -1;
    }
    size_t scan = len < 4096 ? len : 4096;
    for (size_t i = 0; i + 4 < scan; i++) {
        if (data[i] == 0x89 && data[i + 1] == 'P' && data[i + 2] == 'N' && data[i + 3] == 'G') {
            return (int)i;
        }
        if (data[i] == 0xFF && data[i + 1] == 0xD8) {
            return (int)i;
        }
    }
    return -1;
}

static bool image_payload_slice(const uint8_t *data, size_t len, const uint8_t **slice, size_t *slice_len)
{
    int off = image_payload_offset(data, len);
    if (off < 0) {
        return false;
    }
    *slice = data + (size_t)off;
    *slice_len = len - (size_t)off;
    Serial0.printf("QRIS gambar offset=%d sisa=%u byte\n", (int)off, (unsigned)*slice_len);
    return *slice_len >= 32;
}

static uint8_t *decode_qr_image(const uint8_t *bytes, size_t len, uint32_t *w_out, uint32_t *h_out)
{
    const uint8_t *img = bytes;
    size_t img_len = len;
    if (!image_payload_slice(bytes, len, &img, &img_len)) {
        return nullptr;
    }
    if (img_len >= 8 && img[0] == 0x89 && img[1] == 'P' && img[2] == 'N' && img[3] == 'G') {
        return decode_png(img, img_len, w_out, h_out);
    }
    if (img_len >= 2 && img[0] == 0xFF && img[1] == 0xD8) {
        return decode_jpeg(img, img_len, w_out, h_out);
    }
    return nullptr;
}

static bool prepare_qr_image(const uint8_t *data, size_t len, uint8_t **px, uint32_t *w, uint32_t *h)
{
    *px = nullptr;
    *w = 0;
    *h = 0;
    if (!data || len < 8) {
        return false;
    }
    uint8_t *decoded = decode_qr_image(data, len, w, h);
    if (!decoded || !*w || !*h) {
        Serial0.println("QRIS decode gambar gagal (PNG/JPEG tidak valid)");
        return false;
    }
    *px = decoded;
    const uint8_t *img = data;
    size_t img_len = len;
    if (image_payload_slice(data, len, &img, &img_len)) {
        const char *ff =
            (img_len >= 4 && img[0] == 0x89 && img[1] == 'P') ? "/assets/qris.png" : "/assets/qris.jpg";
        (void)qris_write_asset_file(img, img_len, ff);
    }
    Serial0.printf("QRIS decode ok %ux%u (tampil dari memori, bukan file LVGL)\n", (unsigned)*w,
                   (unsigned)*h);
    return true;
}

static void qris_task(void *arg)
{
    int price = (int)(intptr_t)arg;
    lock();
    int gen = g_gen;
    unlock();

    char device[40];
    char token[280];
    snprintf(device, sizeof device, "%s", insaf_device_id());
    snprintf(token, sizeof token, "%s", insaf_token());
    int user_id = insaf_user_id();

    char device_e[80];
    url_encode(device_e, sizeof device_e, device);
    char url[360];
    snprintf(url, sizeof url,
             "%s/generate-qris?totalPrice=%d&id_device=%s&user_id=%d",
             kBase, price, device_e, user_id);

    set_progress(gen, "Meminta QR ke server Insaf...");
    int code = 0;
    char *payload = http_get(url, token, &code);
    if (!live(gen)) {
        free(payload);
        vTaskDelete(nullptr);
        return;
    }
    if (!payload) {
        set_fail(gen, code == 0 ? "Server Insaf tidak terjangkau." : "Jawaban QR dari server kosong.");
        vTaskDelete(nullptr);
        return;
    }
    if (code == 401) {
        free(payload);
        set_fail(gen, "Sesi server habis. Masuk lagi di menu Akun Insaf.");
        vTaskDelete(nullptr);
        return;
    }
    if (code != 200 || !status_ok(payload)) {
        char line[160];
        copy_message(payload, line, sizeof line, "Server menolak pembuatan QR.");
        free(payload);
        set_fail(gen, line);
        vTaskDelete(nullptr);
        return;
    }

    char qr[sizeof g_qr];
    char picture[1024];
    char order[sizeof g_order];
    qr[0] = '\0';
    picture[0] = '\0';
    order[0] = '\0';
    json_pick_string(payload, "qrContent", qr, sizeof qr, is_emv_payload);
  if (!qr[0]) {
    json_pick_string(payload, "qrContent", qr, sizeof qr, nullptr);
    if (qr[0] && !is_emv_payload(qr) && is_http_url(qr)) {
      snprintf(picture, sizeof picture, "%s", qr);
      qr[0] = '\0';
    }
  }
  if (!picture[0]) {
    if (!json_pick_string(payload, "qrUrl", picture, sizeof picture, nullptr)) {
      json_pick_string(payload, "qr_url", picture, sizeof picture, nullptr);
    }
  }
  const char *num = strstr(payload, "\"order_number\"");
  bool order_ok = num && copy_json_string(after_key(num, "order_number"), order, sizeof order);
    debug_blob_save("/assets/qris-gen.json", payload, strlen(payload));
    Serial0.printf("QRIS_GEN http=%d json=%u byte (FFat /assets/qris-gen.json)\n", code,
                   payload ? (unsigned)strlen(payload) : 0);
    debug_log_field("order_number", order);
    debug_log_field("qrContent", qr);
    debug_log_field("qrUrl", picture);
    free(payload);
    Serial0.printf("QRIS server content=%u url=%u order=%u\n",
                   qr[0] ? (unsigned)strlen(qr) : 0,
                   picture[0] ? (unsigned)strlen(picture) : 0,
                   order[0] ? (unsigned)strlen(order) : 0);

    if (!order_ok || !order[0]) {
        set_fail(gen, "Server tidak mengirim nomor order.");
        vTaskDelete(nullptr);
        return;
    }

    uint8_t *image = nullptr;
    uint32_t image_w = 0;
    uint32_t image_h = 0;
    bool text_qr = is_emv_payload(qr);
    bool file_qr = false;
    if (!text_qr && picture[0]) {
        set_progress(gen, "Mengunduh gambar QR...");
        size_t image_n = 0;
        uint8_t *file = nullptr;
        if (is_data_image_url(picture)) {
            file = decode_data_url(picture, &image_n);
        } else if (is_http_url(picture)) {
            file = download_url(picture, &image_n);
        }
        if (!file) {
            debug_blob_save("/assets/qris-url.txt", picture, strlen(picture));
            Serial0.printf("QRIS unduh gagal url tersimpan /assets/qris-url.txt\n");
            set_fail(gen, "Gambar QR dari server gagal diunduh. Cek log COM13.");
            vTaskDelete(nullptr);
            return;
        }
        debug_log_bytes("QRIS_DL", file, image_n);
        debug_blob_save("/assets/qris-last.bin", file, image_n);
        if (emv_from_bytes(file, image_n, qr, sizeof qr)) {
            heap_caps_free(file);
            text_qr = true;
        } else if (prepare_qr_image(file, image_n, &image, &image_w, &image_h)) {
            file_qr = false;
            heap_caps_free(file);
        } else {
            if (file[0] == '<' || (image_n > 2 && file[0] == '{' && file[1] == '"')) {
                heap_caps_free(file);
                set_fail(gen, "Server mengirim data bukan gambar QR. Cek log COM13.");
                vTaskDelete(nullptr);
                return;
            }
            Serial0.println("QRIS buka gambar gagal — lihat QRIS_DL di log & /assets/qris-last.bin");
            heap_caps_free(file);
            set_fail(gen, "Gambar QR tidak bisa dibuka. Cek Serial COM13 115200.");
            vTaskDelete(nullptr);
            return;
        }
    }
    if (!text_qr && !file_qr && !image) {
        set_fail(gen, "Server tidak mengirim QR pembayaran.");
        vTaskDelete(nullptr);
        return;
    }

    lock();
    if (!live(gen)) {
        unlock();
        heap_caps_free(image);
        vTaskDelete(nullptr);
        return;
    }
    if (g_px) {
        heap_caps_free(g_px);
        g_px = nullptr;
    }
    memset(&g_dsc, 0, sizeof g_dsc);
    if (!file_qr) {
        qris_remove_files();
    }
    if (text_qr) {
        snprintf(g_qr, sizeof g_qr, "%s", qr);
    } else if (file_qr) {
        g_qr[0] = '\0';
    } else {
        g_qr[0] = '\0';
        g_px = image;
        image = nullptr;
        g_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        g_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        g_dsc.header.w = image_w;
        g_dsc.header.h = image_h;
        g_dsc.header.stride = image_w * 2U;
        g_dsc.data_size = image_w * image_h * 2U;
        g_dsc.data = g_px;
    }
    snprintf(g_order, sizeof g_order, "%s", order);
    snprintf(g_message, sizeof g_message, "Pindai QR. Pembayaran dicek ke server.");
    g_phase = INSAF_QR_READY;
    unlock();
    Serial0.printf("QRIS server order=%s %s\n", order,
                   text_qr ? "teks" : (file_qr ? "berkas" : "gambar"));

    while (live(gen)) {
        vTaskDelay(pdMS_TO_TICKS(3000));
        if (!live(gen)) {
            break;
        }
        char order_e[80];
        url_encode(order_e, sizeof order_e, order);
        snprintf(url, sizeof url, "%s/CekPymentLokal?order_number=%s", kBase, order_e);
        int poll_code = 0;
        char *poll = http_get(url, token, &poll_code);
        if (!live(gen)) {
            free(poll);
            break;
        }
        if (!poll || poll_code != 200) {
            free(poll);
            continue;
        }
        const char *pay_at = strstr(poll, "\"payment_status\"");
        char pay[24];
        pay[0] = '\0';
        if (pay_at) {
            copy_json_string(after_key(pay_at, "payment_status"), pay, sizeof pay);
        }
        free(poll);
        if (paid_status(pay)) {
            lock();
            if (live(gen)) {
                g_phase = INSAF_QR_PAID;
                snprintf(g_message, sizeof g_message, "Pembayaran diterima.");
            }
            unlock();
            Serial0.printf("QRIS lunas %s\n", order);
            break;
        }
        if (dead_status(pay)) {
            set_fail(gen, "Pembayaran tidak berhasil atau dibatalkan.");
            break;
        }
    }
    vTaskDelete(nullptr);
}

void insaf_qris_reset(void)
{
    lock();
    g_gen++;
    g_phase = INSAF_QR_IDLE;
    g_qr[0] = '\0';
    g_order[0] = '\0';
    clear_image_locked();
    snprintf(g_message, sizeof g_message, "Mengambil QR dari server Insaf...");
    unlock();
}

void insaf_qris_begin(int price_idr)
{
    lock();
    if (g_phase != INSAF_QR_IDLE) {
        unlock();
        return;
    }
    g_gen++;
    int gen = g_gen;
    g_phase = INSAF_QR_WAIT;
    g_qr[0] = '\0';
    g_order[0] = '\0';
    snprintf(g_message, sizeof g_message, "Mengambil QR dari server Insaf...");
    unlock();

    if (net_state() != NET_CONNECTED) {
        set_fail(gen, "WiFi belum tersambung.");
        return;
    }
    if (!insaf_logged_in()) {
        set_fail(gen, "Masuk dulu lewat menu Akun Insaf.");
        return;
    }
    if (insaf_busy()) {
        set_fail(gen, "Tunggu login server selesai.");
        return;
    }
    if (price_idr < 100) {
        set_fail(gen, "Harga paket kurang dari Rp100.");
        return;
    }
    if (xTaskCreate(qris_task, "qris", 32768, (void *)(intptr_t)price_idr, 1, nullptr) != pdPASS) {
        set_fail(gen, "Gagal memulai permintaan QR.");
    }
}

insaf_qr_phase_t insaf_qris_phase(void)
{
    lock();
    insaf_qr_phase_t phase = g_phase;
    unlock();
    return phase;
}

void insaf_qris_message(char *dst, size_t n)
{
    if (!dst || n == 0) {
        return;
    }
    lock();
    snprintf(dst, n, "%s", g_message);
    unlock();
}

bool insaf_qris_copy_qr(char *dst, size_t n)
{
    if (!dst || n == 0) {
        return false;
    }
    lock();
    bool ok = g_qr[0] && strlen(g_qr) + 1 <= n;
    if (ok) {
        snprintf(dst, n, "%s", g_qr);
    } else {
        dst[0] = '\0';
    }
    unlock();
    return ok;
}

void insaf_qris_order(char *dst, size_t n)
{
    if (!dst || n == 0) {
        return;
    }
    lock();
    snprintf(dst, n, "%s", g_order);
    unlock();
}

const lv_image_dsc_t *insaf_qris_image(void)
{
    lock();
    const lv_image_dsc_t *dsc = g_px ? &g_dsc : nullptr;
    unlock();
    return dsc;
}

const char *insaf_qris_file_src(void)
{
    lock();
    const char *src = g_file_lv[0] ? g_file_lv : nullptr;
    unlock();
    return src;
}
