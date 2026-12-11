// Uji baca flowmeter di GPIO4, Serial Monitor 115200.
// Board: ESP32S3 Dev Module
// USB Mode: Hardware CDC and JTAG
// USB CDC On Boot: Enabled
//
// Wiring YF-S201 (open-collector):
//   VCC -> 5V, GND -> GND ESP, SIG -> GPIO4
// Uji tanpa air: cabut SIG, tempelkan SIG ke GND berkali-kali.
//   level harus 1->0, pulsa harus naik.

const int PIN_FLOW = 4;
const uint32_t PULSES_PER_LITER = 450;
const uint32_t DEBOUNCE_US = 500;
const uint32_t PRINT_MS = 300;

volatile uint32_t pulseCount = 0;
volatile uint32_t lastPulseUs = 0;

void IRAM_ATTR onPulse() {
  uint32_t now = micros();
  if ((uint32_t)(now - lastPulseUs) < DEBOUNCE_US) return;
  lastPulseUs = now;
  pulseCount++;
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  pinMode(PIN_FLOW, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_FLOW), onPulse, FALLING);

  Serial.println();
  Serial.println("flow-baca siap");
  Serial.printf("pin=%d pullup=ON edge=FALLING\n", PIN_FLOW);
  Serial.println("tempel SIG ke GND untuk uji tanpa air");
}

void loop() {
  static uint32_t lastPrint = 0;
  static int lastLevel = -1;
  static uint32_t pollCount = 0;

  // Cadangan polling: tangkap tepi turun kalau interrupt gagal
  int level = digitalRead(PIN_FLOW);
  if (lastLevel == HIGH && level == LOW) {
    pollCount++;
  }
  lastLevel = level;

  uint32_t now = millis();
  if ((uint32_t)(now - lastPrint) < PRINT_MS) return;
  lastPrint = now;

  noInterrupts();
  uint32_t irqCount = pulseCount;
  interrupts();

  uint32_t count = irqCount > pollCount ? irqCount : pollCount;
  uint32_t ml = count * 1000UL / PULSES_PER_LITER;

  Serial.printf("level=%d  irq=%lu  poll=%lu  ml=%lu\n",
                level,
                (unsigned long)irqCount,
                (unsigned long)pollCount,
                (unsigned long)ml);
}
