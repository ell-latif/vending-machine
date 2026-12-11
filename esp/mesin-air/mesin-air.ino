/*
  Mesin air untuk ESP32-S3.

  Arduino IDE:
    Board: ESP32S3 Dev Module
    USB Mode: Hardware CDC and JTAG
    Flash Size: 4MB
    PSRAM: Disabled
    USB CDC On Boot boleh Disabled. Sketsa tetap bicara lewat kabel USB.

  Kabel:
    Flowmeter 5 V -> kaki 5V. GND flowmeter ke GND papan, disatukan dengan GND 12 V.
    YF-S201 open-collector: SIG langsung ke GPIO4 (pull-up internal ON, tepi FALLING).
    Boleh tambah pull-up 10k ke 3,3 V. Keluaran 5 V push-pull: pakai pembagi 10k/20k.
    GPIO5 menggerakkan MOSFET atau modul relay. Kumparan katup tetap di 12 V.
    MOSFET: tambah 10k dari GPIO5 ke GND supaya reset membuat katup tertutup.
    Dioda pada kumparan, garis dioda di sisi 12 V.
    GPIO6 tombol stop ke GND. Prioritas: langsung menutup katup.
    GPIO7 relay memutus charger tablet. Menyala di bawah 20 persen, putus saat 100 persen.
    LED bawaan modul menyala hijau saat katup terbuka, mati saat selesai.

  Jangan pakai GPIO0, GPIO3, GPIO45, GPIO46, GPIO19, dan GPIO20.

  USB 115200, satu JSON per baris. ml pada balasan dihitung dari 0
  untuk perintah yang sedang berjalan.
  SIMULATE_FLOW di config.h menirukan pulsa flowmeter. Pilih 100 ml di tablet,
  angka ml naik sendiri sampai 100, lalu katup ditutup.
  Komunikasi hanya USB serial JSON. Wi-Fi dimatikan.
*/

#include <WiFi.h>
#include <esp_timer.h>
#include "config.h"
#include "pulse.h"

#if ARDUINO_USB_MODE && !ARDUINO_USB_CDC_ON_BOOT
#include "HWCDC.h"
static HWCDC MesinUsb;
#define MesinPort MesinUsb
#else
#define MesinPort Serial
#endif

static const char *FW = "1.2.2";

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
int batteryPct = -1;
uint32_t lastBatteryMs = 0;
bool chargerIsOn = true;
uint32_t lastReportMs = 0;
bool reportDue = true;
char serialBuf[240];
size_t serialLen = 0;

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
  snprintf(out, size, "{\"state\":\"%s\",\"ml\":%lu,\"msg\":\"%s\",\"fw\":\"%s\"}", state, (unsigned long)ml, msg, FW);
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

void setCharger(bool on) {
  if (on == chargerIsOn) return;
  chargerIsOn = on;
  digitalWrite(PIN_CHARGER, on ? CHARGER_ON : CHARGER_OFF);
}

void applyBattery(int pct) {
  if (pct < 0 || pct > 100) return;
  batteryPct = pct;
  lastBatteryMs = millis();
  if (pct >= BATTERY_FULL_PCT) setCharger(false);
  else if (pct < BATTERY_LOW_PCT) setCharger(true);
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

void serviceCharger() {
  if (lastBatteryMs == 0 || (uint32_t)(millis() - lastBatteryMs) >= CHARGER_QUIET_MS) {
    setCharger(true);
  }
}

void handleCommand(const char *body) {
  char cmd[16];
  if (!jsonString(body, "cmd", cmd, sizeof(cmd))) return;
  if (strcmp(cmd, "dispense") == 0) {
    char order[40];
    jsonString(body, "order", order, sizeof(order));
    int ml = jsonInt(body, "ml");
    beginDispense(ml < 0 ? 0 : (uint32_t)ml, order);
  } else if (strcmp(cmd, "stop") == 0) {
    stopDispense();
  } else if (strcmp(cmd, "battery") == 0) {
    applyBattery(jsonInt(body, "pct"));
  }
  reportDue = true;
}

void pollSerial() {
  while (MesinPort.available() > 0) {
    char c = (char)MesinPort.read();
    if (c == '\n' || c == '\r') {
      if (serialLen > 0) {
        serialBuf[serialLen] = '\0';
        handleCommand(serialBuf);
        serialLen = 0;
      }
    } else if (serialLen + 1 < sizeof(serialBuf)) {
      serialBuf[serialLen++] = c;
    }
  }
}

void publishReport() {
  char line[180];
  fillStatus(line, sizeof(line));
  MesinPort.println(line);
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
  pinMode(PIN_CHARGER, OUTPUT);
  digitalWrite(PIN_CHARGER, CHARGER_ON);
  MesinPort.begin(115200);
  delay(200);

  // Pastikan radio mati: komunikasi hanya USB ke tablet.
  WiFi.mode(WIFI_OFF);
  WiFi.disconnect(true);

  esp_timer_create_args_t timerArgs = {};
  timerArgs.callback = onValveTimer;
  timerArgs.name = "valve";
  esp_timer_create(&timerArgs, &valveTimer);
  esp_timer_start_periodic(valveTimer, 20000);

  MesinPort.println("MesinAir siap USB");
  publishReport();
}

void loop() {
  pollStop();
  serviceCharger();
  simulateFlow();
  serviceValve();
  ledService();
  pollSerial();
  if (reportDue) publishReport();
}
