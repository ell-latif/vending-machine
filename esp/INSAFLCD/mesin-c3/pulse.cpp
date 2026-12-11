#include "pulse.h"
#include "config.h"

static volatile uint32_t pulseCount = 0;
static volatile uint32_t lastPulseUs = 0;
static volatile uint32_t basePulses = 0;
static volatile uint32_t pulsesNeeded = 0;
static volatile bool valveOpen = false;
static volatile bool armed = false;
static volatile bool ledOn = false;

static void IRAM_ATTR valveWrite(int level) {
  digitalWrite(PIN_VALVE, level);
  ledOn = level == VALVE_OPEN;
}

void ledService() {
  digitalWrite(PIN_LED, ledOn ? LED_ON : LED_OFF);
}

void IRAM_ATTR onPulse() {
  uint32_t now = micros();
  if ((uint32_t)(now - lastPulseUs) < DEBOUNCE_US) return;
  lastPulseUs = now;
  uint32_t count = ++pulseCount;
  if (!valveOpen || pulsesNeeded == 0) return;
  if ((uint32_t)(count - basePulses) >= pulsesNeeded) {
    valveOpen = false;
    valveWrite(VALVE_CLOSED);
  }
}

void pulseSetup() {
  pinMode(PIN_VALVE, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LED_OFF);
  valveWrite(VALVE_CLOSED);
  if (SIMULATE_FLOW) {
    pinMode(PIN_FLOW, INPUT_PULLDOWN);
    return;
  }
  pinMode(PIN_FLOW, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_FLOW), onPulse, FALLING);
}

void pulseInject(uint32_t count) {
  if (count == 0) return;
  noInterrupts();
  bool close = false;
  for (uint32_t i = 0; i < count; i++) {
    uint32_t total = ++pulseCount;
    if (!valveOpen || pulsesNeeded == 0) continue;
    if ((uint32_t)(total - basePulses) >= pulsesNeeded) {
      valveOpen = false;
      close = true;
      break;
    }
  }
  if (close) valveWrite(VALVE_CLOSED);
  interrupts();
}

uint32_t pulseTotal() {
  return pulseCount;
}

static uint32_t mlFrom(uint32_t count, uint32_t base) {
  if (count < base) return 0;
  return (count - base) * 1000UL / PULSES_PER_LITER;
}

uint32_t sessionMlLocked() {
  return mlFrom(pulseCount, basePulses);
}

bool targetReachedLocked() {
  return armed && (!valveOpen || (uint32_t)(pulseCount - basePulses) >= pulsesNeeded);
}

uint32_t sessionMl() {
  noInterrupts();
  uint32_t ml = sessionMlLocked();
  interrupts();
  return ml;
}

bool targetReached() {
  noInterrupts();
  bool ok = targetReachedLocked();
  interrupts();
  return ok;
}

void sessionArm(uint32_t need) {
  basePulses = pulseCount;
  pulsesNeeded = need;
  armed = true;
  valveOpen = true;
  valveWrite(VALVE_OPEN);
}

void sessionDisarm() {
  armed = false;
  pulsesNeeded = 0;
  valveOpen = false;
  valveWrite(VALVE_CLOSED);
}
