#pragma once

// Guition JC8012P4A1 — LCD 10.1" (800x1280) + tautan UART ke ESP32-C3 mesin air.
//
// UART ke C3 memakai header EXTEND2 (hindari CN2/UART0 yang bentrok CH340):
//   P4 GPIO28 TX  -->  C3 GPIO20 RX
//   P4 GPIO29 RX  <--  C3 GPIO21 TX
//   GND bersama
//
// Bila teknisi memakai pin lain, ubah dua define di bawah saja.

#ifndef PIN_C3_TX
#define PIN_C3_TX 28
#endif
#ifndef PIN_C3_RX
#define PIN_C3_RX 29
#endif
#ifndef C3_BAUD
#define C3_BAUD 115200
#endif

// true = progress isi air tetap simulasi lokal (tanpa C3)
#ifndef DEMO_FILL_LOCAL
#define DEMO_FILL_LOCAL 0
#endif
