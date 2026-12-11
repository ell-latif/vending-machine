#include "mesin_link.h"
#include "config.h"

static HardwareSerial C3(1);
static MesinStatus st = {"", "", "", 0, 0, false};
static char rxBuf[240];
static size_t rxLen = 0;

static bool jsonString(const char *body, const char *key, char *out, size_t outLen) {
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
  while (*quote && *quote != '"' && n + 1 < outLen) out[n++] = *quote++;
  out[n] = '\0';
  return true;
}

static int jsonInt(const char *body, const char *key) {
  char pat[20];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *found = strstr(body, pat);
  if (!found) return -1;
  const char *colon = strchr(found, ':');
  if (!colon) return -1;
  return atoi(colon + 1);
}

static void handleLine(const char *line) {
  if (line[0] != '{') return;
  char state[12];
  if (!jsonString(line, "state", state, sizeof(state))) return;
  strncpy(st.state, state, sizeof(st.state) - 1);
  st.state[sizeof(st.state) - 1] = '\0';
  jsonString(line, "msg", st.msg, sizeof(st.msg));
  jsonString(line, "fw", st.fw, sizeof(st.fw));
  int ml = jsonInt(line, "ml");
  if (ml >= 0) st.ml = (uint32_t)ml;
  st.updatedMs = millis();
  st.linked = true;
}

void mesinBegin() {
  C3.begin(C3_BAUD, SERIAL_8N1, PIN_C3_RX, PIN_C3_TX);
  memset(&st, 0, sizeof(st));
  strncpy(st.state, "boot", sizeof(st.state) - 1);
  mesinRequestStatus();
}

void mesinPoll() {
  while (C3.available() > 0) {
    char c = (char)C3.read();
    if (c == '\n' || c == '\r') {
      if (rxLen > 0) {
        rxBuf[rxLen] = '\0';
        handleLine(rxBuf);
        rxLen = 0;
      }
    } else if (rxLen + 1 < sizeof(rxBuf)) {
      rxBuf[rxLen++] = c;
    } else {
      rxLen = 0;
    }
  }
  if (st.linked && (millis() - st.updatedMs) > 5000) {
    st.linked = false;
  }
}

bool mesinSendDispense(uint32_t ml, const char *orderId) {
  char line[120];
  snprintf(line, sizeof(line),
           "{\"cmd\":\"dispense\",\"ml\":%lu,\"order\":\"%s\"}",
           (unsigned long)ml, orderId ? orderId : "ui");
  C3.println(line);
  return true;
}

bool mesinSendStop() {
  C3.println("{\"cmd\":\"stop\"}");
  return true;
}

bool mesinRequestStatus() {
  C3.println("{\"cmd\":\"status\"}");
  return true;
}

const MesinStatus &mesinGet() {
  return st;
}
