# Kiosk display 10.1" (Guition ESP32-P4) ↔ ESP32-C3

Firmware UI untuk **JC8012P4A1 / Guition 10.1"** (800×1280, LVGL). Layar bicara ke **ESP32-C3** (kontroler mesin/sensor) lewat UART JSON 115200.

**Unit lapangan:** SKU `10153002-v2`, batch `2633` → `LCD_PANEL_V2 1`. Port unggah **COM15**.

Paket mesin: `mesin-c3/` (atau `esp/mesin-c3/`).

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

## Layar gelap / panel panas

JC8012P4A1 dijual dalam 3 generasi. Firmware harus cocok dengan **dua hal**:

1. **Panel LCD**: lihat angka di stiker belakang casing. `2627` ke bawah → `LCD_PANEL_V2 0`, `2628` ke atas / SKU `*-V2` → `LCD_PANEL_V2 1` (`config.h`). Timing V2: **1500 Mbps + 80 MHz + vsync 4/10/30** (V1: 60 MHz + vsync 4/8/20). Timing V1 di panel V2 membuat gambar bergeser vertikal (header di bawah). Jangan 840 Mbps — layar hitam. Init salah = gelap/panas — **cabut daya segera** bila panel panas.
2. **Revisi chip P4**: `esptool --chip esp32p4 -p COMxx chip_id` → `revision v1.x` = Chip Variant **Before v3.00** (`prev3`), `revision v3.x` = **v3.00 or newer** (`postv3`). Salah pilih = firmware tidak jalan sama sekali.

Log boot di Serial Monitor 115200 (port CH340) harus memuat `psram init ...` lalu `ui siap`. Untuk melihat `LCD ID: ...` dan error driver, set Tools → Core Debug Level = **Info** (fqbn `DebugLevel=info`). Kirim log ini bila masih gagal.

## Mode demo tanpa C3

Di `config.h` set `#define DEMO_FILL_LOCAL 1` — progress isi air lokal (simulasi), untuk uji UI saja.

## Catatan QRIS / Wi-Fi

Alur QRIS di UI masih demo (tombol lanjut). Produksi: isi payload QR dari Insaf `qrContent` (teks `000201...`), bukan URL gambar. Wi-Fi P4 lewat modul C6 di papan (belum diaktifkan di firmware ini).

## Jangan kirim folder

- `kiosk-p4/build/` (hasil compile besar)  
- APK Android / laporan Word (tidak perlu untuk display ini)

## UI modular v2 (portrait)

Kerangka komponen UI baru berada di `ui_v2/`. Resolusi panel tetap portrait 800x1280. Baca `ui_v2/README.md` untuk integrasi komponen dan contoh dashboard.

**Penting:** layar login pada versi prototipe tidak lagi dapat dilewati dengan tap mentah atau tombol demo. Modul autentikasi belum terhubung sehingga tombol Masuk hanya mencatat status placeholder; ini disengaja agar prototipe tidak memberi kesan bahwa login sudah aman.
