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

static bool json_string(const char *body, const char *key, char *out, size_t out_len) {
    out[0] = '\0';
    char pat[24];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *found = strstr(body, pat);
    if (!found) return false;
    const char *colon = strchr(found + strlen(pat), ':');
    if (!colon) return false;
    const char *quote = strchr(colon, '"');
    if (!quote) return false;
    quote++;
    size_t n = 0;
    while (*quote && *quote != '"' && n + 1 < out_len) out[n++] = *quote++;
    out[n] = '\0';
    return true;
}

static int json_int(const char *body, const char *key) {
    char pat[20];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *found = strstr(body, pat);
    if (!found) return -1;
    const char *colon = strchr(found, ':');
    if (!colon) return -1;
    return atoi(colon + 1);
}

static void handle_line(const char *line) {
    if (line[0] != '{') return;
    char state[12];
    if (!json_string(line, "state", state, sizeof(state))) return;
    strncpy(st.state, state, sizeof(st.state) - 1);
    st.state[sizeof(st.state) - 1] = '\0';
    json_string(line, "msg", st.msg, sizeof(st.msg));
    json_string(line, "fw", st.fw, sizeof(st.fw));
    int ml = json_int(line, "ml");
    if (ml >= 0) st.ml = (uint32_t)ml;
    st.updated_ms = millis();
    st.linked = true;
}

extern "C" void mesin_begin(void) {
    C3.begin(C3_BAUD, SERIAL_8N1, PIN_C3_RX, PIN_C3_TX);
    memset(&st, 0, sizeof(st));
    strncpy(st.state, "boot", sizeof(st.state) - 1);
    mesin_request_status();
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
            rx_len = 0;
        }
    }
    if (st.linked && (millis() - st.updated_ms) > 5000) {
        st.linked = false;
    }
}

extern "C" bool mesin_send_dispense(uint32_t ml, const char *order_id) {
    char line[120];
    snprintf(line, sizeof(line),
             "{\"cmd\":\"dispense\",\"ml\":%lu,\"order\":\"%s\"}",
             (unsigned long)ml, order_id && order_id[0] ? order_id : "ui");
    C3.println(line);
    return true;
}

extern "C" bool mesin_send_stop(void) {
    C3.println("{\"cmd\":\"stop\"}");
    return true;
}

extern "C" bool mesin_request_status(void) {
    C3.println("{\"cmd\":\"status\"}");
    return true;
}

extern "C" const mesin_status_t *mesin_get(void) {
    return &st;
}
