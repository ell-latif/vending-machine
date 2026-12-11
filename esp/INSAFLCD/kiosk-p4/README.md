# Kiosk display 10.1" (Guition ESP32-P4) ↔ ESP32-C3

Firmware UI untuk **JC8012P4A1 / Guition 10.1"** (800×1280, LVGL). Layar komunikasi ke **ESP32-C3 (kontroler mesin/sensor** lewat UART JSON 115200.

Paket code controller mesin: `esp/mesin-c3/`.

## Arsitektur

```
[ Layar Guition P4 10.1" ]  --UART JSON-->  [ ESP32-C3 ]
        UI / QRIS / alur jual                   flowmeter + katup
```

## Kabel UART (wajib)

Pakai header **EXTEND2** di belakang modul P4 (jangan CN2/UART0 — bentrok chip CH340):

| P4 (display) | Sinyal | C3 (mesin) |
|---|---|---|
| **GPIO28** | TX → | **GPIO20** RX |
| **GPIO29** | RX ← | **GPIO21** TX |
| GND | GND | GND |

Pin bisa diubah di `config.h` (`PIN_C3_TX` / `PIN_C3_RX`).

Mesin C3: flow **GPIO4**, katup **GPIO5**, stop **GPIO6**, LED **GPIO7** — lihat `esp/mesin-c3/config.h`.

## Protokol (1 baris JSON)

Display → C3:

```json
{"cmd":"dispense","ml":19000,"order":"P4-1-abcd"}
{"cmd":"stop"}
{"cmd":"status"}
```

C3 → Display:

```json
{"state":"running","ml":1200,"msg":"","fw":"1.0.0-c3"}
```

`state`: `idle` | `running` | `done` | `error`.

## Flash display (P4)

Board Arduino: **ESP32P4 Dev Module**

| Tools | Nilai |
|---|---|
| USB CDC On Boot | Enabled |
| Flash Size | 16MB |
| Partition | 16M Flash (3MB APP / 9.9MB FATFS) |
| PSRAM | Enabled |
| Upload Mode | UART0 / Hardware CDC |
| Upload Speed | 921600 |

Kabel unggah: port **USB-C CH340** (bukan USB OTG HS).

Cepat: `esp/kiosk-p4/upload.ps1` (butuh `arduino-cli` + port CH340).

Library: **lvgl 9.x** (sudah ada `lv_conf.h` di folder ini — salin ke folder library lvgl bila diminta).

## Flash mesin (C3)

Board: **ESP32C3 Dev Module**, USB CDC On Boot **Enabled**.  
Sketch: `esp/mesin-c3/`.

Uji tanpa air: di `mesin-c3/config.h` set `SIMULATE_FLOW true`.

## Cek di lapangan

1. Unggah C3, lalu P4.  
2. Hubungkan 3 kabel UART di atas.  
3. Di layar: login petugas → tahan lama sudut kiri atas → **Menu petugas**.  
4. Baris **ESP32-C3 mesin** harus **Terhubung** (`fw 1.0.0-c3`).  
5. Titik status pojok kanan atas idle: hijau = C3 ok. Merah = UART putus.  
6. Alur jual → setelah bayar/bilas → **Mulai isi** mengirim `dispense` ke C3; progress mengikuti `ml` dari C3.

## Mode demo tanpa C3

Di `config.h` set `#define DEMO_FILL_LOCAL 1` — progress isi air lokal (simulasi), untuk uji UI saja.

## Catatan QRIS / Wi-Fi

Alur QRIS di UI masih demo (tombol lanjut). Produksi: isi payload QR dari Insaf `qrContent` (teks `000201...`), bukan URL gambar. Wi-Fi P4 lewat modul C6 di papan (belum diaktifkan di firmware ini).

## Jangan kirim folder

- `kiosk-p4/build/` (hasil compile besar)  
- APK Android / laporan Word (tidak perlu untuk display ini)
