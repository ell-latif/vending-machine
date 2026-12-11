#pragma once

// Peta kaki ESP32-S3 Dev Module
//   GPIO4   pulsa flowmeter
//   GPIO5   katup air, MOSFET atau modul relay
//   GPIO6   tombol stop manual, kaki lain ke GND
//   GPIO7   relay charger tablet
//   GPIO48  LED RGB bawaan modul
// Jangan pakai GPIO0, GPIO3, GPIO45, GPIO46 (strap),
// GPIO19 dan GPIO20 (USB), GPIO26 sampai GPIO32 (flash),
// GPIO43 dan GPIO44 (UART).

const int PIN_FLOW = 4;
const int PIN_VALVE = 5;
const int PIN_STOP = 6;
const int PIN_CHARGER = 7;

// Tombol stop: ditekan menghubungkan GPIO6 ke GND.
const int STOP_ACTIVE = LOW;

// Relay charger. HIGH = charger tersambung.
// Modul relay aktif saat GPIO LOW: tukar dua nilai ini.
const int CHARGER_ON = HIGH;
const int CHARGER_OFF = LOW;
const int BATTERY_LOW_PCT = 20;
const int BATTERY_FULL_PCT = 100;
const uint32_t CHARGER_QUIET_MS = 60000;

// Katup normally-closed 12 V. GPIO hanya menyalakan transistor atau modul relay,
// bukan kumparan katup. HIGH = katup terbuka (MOSFET menyala).
// Modul relay yang aktif saat kaki GPIO LOW: tukar dua nilai ini.
const int VALVE_OPEN = HIGH;
const int VALVE_CLOSED = LOW;

// YF-S201 (selang 1/2 inci) sekitar 450 pulsa per liter.
// YF-S401 (selang kecil) sekitar 5880. Ukur 1 liter, hitung pulsa, isi di sini.
const uint32_t PULSES_PER_LITER = 450;

// true: pulsa flowmeter dibuat program, misalnya 100 ml naik sendiri sampai selesai.
// false: pulsa datang dari sensor di GPIO4 (YF-S201 open-collector, pull-up + FALLING).
const bool SIMULATE_FLOW = false;
// Kecepatan tiruan. 25 ml per detik berarti 100 ml selesai sekitar 4 detik.
const uint32_t SIM_ML_PER_SEC = 25;

const uint32_t NO_FLOW_MS = 20000;
const uint32_t RUN_TIMEOUT_MS = 180000;
const uint32_t DEBOUNCE_US = 800;
const uint32_t MAX_ML = 20000;
