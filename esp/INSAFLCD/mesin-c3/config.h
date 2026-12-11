#pragma once

// ESP32-C3 SuperMini / Dev Module — mesin air + tautan UART ke display HMI.
//
// Pin mesin:
//   GPIO4  pulsa flowmeter (YF-S201 open-collector, pull-up + FALLING)
//   GPIO5  katup (MOSFET/relay), HIGH = buka (sesuaikan VALVE_*)
//   GPIO6  tombol stop ke GND
//   GPIO7  LED status (opsional)
//
// UART ke display HMI (JSON 115200, 1 baris = 1 perintah/status):
//   C3 TX GPIO21  ->  Display RX
//   C3 RX GPIO20  <-  Display TX
//   GND bersama
//
// USB CDC (Serial) juga mem-forward perintah yang sama untuk debug.

const int PIN_FLOW = 4;
const int PIN_VALVE = 5;
const int PIN_STOP = 6;
const int PIN_LED = 7;

const int PIN_HMI_TX = 21;
const int PIN_HMI_RX = 20;

const int STOP_ACTIVE = LOW;

const int VALVE_OPEN = HIGH;
const int VALVE_CLOSED = LOW;

const int LED_ON = HIGH;
const int LED_OFF = LOW;

// YF-S201 ~450 pulsa/L. Kalibrasi ulang bila perlu.
const uint32_t PULSES_PER_LITER = 450;

const bool SIMULATE_FLOW = false;
const uint32_t SIM_ML_PER_SEC = 25;

const uint32_t NO_FLOW_MS = 20000;
const uint32_t RUN_TIMEOUT_MS = 180000;
const uint32_t DEBOUNCE_US = 800;
const uint32_t MAX_ML = 20000;
