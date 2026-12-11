# Kebutuhan fitur kiosk vending Insaf

Disusun 2026-11-16 dari kode `app.insaf.id` (repo ini, commit `1b56311`), proyek InsafPrint
(`../Printer`, server live di `print.insaf.id`), dan keputusan pemilik.
Mockup: [index.html](index.html) · Flowchart: [flowchart.html](flowchart.html).

Kiosk baru menggantikan tablet Android (InsafV2_2.apk). **Semua data yang dikirim tablet sekarang
harus tetap dikirim kiosk**, karena dashboard membacanya.

Tanda: ✅ sudah ada di backend · 🟡 ada, tapi harus dipakai dengan benar · 🔴 perlu perubahan backend.

## Keputusan pemilik (16 Nov 2026)

| Topik | Keputusan |
|---|---|
| Bayar tunai | Popup sederhana "Uang Rp X sudah diterima?" Ya/Tidak, dioperasikan petugas, **tanpa PIN** untuk sekarang. |
| Bilas | **SOP, tidak ditanyakan.** Berjalan otomatis setelah lunas bila setting bilas aktif (durasi > 0); bila tidak, langsung ke isi galon. Gratis, 2 sesi, durasi dari server. **Tidak dicatat** di nota maupun log2. |
| Nota | Dicetak langsung ke printer Bluetooth. Baris tambahan: **Bayar: QRIS/TUNAI**. Nomor RCP dan audit cetak/cetak ulang **digabung ke app.insaf.id** lewat aplikasi ini. Tidak ada login kedua ke print.insaf.id; pakai token login yang sama. |
| Login | Hanya user yang ditugaskan ke mesin. Teknisi juga boleh login sebagai petugas jaga, tapi umumnya untuk pemeliharaan. |
| Undian | **Dinonaktifkan** di versi ini. `usergerai` = pembeli yang mendaftar di gerai untuk promo mendatang, bukan petugas. |
| Online / heartbeat | Perlu ditambahkan (§5). |
| Batas liter service | Jadi **alert di dashboard** app.insaf.id. Kiosk tidak memblokir penjualan. |
| Offline | Aplikasi tetap bekerja, cache lokal, dan sinkron otomatis saat tersambung lagi. Saat offline hanya tunai. |
| Bug dashboard | Dicatat saja (§7). Fokus sekarang aplikasi kiosk. |
| Idle | Iklan layar penuh dari server, disimpan lokal, cek update harian. Menu petugas: tekan lama pojok kiri atas 3 detik. |

## 1. Alur kiosk ↔ API

| Langkah kiosk | Endpoint | Catatan |
|---|---|---|
| Login petugas | ✅ `POST /api/login`, `GET /api/profile` | Tolak bila `allowDevice` tidak memuat `id_device` mesin ini; status `suspend` → layar Tidak tersedia. Role 1/2 = `All`. |
| Konfigurasi | 🟡 `GET /api/GetLastValue?id_device=` | `ListVolume`, `firtsTimeAktif`/`secondTimeAktif` (bilas), `BatasVolume`. 🔴 Tambah `timeNonaktif` (jeda bilas). |
| Iklan | 🟡 `GET /api/GetIklan` | Idle = iklan **layar penuh**, diputar bergantian. File diunduh dan disimpan di mesin, dicek pembaruannya **sekali sehari** (+ saat login); offline tetap memutar iklan lama. Item respons masih berbentuk `"iklan\/x.jpg"` → `stripslashes` + buang kutip. Rekomendasi materi 9:16 (1080×1920). |
| Bayar QRIS | ✅ `GET /api/generate-qris` → polling `GET /api/CekPymentLokal` | QR berlaku 7 menit. |
| Batal / beralih tunai | 🔴 endpoint batalkan order | Tanpa ini, order QR yang ditinggal tetap `pending` di halaman Transaksi. |
| Tunai | 🟡 `POST /api/PushLog2` `paymentMethod=OFFLINE` | Wajib eksplisit; default PushLog2 = `QRIS\|ONLINE`. |
| Transaksi selesai | ✅ `POST /api/PushLog2` | `user_id` = petugas, `totalLitter` = total liter, `totalGalon`, `totalHarga`, `orderID`, `contractID`. |
| Antrean offline | 🟡 `POST /api/PushLogHistory` | Selalu kirim `paymentMethod`. 🔴 Tambah `client_txn_id` unik (dedup). |
| Nota | 🔴 receipt + audit | Lihat §4. |
| Heartbeat | 🔴 `POST /api/heartbeat` | Lihat §5. |

## 2. Fitur dashboard yang bergantung pada data mesin

| Halaman dashboard | Data dari mesin | Agar tetap benar, kiosk harus… |
|---|---|---|
| Dashboard / list-device | `log2.waktu`, `log2.totalLitter` | Kirim PushLog2 tiap transaksi. Status online pindah ke heartbeat (§5). |
| Detail device (analitik, tunai vs QRIS, per ukuran, operator) | `log2.*`, `log2.user_id → users.name` | Kirim `paymentMethod` benar, `totalLitter`/`totalGalon` sesuai `listvolume.litter`. |
| History (kolom "Operator") | `log2.user_id` | `user_id` = petugas login. |
| Service device | `log2.totalLitter` sejak service | Cukup kirim liter yang benar. 🔴 Alert batas di dashboard. |
| Transaksi (orders QRIS) | `orders` dari generate-qris | Kirim `user_id` petugas; batalkan order yang ditinggal. |
| Setting global | dibaca kiosk | Muat ulang konfigurasi saat login dan tiap 15 menit di idle. |
| Suspend | `allowDevice` | Cek ulang berkala lewat `/api/profile`. |
| InsafPrint | `log2` + `listvolume.keterangan` | Isi `log2.order_number`. |

## 3. Pembilasan

- Timer yang ada dipakai untuk bilas (dugaan kuat dari label "Timer Aktif – Siklus Operasional – Sesi 1/2"; **konfirmasi ke teknisi**):
  - `firtsTimeAktif` = durasi sesi 1 (detik)
  - `timeNonaktif` = jeda antar sesi
  - `secondTimeAktif` = durasi sesi 2
- 🔴 `GetLastValue` belum mengirim `timeNonaktif` (dicek: `AndroidController.php` hanya mengirim dua sesi).
- 🟡 `EditTimer` di dashboard hanya mengubah baris settings `all`. Pengaturan bilas per mesin belum bisa lewat dashboard.
- Aturan kiosk: bilas aktif bila `firtsTimeAktif > 0` (sesi 2 dilewati bila `secondTimeAktif = 0`). Disarankan menambah sakelar eksplisit `bilasAktif` di Setting Global agar mematikan bilas tidak harus dengan mengisi 0.

## 4. Cetak nota

- Pola InsafPrint:
  - Bluetooth **Classic SPP**, printer Iware IW-J200BT ("RPP02N").
  - 80 mm, area 72 mm, 203 dpi, **48 karakter per baris**, ESC/POS.
  - Sambung → cetak → putus setiap kali, karena printer hanya menerima satu koneksi.
- Isi: logo, slogan, alamat/WA, No (RCP), Tgl, Operator, item dua baris, TOTAL, **Bayar: QRIS/TUNAI**, terima kasih.
- Kiosk membuat nomor RCP **secara lokal** (bisa saat offline), misalnya `RCP-YYYYMMDD-<id_device>-NNNN`, dan mengantrekan audit `print`/`reprint`.
- 🔴 Backend app.insaf.id perlu tabel + endpoint receipt dan audit, memakai token Sanctum yang sama. Skema bisa meniru `insafprint_receipts`/`insafprint_audits` di `/opt/insafprint` agar nanti bisa disatukan.
- Tambahkan cek kertas habis (`DLE EOT`, `10 04 04`). Ini belum ada di InsafPrint.

## 5. Heartbeat & status online

- Sekarang dashboard menganggap mesin online bila ada transaksi < 12 jam. Mesin yang hidup tapi sepi tampil offline. `CekInternet` tidak mencatat apa pun.
- 🔴 `POST /api/heartbeat` tiap 60 detik: `id_device`, versi aplikasi, petugas login, status printer, jumlah antrean tertunda.
- 🔴 Simpan `device.last_seen` dan `device.app_version`; dashboard memakai `last_seen` untuk status online.

## 6. Offline

- Disimpan lokal: konfigurasi mesin, sesi petugas (token 30 hari), cache ListVolume/timer/iklan, antrean transaksi, antrean audit nota, penghitung RCP.
- Saat offline: QRIS disembunyikan, hanya tunai. Transaksi → antrean → `PushLogHistory` saat online.
- 🔴 Dedup lewat `client_txn_id`. Tanpa itu, kiriman ulang menggandakan transaksi.

## 7. Bug dashboard (dicatat, belum dikerjakan)

1. Service device: kolom Operator selalu kosong (`servicedevice.blade.php:265` membaca `nama_user`, seharusnya `user->name`).
2. `GetLastLog`: device yang belum pernah di-service selalu tampil DISCONNECTED (subquery `LastReset` NULL).
3. `AfterService` crash pada service pertama (`LastReset` null, `ViewController.php:1171`).
4. Batas liter tidak konsisten: dashboard memakai settings `all`, detail-device memakai per-device.
5. Halaman Transaksi melabeli `user_id` sebagai "Pelanggan", padahal isinya petugas.
6. Celah keamanan API pembayaran: lihat sesi perbaikan keamanan terpisah.

## 8. Keputusan yang masih terbuka

1. **Platform hardware.**
   - Printer Bluetooth Classic hanya didukung ESP32 klasik (WROOM/WROVER), bukan ESP32-S3/C3/P4. Padahal panel 7"/10" umumnya butuh S3/P4.
   - Pilihannya:
     - (a) tablet/SBC Android sebagai layar + ESP32 untuk aktuator
     - (b) ESP32-S3/P4 + LVGL dengan printer USB/serial
     - (c) ESP32-S3 untuk layar + ESP32 klasik kedua khusus printer
2. Format nomor RCP final dan apakah perlu disatukan dengan data InsafPrint yang sudah ada.
3. Konfirmasi arti `firtsTimeAktif`/`timeNonaktif`/`secondTimeAktif` = durasi bilas.
