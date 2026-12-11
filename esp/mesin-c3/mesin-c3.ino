/*
  Mesin air ESP32-C3 + tautan UART ke display HMI.

  Arduino IDE:
    Board: ESP32C3 Dev Module
    USB CDC On Boot: Enabled
    Flash: 4MB
    Baud upload: 921600

  Protokol (USB Serial DAN UART HMI, 115200, 1 JSON / baris):
    Display -> C3:
      {"cmd":"dispense","ml":5000,"order":"ORD-1"}
      {"cmd":"stop"}
      {"cmd":"status"}
    C3 -> Display:
      {"state":"idle|running|done|error","ml":0,"msg":"","fw":"1.0.0-c3"}
*/

#include <WiFi.h>
#include <esp_timer.h>
#include "config.h"
#include "pulse.h"

HardwareSerial Hmi(1);

static const char *FW = "1.0.0-c3";

esp_timer_handle_t valveTimer;

char orderId[40] = "";
char jobState[12] = "idle";
char jobMsg[64] = "";
volatile uint32_t jobMl = 0;

uint32_t seenPulses = 0;
uint32_t startMs = 0;
uint32_t lastFlowMs = 0;
uint32_t simLastMs = 0;
uint32_t simAcc = 0;
bool stopLatched = false;
bool stopSeen = false;
uint32_t stopChangeMs = 0;
uint32_t lastReportMs = 0;
bool reportDue = true;

char usbBuf[240];
size_t usbLen = 0;
char hmiBuf[240];
size_t hmiLen = 0;

void copyText(char *dest, size_t size, const char *src) {
  if (!src) src = "";
  strncpy(dest, src, size - 1);
  dest[size - 1] = '\0';
}

void snapshot(char *state, size_t stateSize, char *msg, size_t msgSize, uint32_t *ml) {
  noInterrupts();
  copyText(state, stateSize, jobState);
  copyText(msg, msgSize, jobMsg);
  *ml = jobMl;
  interrupts();
}

void setJob(const char *state, const char *msg, uint32_t ml) {
  noInterrupts();
  copyText(jobState, sizeof(jobState), state);
  copyText(jobMsg, sizeof(jobMsg), msg);
  jobMl = ml;
  interrupts();
  reportDue = true;
}

void fillStatus(char *out, size_t size) {
  char state[12];
  char msg[64];
  uint32_t ml = 0;
  snapshot(state, sizeof(state), msg, sizeof(msg), &ml);
  snprintf(out, size,
           "{\"state\":\"%s\",\"ml\":%lu,\"msg\":\"%s\",\"fw\":\"%s\"}",
           state, (unsigned long)ml, msg, FW);
}

bool jsonString(const char *body, const char *key, char *out, size_t outLen) {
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

int jsonInt(const char *body, const char *key) {
  char pat[20];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *found = strstr(body, pat);
  if (!found) return -1;
  const char *colon = strchr(found, ':');
  if (!colon) return -1;
  return atoi(colon + 1);
}

uint32_t pulsesForMl(uint32_t ml) {
  uint32_t need = (ml * PULSES_PER_LITER + 999UL) / 1000UL;
  return need == 0 ? 1 : need;
}

bool runningNow() {
  char state[12];
  char msg[8];
  uint32_t ml = 0;
  snapshot(state, sizeof(state), msg, sizeof(msg), &ml);
  return strcmp(state, "running") == 0;
}

void finishJob(const char *state, const char *msg);

int beginDispense(uint32_t ml, const char *order) {
  if (stopLatched || digitalRead(PIN_STOP) == STOP_ACTIVE) {
    setJob("error", "Tombol stop ditekan", 0);
    return 409;
  }
  uint32_t now = millis();
  noInterrupts();
  if (strcmp(jobState, "running") == 0) {
    bool same = strcmp(orderId, order) == 0;
    interrupts();
    return same ? 200 : 409;
  }
  if (ml < 1 || ml > MAX_ML) {
    interrupts();
    setJob("error", "Volume tidak valid", 0);
    return 400;
  }
  copyText(orderId, sizeof(orderId), order);
  copyText(jobState, sizeof(jobState), "running");
  jobMsg[0] = '\0';
  jobMl = 0;
  startMs = now;
  lastFlowMs = now;
  seenPulses = pulseTotal();
  simLastMs = now;
  simAcc = 0;
  sessionArm(pulsesForMl(ml));
  interrupts();
  reportDue = true;
  return 200;
}

void stopDispense() {
  finishJob("error", "Dihentikan");
}

void manualStop() {
  finishJob("error", "Tombol stop");
}

void pollStop() {
  bool down = digitalRead(PIN_STOP) == STOP_ACTIVE;
  uint32_t now = millis();
  if (down != stopSeen) {
    stopSeen = down;
    stopChangeMs = now;
  }
  if ((uint32_t)(now - stopChangeMs) < 30) return;
  if (down == stopLatched) return;
  stopLatched = down;
  if (stopLatched) manualStop();
}

void handleCommand(const char *body) {
  char cmd[16];
  if (!jsonString(body, "cmd", cmd, sizeof(cmd))) return;
  if (strcmp(cmd, "dispense") == 0) {
    char order[40];
    jsonString(body, "order", order, sizeof(order));
    if (!order[0]) copyText(order, sizeof(order), "local");
    int ml = jsonInt(body, "ml");
    beginDispense(ml < 0 ? 0 : (uint32_t)ml, order);
  } else if (strcmp(cmd, "stop") == 0) {
    stopDispense();
  } else if (strcmp(cmd, "status") == 0) {
    reportDue = true;
  }
  reportDue = true;
}

void pollPort(Stream &port, char *buf, size_t *len, size_t cap) {
  while (port.available() > 0) {
    char c = (char)port.read();
    if (c == '\n' || c == '\r') {
      if (*len > 0) {
        buf[*len] = '\0';
        handleCommand(buf);
        *len = 0;
      }
    } else if (*len + 1 < cap) {
      buf[(*len)++] = c;
    } else {
      *len = 0;
    }
  }
}

void publishReport() {
  char line[180];
  fillStatus(line, sizeof(line));
  Serial.println(line);
  Hmi.println(line);
  reportDue = false;
  lastReportMs = millis();
}

void finishJob(const char *state, const char *msg) {
  noInterrupts();
  if (strcmp(jobState, "running") != 0) {
    sessionDisarm();
    interrupts();
    return;
  }
  uint32_t ml = sessionMlLocked();
  bool reached = targetReachedLocked();
  sessionDisarm();
  if (reached) {
    copyText(jobState, sizeof(jobState), "done");
    jobMsg[0] = '\0';
  } else {
    copyText(jobState, sizeof(jobState), state);
    copyText(jobMsg, sizeof(jobMsg), msg);
  }
  jobMl = ml;
  interrupts();
  reportDue = true;
}

void simulateFlow() {
  if (!SIMULATE_FLOW || !runningNow()) return;
  uint32_t now = millis();
  uint32_t elapsed = now - simLastMs;
  simLastMs = now;
  if (elapsed == 0) return;
  if (elapsed > 1000) elapsed = 1000;
  simAcc += elapsed * PULSES_PER_LITER * SIM_ML_PER_SEC;
  uint32_t pulses = simAcc / 1000000UL;
  simAcc %= 1000000UL;
  pulseInject(pulses);
}

void serviceValve() {
  if (!runningNow()) return;
  uint32_t count = pulseTotal();
  uint32_t ml = sessionMl();
  uint32_t now = millis();
  noInterrupts();
  if (strcmp(jobState, "running") == 0 && ml != jobMl) {
    jobMl = ml;
    reportDue = true;
  }
  bool stillRunning = strcmp(jobState, "running") == 0;
  interrupts();
  if (!stillRunning) return;
  if (count != seenPulses) {
    seenPulses = count;
    lastFlowMs = now;
  }
  if (targetReached()) {
    finishJob("done", "");
    return;
  }
  if ((uint32_t)(now - startMs) >= RUN_TIMEOUT_MS) {
    finishJob("error", "Waktu pengeluaran habis");
    return;
  }
  if ((uint32_t)(now - lastFlowMs) >= NO_FLOW_MS) {
    finishJob("error", "Aliran air tidak terdeteksi");
    return;
  }
  if ((uint32_t)(now - lastReportMs) >= 400) reportDue = true;
}

void onValveTimer(void *) {
  pollStop();
  serviceValve();
}

void setup() {
  pulseSetup();
  pinMode(PIN_STOP, INPUT_PULLUP);

  Serial.begin(115200);
  delay(200);
  Hmi.begin(115200, SERIAL_8N1, PIN_HMI_RX, PIN_HMI_TX);

  WiFi.mode(WIFI_OFF);
  WiFi.disconnect(true);

  esp_timer_create_args_t timerArgs = {};
  timerArgs.callback = onValveTimer;
  timerArgs.name = "valve";
  esp_timer_create(&timerArgs, &valveTimer);
  esp_timer_start_periodic(valveTimer, 20000);

  Serial.println("MesinAir C3 siap (USB+UART HMI)");
  Hmi.println("MesinAir C3 siap (USB+UART HMI)");
  publishReport();
}

void loop() {
  pollStop();
  simulateFlow();
  serviceValve();
  ledService();
  pollPort(Serial, usbBuf, &usbLen, sizeof(usbBuf));
  pollPort(Hmi, hmiBuf, &hmiLen, sizeof(hmiBuf));
  if (reportDue) publishReport();
}
