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
3. Di layar idle: tahan lama sudut kiri atas → autentikasi PIN → **Menu petugas**.  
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

QRIS dinonaktifkan secara default sampai backend/provider terintegrasi dan status pembayaran diverifikasi. QR payload dummy tidak ditampilkan. Wi-Fi P4 lewat modul C6 di papan belum diaktifkan di firmware ini.

## Jangan kirim folder

- `kiosk-p4/build/` (hasil compile besar)  
- APK Android / laporan Word (tidak perlu untuk display ini)

## UI modular dan autentikasi

Panel pelanggan dimulai pada layar idle. Menu pengelola dibuka dengan menahan sudut kiri atas selama 2 detik, lalu memasukkan PIN administrator. Setup PIN pertama kali dilakukan pada saat masuk menu pengelola. Autentikasi lokal masih single-admin.

## Application services v6 — pengaturan, transaksi, dan fail-closed payment

Versi v6 menambahkan pengaitan service lokal ke UI pengelola:

- Paket harga dan volume dibaca dari NVS dan digunakan pada layar pilihan pelanggan.
- Panel pengelola memiliki layar pengaturan paket dengan tombol +/- dan simpan NVS.
- Panel pengelola memiliki riwayat hingga 20 transaksi lokal; satu order diperbarui (upsert), bukan ditambahkan sebagai baris baru untuk setiap perubahan status.
- Status transaksi: pending, paid, dispensing, done, failed, dan refund review.
- Volume transaksi ditulis berkala per kenaikan sekitar 1 liter untuk mengurangi penulisan flash; perubahan status tetap disimpan.
- Dashboard mengambil angka dari journal lokal, bukan angka contoh statis.
- Konfirmasi pembayaran tunai memerlukan sesi PIN administrator/petugas yang sudah terbuka.
- Perintah dispense ditolak jika belum ada flag pembayaran terverifikasi atau controller C3 tidak terhubung.
- Jika pengisian dihentikan sebelum target atau mesin tidak tersedia setelah pembayaran tunai, transaksi ditandai untuk pemeriksaan/refund.

### QRIS sengaja dinonaktifkan

`INSAF_QRIS_PROVIDER_ENABLED` default `0`. QR contoh/dummy tidak lagi ditampilkan dan sentuhan layar tidak dapat mengubah transaksi menjadi lunas. Jangan mengubah flag menjadi `1` sebelum ada adapter backend/provider yang:

1. Membuat order QRIS dengan order ID dan nominal yang cocok.
2. Memverifikasi status pembayaran dari server/provider (bukan dari UI atau parameter URL yang tidak tervalidasi).
3. Memverifikasi signature/webhook dan mencegah replay/duplikasi.
4. Menggunakan TLS, kredensial perangkat yang aman, timeout, dan idempotency.
5. Mengirim hasil terverifikasi ke firmware melalui kanal yang autentik.

Wi-Fi P4/C6 dan adapter provider belum ada di source yang diserahkan. Karena itu pembayaran QRIS produksi belum selesai.

### Batas integrasi yang masih memerlukan source/hardware

- ZIP v5 yang menjadi basis tidak memuat source firmware ESP32-C3 (`mesin-c3`). Interlock pompa/katup, sensor flow, stop darurat, watchdog, dan protokol retry C3 tidak dapat diverifikasi atau diselesaikan dari source P4 saja.
- Timestamp journal `epoch` masih 0 karena RTC/NTP belum diintegrasikan.
- Printer, export/backup, multi-user/role, reset PIN terotorisasi, dan session timeout belum dibuat.
- `INSAF_QRIS_PROVIDER_ENABLED=0` adalah kondisi aman. Pembayaran tunai tetap memerlukan petugas yang mengonfirmasi penerimaan uang melalui PIN.

### Validasi v6

Source diperiksa secara statis dan struktur ZIP dibuat ulang. Kompilasi Arduino/ESP-IDF serta pengujian layar, touch, UART, sensor, pompa, valve, dan pembayaran belum dilakukan di perangkat fisik. Jangan mengoperasikan mesin dengan air sebelum seluruh checklist hardware dan interlock C3 lulus.

## Application services v7 — session timeout dan recovery boot

v7 menambahkan:

- Sesi pengelola berakhir otomatis setelah 10 menit tanpa aktivitas sentuh. Sentuhan saat sesi aktif memperbarui idle timer.
- Saat boot, transaksi `pending` yang tertinggal ditutup sebagai `failed`; transaksi `paid` atau `dispensing` yang tertinggal menjadi `refund_review`.
- Tidak ada perintah dispense yang dijalankan ulang otomatis dari journal saat boot.
- Perintah dispense memvalidasi volume (1–100.000 ml) dan membatasi Order ID ke karakter alfanumerik, `-`, dan `_` sebelum membuat JSON UART.

Lihat `CHANGELOG-v7.md` dan `VALIDATION-v7.md`. Validasi sintaks lokal menggunakan stub untuk application services dan mesin link berhasil; ini bukan pengganti kompilasi board ESP32-P4 atau uji fisik.

## v8 — kontrol transaksi dan kontrak mesin

Build v8 memperketat perintah UART: P4 hanya mengirim `dispense` ketika C3 mengirim status `idle` yang masih segar (maks. 2,5 detik). Setelah perintah dikirim, P4 masuk state `starting`, menunggu C3 mengirim `running` maksimal 5 detik, dan menolak double-tap. Resume hanya boleh dilakukan setelah C3 kembali `idle`.

Firmware C3 yang akan mengikuti P4 harus mengikuti `docs/ESP32-C3-FIRMWARE-CONTRACT-v1.md`. Pin dan baud UART mengikuti tabel awal README ini. C3 wajib mematikan valve saat boot, stop, error, dan sebelum mengirim `done`.

QRIS tetap nonaktif sampai backend/provider resmi tersedia. Kontrak integrasinya ada di `payment/PROVIDER-ADAPTER-CONTRACT.md`; QR yang tampil atau dipindai bukan bukti pembayaran.


## v9 — integritas journal dan finalisasi pengisian

v9 menambahkan CRC32 per record transaksi, migrasi otomatis format journal v1 ke v2 saat record dibaca, pemeriksaan kesehatan journal saat boot, serta validasi transisi status satu arah. Volume transaksi tidak boleh turun dan metadata order tidak boleh berubah setelah dibuat.

Tombol berhenti manual saat pengisian produksi tidak lagi dapat menandai transaksi `done` hanya karena angka volume di UI telah mencapai target. Transaksi diarahkan ke `refund_review`; status `done` hanya berasal dari konfirmasi state `done` C3 dan volume target yang tercapai. Mode demo lokal tetap mempunyai perilaku simulasi tersendiri.

Lihat `CHANGELOG-v9.md`, `VALIDATION-v9.md`, dan `docs/TRANSACTION-STATE-MACHINE-v1.md`.

## v10 — Multi-user service foundation
Lihat `CHANGELOG-v10.md` dan `VALIDATION-v10.md`. Application Services kini menyediakan akun lokal ADMIN/OPERATOR/TECHNICIAN, validasi role, dan penyimpanan record akun ber-CRC. UI keypad saat ini masih memakai login PIN administrator legacy; layar pemilihan username dan CRUD akun akan diselesaikan pada iterasi UI berikutnya.

### v11
Login layar kini mendukung pemilihan akun Administrator/Operator/Teknisi yang aktif dan menerapkan role akun pada sesi. Lihat `CHANGELOG-v11.md` dan `VALIDATION-v11.md`. UI CRUD akun masih menjadi pekerjaan berikutnya.

## v12 — Manajemen akun & pengaturan
- Buka Menu Petugas sebagai Administrator untuk mengakses **Manajemen akun**.
- Buat akun Operator/Teknisi dengan username 3–15 karakter, nama tampilan, dan PIN 6–8 digit.
- Administrator dapat menonaktifkan akun tambahan; akun yang sedang login tidak dapat dinonaktifkan.
- Akun tambahan dapat mengubah PIN sendiri dari halaman Manajemen Akun.
- Pengaturan mencakup nama depo, harga/volume paket, durasi bilas, dan nilai kecerahan tersimpan. Durasi bilas telah digunakan oleh alur bilas; nilai kecerahan belum diterapkan ke hardware.
- Lihat `CHANGELOG-v12.md` dan `VALIDATION-v12.md` untuk batasan dan status uji.

## v13 — Audit, checkpoint konfigurasi, dan diagnostik
- Audit trail lokal menyimpan 16 event terakhir dengan CRC32. Timestamp berupa uptime, bukan tanggal/jam kalender.
- Administrator dapat membuat dan memulihkan checkpoint konfigurasi di NVS perangkat yang sama. Checkpoint hanya mencakup nama depo, harga/volume paket, durasi bilas, dan nilai kecerahan; akun, PIN, dan transaksi tidak termasuk.
- Diagnostik menampilkan status UART/C3, state/firmware controller, kesehatan journal transaksi, heap bebas, dan uptime.
- Pusat perawatan hanya menampilkan telemetri yang tersedia dan meminta status C3. Tidak ada uji aktuator karena status pompa/valve/sensor terpisah belum ada di kontrak C3 yang tersedia.
- Lihat `CHANGELOG-v13.md` dan `VALIDATION-v13.md`.

## v14 — Laporan transaksi dan kesehatan penyimpanan
- Menu Petugas memiliki **Laporan transaksi** dengan omzet hanya dari transaksi `DONE`, jumlah gagal, transaksi yang perlu pemeriksaan, transaksi pending, dan volume tercatat.
- Laporan mengambil maksimal 20 record journal terakhir. Ini bukan laporan periode akuntansi atau rekonsiliasi provider.
- Diagnostik sistem kini memeriksa record audit trail dan journal transaksi yang valid/tidak terbaca.
- Record rusak hanya ditandai untuk pemeriksaan; tidak dihapus atau diperbaiki otomatis.
- Lihat `CHANGELOG-v14.md` dan `VALIDATION-v14.md`.

## v15 — time foundation and advertising architecture

- Transaction creation stores a Unix epoch only when a trusted time source has called `ins_time_set_epoch`; otherwise epoch remains zero.
- `ins_time_now_epoch()` is based on elapsed `millis()` since sync. It is not a persistent RTC and must be resynchronized after reboot.
- Advertising standby architecture is documented in `docs/ADVERTISING-SYSTEM-DESIGN-v1.md`. Recommended design is CMS/API over HTTPS with local cache and offline playback. The player and network sync are not enabled until network ownership and media filesystem are verified.
- See `docs/TIME-SERVICE-v1.md` and `VALIDATION-v15.md`.


## v16 — Advertising runtime foundation

The portable advertising runtime and its device contract are documented in `advertising/README.md` and `docs/ADVERTISING-DEVICE-CONTRACT-v1.md`. The current milestone validates playlists and gates playback policy, but does not yet download or render media. HTTPS, filesystem/cache, and LVGL image rotation remain disabled until their board integrations are verified. See `CHANGELOG-v16.md` and `VALIDATION-v16.md`.

## v17 standby advertising player

See `CHANGELOG-v17.md` and `advertising/README-v17.md`. The standby screen can rotate locally available images under `A:assets/ads/` every 10 seconds. The `A:` filesystem adapter and media files are not yet supplied by the board setup; the branded standby fallback remains active if no compatible asset is found. CMS/API synchronization is still pending.


## v18 advertising media-cache transaction foundation

Added a filesystem-independent cache commit adapter in `src/advertising/ins_ad_storage.*`. It verifies staged asset size and SHA-256, moves assets into immutable revision directories, and only then activates the new in-memory playlist. Failed commits preserve the previous active playlist. See `docs/ADVERTISING-STORAGE-ADAPTER-v1.md`, `CHANGELOG-v18.md`, and `VALIDATION-v18.md`.

The board filesystem is intentionally not mounted yet: the selected FQBN names `app3M_fat9M_16MB`, but the exact partition CSV/runtime label is not included or verified in this source tree. CMS/HTTPS download, active playlist persistence across reboot, LVGL `A:` registration, and physical media playback remain pending.

## v19 advertising persistence

See `CHANGELOG-v19.md`, `VALIDATION-v19.md`, and `docs/ADVERTISING-STORAGE-ADAPTER-v1.md` for the persistent active-playlist manifest and boot-time media re-verification. The board FATFS mount and network downloader remain gated on verifying the actual partition table and hardware environment. See `CHANGELOG-v21.md`, `VALIDATION-v21.md`, and `docs/ADVERTISING-LVGL-PLAYER-v1.md` for the active-playlist-driven standby player and its current filesystem/decoder gates.

## v20 — Arduino filesystem adapter foundation

`src/advertising/ins_ad_storage_fs.*` now adapts an already-mounted Arduino `fs::FS` instance to the portable cache manager. It implements streaming SHA-256, directory creation, file movement/removal, and a recoverable `.tmp`/`.bak` metadata replacement sequence. Call `ins_ad_storage_recover_atomic_files(fs, "/ads/active.bin")` before `ins_ad_restore_active()` after mount. This adapter does not mount or format a partition. The selected `app3M_fat9M_16MB` scheme still needs its exact CSV/runtime label verified against the installed board package before board initialization is enabled. See `CHANGELOG-v20.md` and `VALIDATION-v20.md`.
