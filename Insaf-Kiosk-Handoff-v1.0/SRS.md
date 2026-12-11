# SRS: Aplikasi Kiosk Vending Air Insaf

| | |
|---|---|
| Versi | 1.0 |
| Tanggal | 16 November 2026 |
| Status | Draf untuk developer |
| Dokumen induk | [PRD.md](PRD.md) |
| Kontrak API | [api/api-contract.md](api/api-contract.md) · [api/openapi.yaml](api/openapi.yaml) |
| Alur | [flowchart.html](flowchart.html) (nomor langkah 2.x–6.x dirujuk di dokumen ini) |
| Tampilan | [index.html](index.html) · [design-system/](design-system/design-system.md) |

---

## 1. Pendahuluan

### 1.1 Tujuan
Dokumen ini menjelaskan secara rinci perilaku aplikasi kiosk vending air Insaf dan perubahan backend
app.insaf.id yang dibutuhkan, sehingga developer firmware/aplikasi dan developer backend bisa membangun dan
mengujinya tanpa menebak.

### 1.2 Cakupan
- **Aplikasi kiosk**: UI layar sentuh, logika transaksi, kendali katup/pompa/flow sensor, cetak nota Bluetooth, penyimpanan lokal, dan sinkronisasi.
- **Backend app.insaf.id**: endpoint baru/ubahan dan kolom database yang dibutuhkan kiosk (SRS §7).
- **Tidak termasuk**: undian, iklan video, refund otomatis, pengubahan setting dari mesin, multi-bahasa.

### 1.3 Istilah

| Istilah | Arti |
|---|---|
| Kiosk / mesin | Perangkat di depo: layar sentuh + pengendali (ESP32) + katup, pompa, flow sensor, printer |
| Petugas | User yang login di mesin (role 3/4; role 1/2 juga boleh) |
| Paket | Satu baris `listvolume` (liter, harga, keterangan) |
| Bilas | Penyemprotan air dari bawah ke galon terbalik, 2 sesi, SOP |
| Antrean (outbox) | Penyimpanan lokal untuk data yang menunggu dikirim ke server |
| `client_txn_id` | UUID v4 yang dibuat mesin untuk tiap transaksi, kunci anti duplikat |
| RCP | Nomor nota: `RCP-YYYYMMDD-<id_device>-NNNN` |
| cqw | Persen lebar layar (satuan ukuran di design system) |

### 1.4 Referensi kode
- Backend: repo `github.com/DannyRaharja/insaf` (salinan app.insaf.id), terutama `routes/api.php`, `AndroidController.php`, `AuthController.php`, `WinpayController.php`.
- Pola cetak nota: proyek InsafPrint (`Printer/app/.../Printer.kt`, `Receipt.kt`), library ESC/POS DantSu, printer Iware IW-J200BT.

---

## 2. Gambaran umum

### 2.1 Konteks sistem

```
 Pembeli ──sentuh──▶ ┌──────────────────────────┐  HTTPS/JSON   ┌───────────────┐  API  ┌────────┐
 Petugas ──sentuh──▶ │ KIOSK                     │ ────────────▶ │ app.insaf.id  │ ────▶ │ Winpay │
                     │  UI + logika + outbox     │ ◀──────────── │ Laravel+MySQL │ ◀──── │ (QRIS) │
                     │  Pengendali I/O (ESP32)   │               │ dashboard     │callback└────────┘
                     └──┬────────┬────────┬──────┘               └───────────────┘
                     katup/   flow     Bluetooth SPP
                     pompa    sensor   ──▶ Printer thermal 80 mm
```

### 2.2 Kelas pengguna
Pembeli, petugas, teknisi, dan pemilik/admin. Lihat PRD §3.

### 2.3 Lingkungan operasi dan pilihan platform (KEPUTUSAN TERBUKA)

| Kebutuhan | Batasan |
|---|---|
| Layar 7" 480×800 / 10,1" 800×1280 portrait, sentuh kapasitif | Panel RGB/MIPI butuh ESP32-S3 atau ESP32-P4 |
| Printer thermal Bluetooth Classic SPP | **Hanya ESP32 klasik** (WROOM/WROVER). ESP32-S3/C3/P4 tidak punya Bluetooth Classic |
| TLS ke app.insaf.id | Butuh PSRAM untuk kenyamanan di ESP32 |
| Penyimpanan iklan (beberapa MB) | Flash ≥ 16 MB atau kartu SD |

Arsitektur yang memenuhi semua kebutuhan:
- **A. Layar Android (tablet/SBC) + ESP32 klasik sebagai pengendali I/O.**
  - Layar menjalankan UI dan logika. ESP32 hanya mengatur katup, pompa, dan flow sensor lewat UART/USB-serial atau BLE (protokol §3.3).
  - Printer Bluetooth langsung dari Android, dan kode InsafPrint bisa dipakai ulang.
- **B. ESP32-S3/P4 + LVGL**, printer diganti model USB/serial (TTL) dengan ESC/POS yang sama.
- **C. ESP32-S3/P4 + LVGL untuk layar, ditambah ESP32 klasik kedua** sebagai jembatan UART ↔ Bluetooth SPP ke printer.

Seluruh spesifikasi di bawah berlaku untuk A, B, dan C. Bagian yang khusus platform diberi tanda **[Platform]**.

### 2.4 Asumsi
1. `firtsTimeAktif`, `timeNonaktif`, dan `secondTimeAktif` adalah durasi bilas dalam detik (perlu dikonfirmasi teknisi).
2. Satu mesin = satu `id_device`, dan satu mesin punya satu keran isi dan satu nozel bilas.
3. Flow sensor berupa sensor pulsa (mis. YF-S201 atau sejenis). Faktor kalibrasi disimpan per mesin.
4. Satu transaksi = satu paket (qty 1). `totalGalon = 1`, kecuali paket menyatakan lain.

---

## 3. Antarmuka eksternal

### 3.1 Antarmuka pengguna
- 13 layar sesuai [index.html](index.html). Ukuran dan warna mengikuti [design-system](design-system/design-system.md).
- Bahasa Indonesia. Angka ribuan memakai titik ("Rp 9.500") dan desimal memakai koma ("12,4 L").
- Target sentuh minimum 11cqw (53 px di 7"). Tombol utama 17cqw.
- Akses tersembunyi: tekan lama pojok kiri atas (area 15cqw × 15cqw) selama 3 detik di Idle membuka Menu petugas.

### 3.2 Antarmuka perangkat keras (I/O pengendali)

| Sinyal | Arah | Jenis | Keterangan |
|---|---|---|---|
| `VALVE_FILL` | Keluar | Digital → relay/SSR | Katup isi (keran). Aktif = terbuka |
| `VALVE_RINSE` | Keluar | Digital → relay/SSR | Katup nozel bilas |
| `PUMP` | Keluar | Digital → relay | Pompa. Menyala bila salah satu katup terbuka |
| `FLOW_PULSE` | Masuk | Interrupt, tepi naik | Pulsa flow sensor jalur isi |
| `DOOR`/`LEVEL` (opsional) | Masuk | Digital | Sensor pintu/tangki. Bila ada, aktif = error |

Aturan wajib (dikerjakan di firmware pengendali, bukan di UI):
1. Semua keluaran **mati** saat boot, saat reset watchdog, dan saat kehilangan heartbeat dari UI selama > 2 detik (khusus arsitektur A/C).
2. `VALVE_FILL` dan `VALVE_RINSE` tidak boleh terbuka bersamaan.
3. Batas keras: isi ≤ liter target × 1,10, dan bilas ≤ durasi sesi + 5 detik. Melewati batas → semua katup ditutup dan kejadian `HARD_LIMIT` dilaporkan.
4. Watchdog perangkat keras 5 detik.

### 3.3 Protokol UI ↔ pengendali [Platform A/C]
Format baris JSON per pesan lewat UART 115200 8N1 (atau karakteristik BLE), diakhiri `\n`.

| Arah | Pesan | Arti |
|---|---|---|
| UI→MCU | `{"cmd":"ping","seq":1}` | Heartbeat tiap 500 ms. MCU menutup semua katup bila tidak ada ping > 2 dtk |
| UI→MCU | `{"cmd":"rinse","sec":20,"seq":2}` | Buka katup bilas selama `sec` |
| UI→MCU | `{"cmd":"fill","liter":19.0,"seq":3}` | Reset hitungan, isi sampai `liter` |
| UI→MCU | `{"cmd":"pause","seq":4}` / `{"cmd":"resume","seq":5}` / `{"cmd":"stop","seq":6}` | Jeda / lanjut / henti |
| UI→MCU | `{"cmd":"test","out":"VALVE_FILL","sec":5}` | Uji perangkat (menu Perawatan) |
| UI→MCU | `{"cmd":"calib","pulse_per_liter":450}` | Simpan kalibrasi |
| MCU→UI | `{"evt":"ack","seq":3}` | Perintah diterima |
| MCU→UI | `{"evt":"progress","liter":12.4,"lpm":9.8}` | Tiap 250 ms saat mengisi |
| MCU→UI | `{"evt":"rinse_left","sec":12}` | Tiap 1 dtk saat bilas |
| MCU→UI | `{"evt":"done","liter":19.02}` | Isi selesai |
| MCU→UI | `{"evt":"error","code":"NO_FLOW","liter":3.1}` | Lihat katalog error §9 |

[Platform B]: fungsi yang sama dipanggil langsung di firmware dengan nama yang sama.

### 3.4 Printer
- Bluetooth Classic SPP, UUID `00001101-0000-1000-8000-00805F9B34FB`. Printer dipasangkan sekali, dan alamat MAC disimpan di konfigurasi.
- Kertas 80 mm, area cetak 72 mm, 203 dpi, **48 karakter per baris** (font A).
- Setiap cetak: sambung → `ESC @` → cek status → isi → potong → putus. Printer hanya menerima satu koneksi.
- Perintah ESC/POS yang dipakai:

| Perintah | Byte | Fungsi |
|---|---|---|
| Inisialisasi | `1B 40` | Reset |
| Rata tengah / kiri | `1B 61 01` / `1B 61 00` | Perataan |
| Tebal on/off | `1B 45 01` / `1B 45 00` | Tebal |
| Cetak raster logo | `1D 76 30 00 xL xH yL yH d…` | Logo monokrom 480 px lebar |
| Status kertas | `10 04 04` | Jawaban bit 5–6 = 1 → kertas habis |
| Feed + potong | `1B 64 04` lalu `1D 56 42 00` | Potong sebagian |

### 3.5 Antarmuka perangkat lunak (API)
- Base `https://app.insaf.id/api`, JSON, `Authorization: Bearer <token>`, `Accept: application/json`.
- Kontrak lengkap per endpoint ada di [api/api-contract.md](api/api-contract.md) dan [api/openapi.yaml](api/openapi.yaml).
- Timeout klien: koneksi 5 dtk, baca 10 dtk. Retry hanya untuk GET dan endpoint idempoten (lihat §6.2).

| Endpoint | Langkah | Status |
|---|---|---|
| `POST /login`, `GET /profile`, `POST /logout` | 2.5, 2.7, ganti petugas | Ada |
| `GET /GetLastValue` | 2.9, latar C | Ubah: + `bilasAktif`, `timeNonaktif` |
| `GET /GetIklan` + unduh file | 2.9, latar D | Ada (parse manual) |
| `GET /generate-qris` | 3.4 | Ubah: harga dari server |
| `GET /CekPymentLokal`, `GET /cek-payment` | 3.6 | Ada |
| `POST /kiosk/orders/{order_number}/cancel` | 3.6 | Baru |
| `POST /PushLog2` | 3.12 | Ubah: + `client_txn_id` |
| `POST /PushLogHistory` | latar A | Ubah: + `client_txn_id`, `paymentMethod` wajib |
| `POST /kiosk/heartbeat` | latar B | Baru |
| `POST /kiosk/receipts`, `POST /kiosk/receipt-prints` | 6.8 | Baru |

---

## 4. Fitur sistem

### 4.1 Mesin status (state machine)

| State | Layar | Masuk dari | Keluar ke | Timeout |
|---|---|---|---|---|
| `SETUP` | Setup teknisi | Boot tanpa `id_device` | `LOGIN` | — |
| `LOGIN` | Login petugas | Boot tanpa token, logout, 401 | `IDLE`, `UNAVAILABLE` | — |
| `IDLE` | Iklan layar penuh | Login, selesai, batal | `SELECT`, `STAFF_MENU`, `UNAVAILABLE` | — |
| `SELECT` | Pilih jumlah | Sentuh Idle | `PAY_QR`, `PAY_OFFLINE`, `IDLE` | 30 dtk → `IDLE` |
| `PAY_QR` | Bayar QRIS | Pilih paket (online) | `PAID`, `SELECT`, `CASH_CONFIRM` | `expiredAt` → batal → `SELECT` |
| `PAY_OFFLINE` | Bayar offline | Pilih paket (offline / QR gagal) | `CASH_CONFIRM`, `SELECT` | 120 dtk → `SELECT` |
| `CASH_CONFIRM` | Popup tunai | Tombol tunai | `PAID` (Ya), state sebelumnya (Tidak) | — |
| `PAID` | (transisi) | Lunas | `RINSE_READY` bila bilas aktif, selain itu `FILL_READY` | — |
| `RINSE_READY` | Balik galon | `PAID` | `RINSING` | **tanpa timeout** (sudah dibayar) |
| `RINSING` | Bilas berjalan | Mulai bilas | `FILL_READY`, `ERROR` | durasi sesi |
| `FILL_READY` | Tegakkan galon | Bilas selesai / `PAID` | `FILLING` | tanpa timeout |
| `FILLING` | Mengisi | Mulai isi | `DONE`, `ERROR` | `NO_FLOW` 10 dtk |
| `DONE` | Selesai + nota | Isi selesai | `IDLE` | 15 dtk → `IDLE` |
| `STAFF_MENU` | Menu petugas | Tekan lama 3 dtk | `IDLE`, `LOGIN`, `MAINTENANCE` | 60 dtk → `IDLE` |
| `MAINTENANCE` | Perawatan (teknisi) | Menu | `STAFF_MENU` | 10 menit → `STAFF_MENU` |
| `UNAVAILABLE` | Tidak tersedia | Suspend, error HW, perawatan | `IDLE` saat pulih | cek ulang tiap 60 dtk |
| `ERROR` | Pesan error di layar aktif | Error HW saat bilas/isi | `DONE` (liter aktual) | — |

Aturan global:
- Transisi ke `UNAVAILABLE` karena suspend **tidak boleh** memotong transaksi yang sudah `PAID`. Transaksi diselesaikan dulu.
- Selama `RINSING`/`FILLING`, layar tidak boleh kembali ke Idle karena timeout.
- Saat masuk `IDLE`, semua keluaran perangkat keras dipastikan mati.

### 4.2 Setup dan sesi (flowchart §2)
- **Penyimpanan konfigurasi**: `device_id`, `wifi_ssid`, `wifi_pass` (terenkripsi bila platform mendukung), `server_url`, `pulse_per_liter`, `printer_mac`, `printer_name`, `contact_phone`.
- **Login**: kirim `email`, `password`. Respons login memberi `access_token` dan `allowDevice`. **Bentuk `allowDevice` berbeda per role** (`AuthController.php:54-87`):
  - role 1/2 → **objek** `{"id_device":"All","status":"allow"}` → boleh di semua mesin
  - role 3/4 → **array** → cari elemen dengan `id_device == device_id`. Bila tidak ada, tolak. Bila `status == "suspend"`, masuk `UNAVAILABLE`.
  - Parser harus menerima kedua bentuk.
- **Sesi tersimpan**: `token`, `token_saved_at`, `user {id, name, role}`. Dianggap kedaluwarsa lokal setelah 30 hari sejak pemakaian terakhir (server juga memperpanjang 30 hari tiap dipakai).
- **401 dari endpoint mana pun** → hapus token → setelah transaksi aktif selesai, masuk `LOGIN`.
- **Daftar petugas terakhir**: maksimal 5 `{name, email}`, tanpa password.

### 4.3 Konfigurasi dan cache (latar C)
- Panggil `GetLastValue` saat login, setiap 15 menit di `IDLE`, dan saat online kembali.
- Simpan `ListVolume[]` (id, litter, price, keterangan), `firtsTimeAktif`, `timeNonaktif`, `secondTimeAktif`, `bilasAktif`, `BatasVolume` dan `config_fetched_at`.
- Nilai `firtsTimeAktif` bisa berupa `'-'` bila setting tidak ada (lihat kontrak). Perlakukan `'-'`, null, atau ≤ 0 sebagai 0.
- `bilasAktif` tidak ada di respons (server lama) → anggap `true` bila `firtsTimeAktif > 0`.
- `GET /profile` setiap 15 menit untuk memantau suspend.

### 4.4 Iklan (latar D)
- Jadwal: saat login dan setiap hari pukul 02:00 waktu lokal. Bila mesin mati saat itu, jalankan pada idle pertama setelah > 24 jam sejak cek terakhir.
- Parse respons `GetIklan`: setiap item → `stripslashes` → buang tanda kutip → path relatif `iklan/<file>` → URL `https://app.insaf.id/assesst/img/<path>`.
- Bandingkan dengan daftar lokal berdasarkan nama file:
  1. unduh file baru ke folder `ads.tmp/`
  2. bila semua berhasil, tulis `ads.json` baru (urutan dari server) secara atomik
  3. hapus file yang tidak ada lagi di daftar.
- Gagal → pertahankan iklan lama, dan coba lagi tiap 1 jam (maksimal 6× per hari).
- Batas ukuran per file 5 MB. Format JPG/PNG. **[Platform B]**: ubah ke ukuran panel saat unduh untuk menghemat memori.
- Tampilan: `cover` ke ukuran layar, ganti tiap 8 dtk, urutan sesuai server. Tanpa iklan → layar merek default.

### 4.5 Pilih paket (langkah 3.2)
- Sumber: cache `ListVolume`, diurutkan `litter` naik. Paket dengan `litter` terbesar → kartu lebar dengan tag "Paling laris".
- Label kartu: `litter` + "L", nama = `keterangan`, harga = `price`.
- Daftar kosong → tampilkan "Menu belum diatur. Hubungi petugas." dan jangan lanjut.

### 4.6 Pembayaran

**QRIS (online):**
1. `GET /generate-qris` dengan `id_volume`, `qty=1`, `id_device`, `user_id` (selama transisi backend juga `totalPrice`).
2. Simpan `order_number`, `contractId`, `expiredAt` ke transaksi aktif.
3. Render `qr_content` sebagai QR (ECC level M) pada area minimal 55cqw. Bila `data.qrContent` dari Winpay kosong, **jangan tampilkan QR**; anggap `QR_CREATE_FAILED` (lihat §7.4: server saat ini mengisi QR statis merchant lain).
4. Polling `CekPymentLokal?order_number=` tiap 3 dtk. Bila 3× berturut-turut gagal jaringan, panggil `cek-payment` sekali.
5. `success` → `PAID(QRIS)`. `failed` → batal → `SELECT`.
6. Waktu habis (`expiredAt`) → panggil cancel (`reason=timeout`). Bila jawabannya 409 → `PAID(QRIS)`.

**Batal**: cancel (`reason=user_cancel`). 409 → `PAID(QRIS)`. Offline → simpan permintaan cancel ke outbox.

**Tunai**:
- Popup "Uang Rp {total} sudah diterima?". "Ya" → bila ada order QR, cancel (`reason=switch_cash`).
  - Jawaban 409 → **QRIS sudah lunas**: tampilkan "Pembayaran QRIS sudah masuk, uang tunai dikembalikan" lalu `PAID(QRIS)`.
  - Selain itu → `PAID(TUNAI)`.
- Offline: langsung `PAID(TUNAI)` setelah "Ya".

Saat `PAID`, buat record transaksi lokal (§5.2) dengan `status=PAID` **sebelum** air mengalir.

### 4.7 Bilas (langkah 3.8–3.9, flowchart §5A)
- Aktif bila `bilasAktif && firtsTimeAktif > 0`.
- Urutan:
  1. `RINSE_READY` → tekan "Mulai bilas"
  2. `rinse(firtsTimeAktif)`
  3. jeda `timeNonaktif`
  4. bila `secondTimeAktif > 0` → `rinse(secondTimeAktif)`
  5. `FILL_READY`
- Jeda: kirim `pause`, simpan sisa detik, tampilkan "Lanjut". Lanjut → `rinse(sisa)`.
- Bilas tidak mengubah transaksi dan tidak dicatat.

### 4.8 Pengisian (langkah 3.10, flowchart §5B)
- `fill(litter_paket)`. UI menampilkan `progress.liter` (1 desimal), sisa liter, dan perkiraan waktu `sisa / lpm`.
- Jeda → `pause`. Pilihan Lanjut (`resume`, hitungan berlanjut) atau Selesai (`stop`).
- `done` atau `stop` → `liter_actual` disimpan ke transaksi.
- `error NO_FLOW` / `HARD_LIMIT` → katup tertutup, pesan, lalu transaksi diselesaikan dengan `liter_actual` dan flag `incomplete=true` (disimpan lokal, ditampilkan di rekap shift).

### 4.9 Pencatatan transaksi (langkah 3.11–3.12, latar A)
- Saat isi berhenti: transaksi lokal → `status=COMPLETED`, lalu masuk outbox `push_log`.
- Pemetaan ke API:

| Field API | Nilai |
|---|---|
| `client_txn_id` | UUID v4 transaksi |
| `id_device` | `device_id` |
| `user_id` (`PushLog2`) / `id_user` (`PushLogHistory`) | id petugas saat transaksi dimulai |
| `totalLitter` | `liter_actual` dibulatkan 2 desimal |
| `totalGalon` | `qty` (1) |
| `totalHarga` | harga paket |
| `paymentMethod` | `QRIS\|ONLINE` atau `OFFLINE` |
| `orderID`, `contractID` | dari generate-qris (null untuk tunai offline) |
| `waktu` (`PushLogHistory`) | waktu selesai, format `YYYY-MM-DD HH:mm:ss` WIB |

- Online: coba `PushLog2` sekali, **hanya bila transaksi selesai < 60 detik lalu** (`PushLog2` mencatat `waktu = now()` server, `AndroidController.php:266`). Gagal atau lebih lama → biarkan di outbox untuk `PushLogHistory`, yang menerima `waktu` dari mesin.
- Proses latar A: tiap 30 dtk dan saat online kembali, kirim batch ≤ 20 item via `PushLogHistory`. Item dihapus saat sukses atau `duplicate`. Backoff 30 dtk → 1 → 2 → 5 menit.

### 4.10 Nota (flowchart §6)
- Nomor: `RCP-` + tanggal lokal `YYYYMMDD` + `-` + `device_id` + `-` + urut 4 digit, di-reset tiap hari. Dibuat saat cetak pertama dan disimpan di transaksi.
- Data receipt dikirim lewat outbox `receipt` → `POST /kiosk/receipts`. Setiap cetak → outbox `receipt_print` → `POST /kiosk/receipt-prints`.
- Cetak ulang dari menu: daftar transaksi hari ini, cetak dengan nomor sama, `action=reprint`.
- Tata letak: §8.

### 4.11 Heartbeat (latar B)
- Dikirim tiap 60 dtk saat online, berisi `id_device`, `app_version`, `operator_user_id`, `printer_status`, `queue_pending`, `sent_at`.
- `printer_status` = hasil cetak/cek terakhir. Mesin tidak menyambung ke printer hanya untuk heartbeat.

### 4.12 Menu petugas dan perawatan
- **Rekap shift**: transaksi lokal dengan `user_id` = petugas aktif sejak `login_at`. Isinya jumlah, liter, total QRIS, total tunai, dan jumlah `incomplete`. Bisa dicetak (format 48 kolom).
- **Printer**: tampilkan perangkat yang dipasangkan, pilih, dan cetak tes.
- **Antrean**: jumlah item per jenis dan tombol "Kirim sekarang".
- **Cetak ulang nota**: lihat §4.10.
- **Perawatan** (role 1/2): uji output (maks 10 dtk), kalibrasi (isi wadah 1 L → `pulse_per_liter` = pulsa terhitung), dan buka Setup.
- **Ganti petugas**: logout (§4.2).

### 4.13 Layar "Tidak tersedia"
Pemicu dan pesannya:

| Pemicu | Pesan |
|---|---|
| Suspend | "Mesin sedang tidak tersedia. Silakan hubungi pengelola." |
| Error perangkat keras (`HW_*`) | "Mesin sedang mengalami gangguan." |
| `MAINTENANCE` | "Sedang perawatan rutin." |

Layar ini menampilkan kontak pengelola (`contact_phone`) dan `device_id`.

---

## 5. Kebutuhan data lokal

### 5.1 Penyimpanan
[Platform A]: SQLite. [Platform B/C]: LittleFS/SD + file JSON per item (tulis ke `.tmp` lalu rename agar atomik).
Semua penulisan transaksi harus **tahan mati listrik**: data yang sudah dikonfirmasi tulis tidak boleh hilang.

### 5.2 Skema

```jsonc
// config (permanen)
{ "device_id":"WS-0142", "server_url":"https://app.insaf.id", "pulse_per_liter":450,
  "printer_mac":"66:22:..", "printer_name":"RPP02N", "contact_phone":"0812...", "app_version":"1.0.0" }

// session
{ "token":"…", "token_saved_at":"2026-11-16T07:00:00+07:00",
  "user":{"id":12,"name":"Rina","role":4}, "login_at":"…", "recent":[{"name":"Rina","email":"rina@…"}] }

// cache
{ "fetched_at":"…", "list_volume":[{"id":3,"litter":19,"price":9500,"keterangan":"Galon penuh"}],
  "firtsTimeAktif":20, "timeNonaktif":3, "secondTimeAktif":20, "bilasAktif":true, "BatasVolume":2000 }

// ads.json
{ "checked_at":"…", "items":[{"file":"iklan/1786490456_x.jpg","local":"ads/1786490456_x.jpg"}] }

// transaction (satu per transaksi, disimpan 30 hari)
{ "client_txn_id":"uuid", "user_id":12, "volume_id":3, "litter_target":19, "qty":1, "price":9500,
  "payment":"QRIS|ONLINE", "order_number":"INV-1794805342", "contract_id":"…",
  "status":"PAID|COMPLETED", "liter_actual":19.02, "incomplete":false,
  "started_at":"…", "paid_at":"…", "finished_at":"…", "receipt_number":null }

// outbox item
{ "id":"uuid", "type":"push_log|cancel_order|receipt|receipt_print", "payload":{…},
  "attempts":0, "next_try_at":"…", "created_at":"…" }

// rcp_counter
{ "date":"20261116", "next":232 }
```

### 5.3 Retensi
- Transaksi lokal: 30 hari (untuk rekap dan cetak ulang).
- Outbox: sampai terkirim. Bila > 7 hari, tampilkan peringatan di menu petugas dan sertakan di heartbeat.

---

## 6. Kebutuhan non-fungsional

### 6.1 Kinerja
- Sentuhan → respons visual ≤ 150 ms.
- Idle → layar Pilih ≤ 300 ms.
- Pilih paket → QR tampil ≤ 5 dtk (median, online).
- Pembaruan angka liter ≥ 4× per detik.

### 6.2 Keandalan dan offline
- Penjualan tunai berfungsi tanpa internet tanpa batas waktu, dengan kapasitas outbox ≥ 2.000 transaksi.
- Endpoint idempoten (`PushLog2`/`PushLogHistory` dengan `client_txn_id`, receipts per `receipt_number`, cancel) boleh di-retry. `generate-qris` **tidak boleh** di-retry otomatis.
- Mesin pulih ke `IDLE` (atau melanjutkan transaksi `PAID` yang belum selesai) setelah mati listrik. Transaksi `PAID` yang belum diisi ditampilkan lagi di layar `FILL_READY`.

### 6.3 Keamanan
- HTTPS dengan verifikasi sertifikat (CA bundle tertanam). Tidak boleh menonaktifkan verifikasi.
- Token disimpan di partisi terenkripsi bila platform mendukung (NVS encryption / Android Keystore). Password tidak pernah disimpan.
- Menu petugas tidak menampilkan token atau data pribadi lain selain nama.
- Konfirmasi tunai tanpa PIN adalah risiko yang diterima di v1 (PRD Non-Goals).

### 6.4 Keselamatan
Lihat §3.2 aturan wajib. Kegagalan UI tidak boleh membiarkan katup terbuka.

### 6.5 Pemeliharaan dan pembaruan
- Versi aplikasi (`app_version`, semver) dikirim lewat heartbeat.
- Pembaruan OTA: [Platform A] lewat APK, mengikuti pola `assesst/apk/versi.json`. [Platform B/C] lewat partisi OTA ESP32. Mekanisme rinci di luar v1, tapi partisi harus disiapkan.
- Log lokal berputar (≤ 1 MB) berisi transisi state, error, dan respons API non-2xx.

### 6.6 Aksesibilitas dan keterbacaan
- Kontras teks utama ≥ 4,5:1. Ukuran teks ≥ 15 px di 7".
- Status tidak boleh hanya disampaikan lewat warna. Selalu ada ikon atau teks.

---

## 7. Perubahan backend app.insaf.id

### 7.1 Database (migration baru)

```sql
ALTER TABLE log2   ADD COLUMN client_txn_id CHAR(36) NULL, ADD UNIQUE KEY uq_log2_client_txn (client_txn_id);
ALTER TABLE device ADD COLUMN last_seen DATETIME NULL, ADD COLUMN app_version VARCHAR(20) NULL,
                   ADD COLUMN printer_status VARCHAR(20) NULL, ADD COLUMN queue_pending INT NULL;
ALTER TABLE settings ADD COLUMN bilasAktif TINYINT(1) NOT NULL DEFAULT 1,
                     ADD COLUMN timeNonaktif INT NOT NULL DEFAULT 0;
-- orders.payment_status menerima nilai baru 'cancelled' (+ kolom cancel_reason VARCHAR(20) NULL, cancelled_at DATETIME NULL)

CREATE TABLE kiosk_receipts (
  id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
  receipt_number VARCHAR(40) NOT NULL UNIQUE,
  client_txn_id CHAR(36) NOT NULL,
  id_device VARCHAR(50) NOT NULL,
  order_number VARCHAR(40) NULL,
  operator_user_id BIGINT UNSIGNED NOT NULL,
  payment_method VARCHAR(10) NOT NULL,      -- QRIS | TUNAI
  items JSON NOT NULL,                       -- [{name, qty, price}]
  total INT NOT NULL,
  issued_at DATETIME NOT NULL,
  created_at TIMESTAMP NULL, updated_at TIMESTAMP NULL,
  KEY idx_receipt_txn (client_txn_id), KEY idx_receipt_device (id_device, issued_at)
);
CREATE TABLE kiosk_receipt_prints (
  id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
  receipt_number VARCHAR(40) NOT NULL,
  action VARCHAR(10) NOT NULL,               -- print | reprint
  user_id BIGINT UNSIGNED NOT NULL,
  printer_name VARCHAR(60) NULL,
  printed_at DATETIME NOT NULL,
  created_at TIMESTAMP NULL,
  UNIQUE KEY uq_print (receipt_number, action, printed_at)  -- idempoten
);
```

Catatan: `settings` punya baris `id_device='all'` dan per-device. Kolom baru mengikuti aturan prioritas yang sama (per-device dulu).

### 7.2 Endpoint
Lihat [api/api-contract.md](api/api-contract.md) untuk detail request/response. Aturan otorisasi untuk semua endpoint yang dipakai kiosk: `id_device` harus termasuk `user_devices` milik user token, kecuali role 1/2. Pelanggaran → 403.

### 7.3 Dashboard
- Setting Global: sakelar "Bilas aktif" dan isian "Jeda antar sesi (detik)".
- Dashboard/list-device: status Online bila `last_seen` < 3 menit, kolom versi aplikasi, dan jumlah antrean.
- Alert service: badge di dashboard bila liter sejak service ≥ 90% `litterSetpoint` (kuning) atau ≥ 100% (merah).
- History/detail-device: kolom No. RCP dan jumlah cetak/cetak ulang.
- Transaksi: status `cancelled` + alasan.

### 7.4 Keamanan dan uang (wajib sebelum uji lapangan)
- **Hapus fallback QR statis** di `generateQris` (`WinpayController.php:163`). Bila Winpay tidak mengirim `qrContent`, server saat ini mengisi `qr_content` dengan QR statis **milik merchant lain**, sehingga pembeli bisa membayar ke rekening yang salah. Seharusnya server membalas error dan tidak membuat order.
- **Callback setelah dibatalkan**: callback Winpay saat ini menimpa status apa pun (`WinpayController.php:340-348`). Bila order sudah `cancelled` lalu callback sukses datang, set `paid_after_cancel` (bukan `success`) dan tampilkan di dashboard untuk refund/tindak lanjut.
- **`order_number` unik antarmesin**: saat ini `"INV-" . time()` (`WinpayController.php:101`), sehingga dua mesin di detik yang sama bisa bentrok. Tambahkan `id_device` + angka acak.
- Hapus `GET /api/tes-callback`.
- Verifikasi signature di `callbackSubmerchant`.
- Harga QRIS dihitung server (`id_volume`).

---

## 8. Format nota (48 kolom)

```
                 [LOGO 480 px]
        AIR MINUM ISI ULANG BERKUALITAS         (tebal, tengah)
      Jl. Contoh No. 1 · WA 0812-0000-0000      (tengah)
------------------------------------------------
No                     RCP-20261116-WS-0142-0231
Tgl                             16/11/2026 09:42
Operator                                    Rina
------------------------------------------------
Isi Ulang Galon Besar 19L
  1 x 9.500                                9.500
------------------------------------------------
TOTAL                                      9.500   (tebal)
Bayar                                       QRIS
------------------------------------------------
        Terima kasih atas kunjungan Anda        (tengah)
```

Aturan:
- Kiri-kanan dirapikan dengan padding spasi sampai tepat 48 karakter.
- Nama item lebih dari 48 karakter dipotong, tidak dilipat.
- Angka memakai titik ribuan tanpa "Rp". Bilas tidak ditulis.
- Alamat dan WA diambil dari konfigurasi.

Sumber pola: `Receipt.kt` InsafPrint (sudah teruji 11 unit test).

---

## 9. Katalog error

| Kode | Sumber | Pesan ke pengguna | Tindakan sistem |
|---|---|---|---|
| `NET_OFFLINE` | Klien | Banner "Mesin sedang offline. Silakan bayar tunai ke petugas." | Mode tunai saja |
| `AUTH_INVALID` | 401 | "Sesi berakhir, silakan login lagi." | Hapus token → LOGIN |
| `DEVICE_NOT_ASSIGNED` | Validasi allowDevice | "Akun Anda tidak terdaftar di mesin ini." | Tetap di LOGIN |
| `DEVICE_SUSPENDED` | allowDevice status | Layar Tidak tersedia | Cek ulang tiap 60 dtk |
| `QR_CREATE_FAILED` | generate-qris non-200 | "QRIS sedang bermasalah. Silakan bayar tunai." | Ke PAY_OFFLINE |
| `QR_EXPIRED` | Timer | "Waktu pembayaran habis." | Cancel → SELECT |
| `ORDER_ALREADY_PAID` | Cancel 409 | "Pembayaran QRIS sudah masuk." | PAID(QRIS) |
| `NO_FLOW` | MCU | "Air tidak mengalir. Silakan panggil petugas." | Tutup katup, catat liter aktual |
| `HARD_LIMIT` | MCU | "Pengisian dihentikan otomatis." | Tutup katup, catat |
| `HW_LINK_LOST` | UI↔MCU | Layar Tidak tersedia | Coba sambung ulang tiap 5 dtk |
| `PRINTER_UNREACHABLE` | Bluetooth | "Printer mati atau belum dipasangkan." | Transaksi tetap tersimpan |
| `PRINTER_NO_PAPER` | DLE EOT | "Kertas printer habis." | Bisa cetak ulang nanti |
| `MENU_EMPTY` | Cache kosong | "Menu belum diatur. Hubungi petugas." | Tidak bisa lanjut |

---

## 10. Skenario uji penerimaan

| # | Skenario | Hasil yang diharapkan |
|---|---|---|
| T1 | Login dengan akun yang tidak ditugaskan ke mesin | Ditolak `DEVICE_NOT_ASSIGNED` |
| T2 | Mesin mati listrik lalu menyala, token masih berlaku | Langsung ke Idle |
| T3 | QRIS dibayar | Lanjut otomatis ≤ 6 dtk setelah callback; log2 berisi `QRIS\|ONLINE` dan user petugas |
| T4 | Pilih tunai di layar QRIS, lalu Ya | Order QR menjadi `cancelled`; log2 berisi `OFFLINE` |
| T5 | Pembeli sudah membayar QRIS, petugas menekan tunai | Cancel → 409 → diperlakukan lunas QRIS, tidak tercatat dobel |
| T6 | Cabut internet, jual 3× tunai, sambungkan lagi | 3 baris log2 masuk, tanpa duplikat, `waktu` = waktu transaksi asli |
| T7 | Kirim ulang batch yang sama ke PushLogHistory | Semua `duplicate`, jumlah log2 tidak bertambah |
| T8 | `bilasAktif=false` | Setelah lunas langsung ke "Tegakkan galon" |
| T9 | `secondTimeAktif=0` | Hanya satu sesi bilas |
| T10 | Tutup suplai air saat mengisi | `NO_FLOW` dalam 10 dtk, katup tertutup, liter aktual tercatat |
| T11 | Matikan UI saat mengisi (arsitektur A/C) | MCU menutup katup ≤ 2 dtk |
| T12 | Printer mati lalu cetak | Pesan `PRINTER_UNREACHABLE`, transaksi aman |
| T13 | Cetak ulang nota | Nomor sama, audit `reprint` sampai di server |
| T14 | Ganti iklan di dashboard | Mesin memutar iklan baru paling lambat keesokan hari (atau setelah login ulang) |
| T15 | Mesin dimatikan | Dashboard menampilkan offline ≤ 3 menit |
| T16 | Suspend mesin dari dashboard saat idle | Layar Tidak tersedia ≤ 15 menit (atau saat heartbeat berikut bila server mengembalikan status suspend) |
| T17 | Liter sejak service ≥ 100% | Alert merah di dashboard, mesin tetap menjual |
| T18 | Tampilan 7" dan 10,1" | Tidak ada teks terpotong atau tumpang tindih; cocok dengan mockup |

---

## 11. Keterlacakan

| PRD | SRS | Flowchart |
|---|---|---|
| US-001 Setup | §4.2, §5.2 config | 2.2 |
| US-002–004 Login/sesi | §4.2 | 2.3–2.10 |
| US-005 Konfigurasi | §4.3 | latar C |
| US-006–007 Iklan | §4.4 | Idle, latar D |
| US-008 Pilih | §4.5 | 3.2 |
| US-009–012 Bayar | §4.6 | 3.3–3.7, §4 |
| US-013 Bilas | §4.7, §3.3 | 3.8–3.9, 5A |
| US-014 Isi | §4.8, §3.2–3.3 | 3.10, 5B |
| US-015 Catat | §4.9, §5 | 3.11–3.12, latar A |
| US-016 Selesai | §4.1 DONE | 3.13–3.14 |
| US-017–018 Nota | §4.10, §3.4, §8 | 6.x |
| US-019–021 Menu | §4.12 | §8 |
| US-022 Heartbeat | §4.11 | latar B |
| US-023 Tidak tersedia | §4.13 | C → Tidak tersedia |
| US-024 Keselamatan | §3.2, §6.4 | 5 (catatan) |
| US-B01–B08 Backend | §7 | Daftar API |
