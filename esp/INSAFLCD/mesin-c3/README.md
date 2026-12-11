# Mesin air ESP32-C3 (+ UART display 10.1")

Firmware mesin: flowmeter + katup. Menerima perintah JSON dari **display Guition P4** (`esp/kiosk-p4`) dan dari USB Serial.

Panduan kabel & flash lengkap: `esp/kiosk-p4/README.md`.

## Board

- ESP32C3 Dev Module  
- USB CDC On Boot: Enabled  
- Pin: lihat `config.h`

## UART ke display

```
C3 GPIO21 TX  ---->  P4 GPIO29 RX
C3 GPIO20 RX  <----  P4 GPIO28 TX
GND bersama
```

## Uji cepat tanpa display

Serial Monitor 115200:

```text
{"cmd":"status"}
{"cmd":"dispense","ml":100,"order":"t1"}
{"cmd":"stop"}
```

Set `SIMULATE_FLOW true` di `config.h` agar ml naik tanpa sensor.
