#include "mesin_link.h"
#include "config.h"

#include <Arduino.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static HardwareSerial C3(1);
static mesin_status_t st;
static char rx_buf[240];
static size_t rx_len = 0;
static uint32_t command_sent_ms = 0;
static uint32_t active_target_ml = 0;
static bool saw_running = false;
static char active_order[32] = {0};

static bool json_string(const char *body, const char *key, char *out, size_t out_len) {
    if (!body || !key || !out || out_len == 0) return false;
    out[0] = '\0';
    char pat[24];
    int pn = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (pn <= 0 || (size_t)pn >= sizeof(pat)) return false;
    const char *found = strstr(body, pat);
    if (!found) return false;
    const char *colon = strchr(found + strlen(pat), ':');
    if (!colon) return false;
    const char *quote = strchr(colon, '"');
    if (!quote) return false;
    quote++;
    size_t n = 0;
    while (*quote && *quote != '"' && n + 1 < out_len) {
        if (*quote == '\\') return false; /* protokol v1 tidak memakai escape */
        out[n++] = *quote++;
    }
    if (*quote != '"') return false;
    out[n] = '\0';
    return true;
}

static bool json_uint32(const char *body, const char *key, uint32_t *out) {
    char pat[24];
    int pn = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (pn <= 0 || (size_t)pn >= sizeof(pat)) return false;
    const char *found = strstr(body, pat);
    if (!found) return false;
    const char *colon = strchr(found + strlen(pat), ':');
    if (!colon) return false;
    colon++;
    while (*colon == ' ' || *colon == '\t') colon++;
    if (*colon < '0' || *colon > '9') return false;
    uint64_t value = 0;
    while (*colon >= '0' && *colon <= '9') {
        value = value * 10U + (uint32_t)(*colon - '0');
        if (value > 1000000000ULL) return false;
        colon++;
    }
    *out = (uint32_t)value;
    return true;
}

static bool valid_state(const char *s) {
    return strcmp(s, "idle") == 0 || strcmp(s, "running") == 0 ||
           strcmp(s, "done") == 0 || strcmp(s, "error") == 0;
}

static void handle_line(const char *line) {
    if (!line || line[0] != '{') return;

    char state[12] = {0};
    if (!json_string(line, "state", state, sizeof(state)) || !valid_state(state)) return;

    uint32_t ml = 0;
    if (!json_uint32(line, "ml", &ml)) return;
    char msg[64] = {0}, fw[24] = {0}, order[32] = {0};
    (void)json_string(line, "msg", msg, sizeof(msg));
    (void)json_string(line, "fw", fw, sizeof(fw));
    bool has_order = json_string(line, "order", order, sizeof(order));

    /* Bila C3 sudah mengirim echo order, abaikan frame dari transaksi lain. */
    if (st.active && has_order && active_order[0] && strcmp(order, active_order) != 0) return;

    if (st.command_pending) {
        if (strcmp(state, "running") == 0) {
            saw_running = true;
            st.command_pending = false;
            st.active = true;
        } else if (strcmp(state, "error") == 0) {
            st.command_pending = false;
            st.active = false;
        } else if (strcmp(state, "done") == 0) {
            /* C3 wajib mengirim running sebelum done; pengecualian bila ml >= target. */
            if (ml < active_target_ml) return;
            st.command_pending = false;
            st.active = false;
        } else if (strcmp(state, "idle") == 0) {
            /* Status polling lama tidak boleh menghapus state "starting". */
            st.updated_ms = millis();
            st.linked = true;
            return;
        }
    } else if (st.active) {
        if (strcmp(state, "running") == 0) saw_running = true;
        if (strcmp(state, "done") == 0) {
            if (!saw_running && ml < active_target_ml) return;
            st.active = false;
        } else if (strcmp(state, "error") == 0) {
            st.active = false;
        }
    }

    strncpy(st.state, state, sizeof(st.state) - 1);
    st.state[sizeof(st.state) - 1] = '\0';
    strncpy(st.msg, msg, sizeof(st.msg) - 1);
    st.msg[sizeof(st.msg) - 1] = '\0';
    if (fw[0]) {
        strncpy(st.fw, fw, sizeof(st.fw) - 1);
        st.fw[sizeof(st.fw) - 1] = '\0';
    }
    if (has_order) {
        strncpy(st.order, order, sizeof(st.order) - 1);
        st.order[sizeof(st.order) - 1] = '\0';
    }
    st.ml = ml;
    st.updated_ms = millis();
    st.linked = true;
}

static bool safe_order_id(const char *src, char out[32]) {
    if (!src || !src[0]) return false;
    size_t n = 0;
    while (src[n] && n + 1 < 32) {
        char c = src[n];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
        out[n] = c;
        n++;
    }
    if (src[n] != '\0' || n == 0) return false;
    out[n] = '\0';
    return true;
}

extern "C" void mesin_begin(void) {
    memset(&st, 0, sizeof(st));
    strncpy(st.state, "boot", sizeof(st.state) - 1);
    rx_len = 0;
    command_sent_ms = 0;
    active_target_ml = 0;
    saw_running = false;
    active_order[0] = '\0';
    C3.begin(C3_BAUD, SERIAL_8N1, PIN_C3_RX, PIN_C3_TX);
    (void)mesin_request_status();
}

extern "C" void mesin_poll(void) {
    while (C3.available() > 0) {
        char c = (char)C3.read();
        if (c == '\n' || c == '\r') {
            if (rx_len > 0) {
                rx_buf[rx_len] = '\0';
                handle_line(rx_buf);
                rx_len = 0;
            }
        } else if (rx_len + 1 < sizeof(rx_buf)) {
            rx_buf[rx_len++] = c;
        } else {
            rx_len = 0; /* frame terlalu panjang: buang seluruh frame */
        }
    }

    uint32_t now = millis();
    if (st.linked && (uint32_t)(now - st.updated_ms) > 5000UL) st.linked = false;

    if (st.command_pending && (uint32_t)(now - command_sent_ms) > 5000UL) {
        st.command_pending = false;
        st.active = false;
        strncpy(st.state, "error", sizeof(st.state) - 1);
        strncpy(st.msg, "Timeout menunggu C3 mulai", sizeof(st.msg) - 1);
        st.msg[sizeof(st.msg) - 1] = '\0';
        st.updated_ms = now;
    }
}

extern "C" bool mesin_is_ready(void) {
    return st.linked && strcmp(st.state, "idle") == 0 &&
           !st.command_pending && !st.active &&
           (uint32_t)(millis() - st.updated_ms) <= 2500UL;
}

extern "C" bool mesin_send_dispense(uint32_t ml, const char *order_id) {
    if (ml == 0 || ml > 100000UL || !mesin_is_ready()) return false;

    char safe_order[32];
    if (!safe_order_id(order_id, safe_order)) return false;

    char line[120];
    int written = snprintf(line, sizeof(line),
             "{\"cmd\":\"dispense\",\"ml\":%lu,\"order\":\"%s\"}",
             (unsigned long)ml, safe_order);
    if (written <= 0 || (size_t)written >= sizeof(line)) return false;

    /* Tandai pending sebelum menulis UART untuk menutup celah double-tap. */
    st.command_pending = true;
    st.active = false;
    strncpy(st.state, "starting", sizeof(st.state) - 1);
    strncpy(st.order, safe_order, sizeof(st.order) - 1);
    st.order[sizeof(st.order) - 1] = '\0';
    st.ml = 0;
    active_target_ml = ml;
    strncpy(active_order, safe_order, sizeof(active_order) - 1);
    active_order[sizeof(active_order) - 1] = '\0';
    command_sent_ms = millis();
    saw_running = false;

    size_t sent = C3.println(line);
    if (sent == 0) {
        st.command_pending = false;
        st.state[0] = '\0';
        strncpy(st.state, "error", sizeof(st.state) - 1);
        strncpy(st.msg, "UART write gagal", sizeof(st.msg) - 1);
        st.msg[sizeof(st.msg) - 1] = '\0';
        return false;
    }
    return true;
}

extern "C" bool mesin_send_stop(void) {
    size_t sent = C3.println("{\"cmd\":\"stop\"}");
    if (sent == 0) return false;
    st.command_pending = false;
    st.active = false;
    strncpy(st.state, "stopping", sizeof(st.state) - 1);
    st.state[sizeof(st.state) - 1] = '\0';
    saw_running = false;
    return true;
}

extern "C" bool mesin_request_status(void) {
    return C3.println("{\"cmd\":\"status\"}") > 0;
}

extern "C" const mesin_status_t *mesin_get(void) { return &st; }
