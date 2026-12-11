# Paket teknisi — Display 10.1" + ESP32-C3

Kirim dua folder ini saja:

1. `esp/kiosk-p4/` — firmware layar Guition 10.1"  
2. `esp/mesin-c3/` — firmware mesin air ESP32-C3  

Panduan lengkap: **`esp/kiosk-p4/README.md`**.

Ringkas kabel:

```
P4 GPIO28 TX ----> C3 GPIO20 RX
P4 GPIO29 RX <---- C3 GPIO21 TX
GND -------------- GND
```

Jangan pakai folder `esp/display-hmi/` (itu sketsa LCD 2.8" lama).
