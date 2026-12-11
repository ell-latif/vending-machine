# PRD: Aplikasi Kiosk Vending Air Insaf

| | |
|---|---|
| Versi | 1.0 |
| Tanggal | 16 November 2026 |
| Pemilik produk | Insaf / Elmech Technology Indonesia |
| Dokumen terkait | [SRS.md](SRS.md) · [api/api-contract.md](api/api-contract.md) · [api/openapi.yaml](api/openapi.yaml) · [flowchart.html](flowchart.html) · [index.html](index.html) (mockup) · [design-system/design-system.md](design-system/design-system.md) · [kebutuhan-fitur.md](kebutuhan-fitur.md) |

## 1. Pendahuluan

Depo isi ulang air Insaf memakai mesin vending dengan layar sentuh. Sekarang mesin dikendalikan
aplikasi tablet Android (InsafV2_2.apk) yang berbicara ke backend **app.insaf.id**. Backend itu adalah
aplikasi Laravel yang juga menjadi dashboard pemilik, teknisi, dan admin.

Aplikasi kiosk baru menggantikan aplikasi tablet itu dengan tujuan:
- tampilan mengikuti design system app.insaf.id;
- alur pembeli yang sederhana untuk layar portrait 7" dan 10,1";
- bisa dikendalikan oleh perangkat berbasis ESP32 (Arduino IDE) sebagai pengendali pompa, katup, dan flow sensor.

Masalah yang diselesaikan:
1. Alur di tablet lama belum dioptimalkan untuk pembeli umum di depan mesin.
2. Belum ada pencatatan petugas jaga yang konsisten, belum ada nota tercetak dengan nomor resmi, dan belum ada audit cetak ulang.
3. Status online mesin di dashboard tidak akurat, karena dihitung dari transaksi terakhir dan bukan dari sinyal hidup mesin.
4. Mesin harus tetap bisa berjualan saat internet putus tanpa kehilangan atau menggandakan data.

## 2. Tujuan

- G1: Pembeli bisa menyelesaikan pembelian (pilih → bayar → bilas → isi) dengan **maksimal 4 sentuhan** di jalur QRIS.
- G2: Setiap transaksi tercatat di app.insaf.id atas nama **petugas yang login**, dengan metode bayar yang benar (QRIS/TUNAI).
- G3: Mesin **tetap bisa menjual tunai saat offline**, dan semua transaksi terkirim tanpa duplikasi setelah online kembali.
- G4: Bilas galon berjalan sebagai **SOP otomatis** sesuai pengaturan dari server.
- G5: Nota dapat dicetak ke printer thermal Bluetooth. Nomor RCP dan audit cetak/cetak ulang tersimpan di app.insaf.id.
- G6: Dashboard menampilkan status online mesin dari **heartbeat**, dan **alert** bila batas liter service tercapai.
- G7: Satu desain yang pas di layar portrait 7" (480×800) dan 10,1" (800×1280).

## 3. Pengguna

| Peran | Siapa | Kebutuhan utama |
|---|---|---|
| Pembeli | Masyarakat umum di depo | Cepat, jelas, tidak perlu membaca banyak |
| Petugas jaga | User role 4 (atau role 3) yang ditugaskan ke mesin | Login, konfirmasi tunai, cetak/cetak ulang nota, rekap shift |
| Teknisi | User role 2 | Login di semua mesin, perawatan (uji pompa/katup/bilas, kalibrasi) |
| Pemilik / admin | Role 3 / role 1 di dashboard | Data transaksi per petugas, status mesin, alert service |

## 4. User Stories

Penanda: **[Kiosk]** dikerjakan di aplikasi mesin, **[Backend]** dikerjakan di app.insaf.id (Laravel).
Kriteria "Verifikasi visual" berarti dicek di panel 7" dan 10,1" sungguhan atau emulator dengan resolusi yang sama, lalu dibandingkan dengan mockup.

### A. Persiapan dan sesi petugas

#### US-001 [Kiosk] Setup mesin oleh teknisi
**Deskripsi:** Sebagai teknisi, saya ingin mengisi identitas mesin dan jaringan sekali saja saat pemasangan, agar mesin tahu dirinya mesin yang mana.

**Kriteria penerimaan:**
- [ ] Bila `id_device` belum tersimpan, aplikasi membuka layar setup, bukan layar login.
- [ ] Layar setup meminta: `id_device`, SSID + password WiFi, URL server (default `https://app.insaf.id`), dan faktor kalibrasi flow sensor (pulsa/liter).
- [ ] Nilai tersimpan permanen dan tetap ada setelah mesin dimatikan.
- [ ] Layar setup hanya bisa dibuka lagi dari menu Perawatan oleh teknisi.

#### US-002 [Kiosk] Login petugas
**Deskripsi:** Sebagai petugas, saya ingin login di mesin yang saya jaga, agar transaksi tercatat atas nama saya.

**Kriteria penerimaan:**
- [ ] Layar login berisi email, password, dan chip nama petugas yang pernah login di mesin ini (maksimal 5).
- [ ] Menekan chip mengisi email otomatis.
- [ ] Login memanggil `POST /api/login`, lalu `GET /api/profile`.
- [ ] Login ditolak dengan pesan "Akun Anda tidak terdaftar di mesin ini" bila `allowDevice` tidak memuat `id_device` mesin. Bentuknya objek `{id_device:"All"}` untuk role 1/2 dan array untuk role 3/4; keduanya harus diterima.
- [ ] Bila mesin berstatus suspend, aplikasi menampilkan layar "Tidak tersedia".
- [ ] Password salah menampilkan pesan dari server, dan password tidak pernah disimpan di mesin.
- [ ] Verifikasi visual sesuai mockup layar 1.

#### US-003 [Kiosk] Sesi tersimpan dan login saat offline
**Deskripsi:** Sebagai petugas, saya ingin mesin tetap bisa dipakai setelah mati listrik atau saat internet putus, tanpa harus login ulang.

**Kriteria penerimaan:**
- [ ] Token dan profil petugas terakhir disimpan permanen.
- [ ] Saat menyala dengan token tersimpan yang umurnya < 30 hari, aplikasi langsung ke Idle tanpa layar login.
- [ ] Bila offline, aplikasi memakai profil dan konfigurasi dari cache.
- [ ] Bila server membalas 401 untuk token tersimpan, sesi dihapus dan layar login dibuka. Penjualan yang sedang berjalan diselesaikan dulu.

#### US-004 [Kiosk] Ganti petugas
**Deskripsi:** Sebagai petugas, saya ingin keluar dan menyerahkan mesin ke petugas shift berikutnya.

**Kriteria penerimaan:**
- [ ] "Ganti petugas" di menu petugas memanggil `POST /api/logout` (bila online), menghapus token, lalu membuka layar login.
- [ ] Transaksi di antrean lokal tidak hilang saat logout, dan tetap terkirim dengan `user_id` petugas sebelumnya.

### B. Konfigurasi dan iklan

#### US-005 [Kiosk] Sinkron konfigurasi
**Deskripsi:** Sebagai pemilik, saya ingin perubahan menu harga dan timer bilas di dashboard sampai ke mesin tanpa perlu menyentuh mesin.

**Kriteria penerimaan:**
- [ ] `GET /api/GetLastValue?id_device=` dipanggil saat login dan setiap 15 menit saat layar Idle.
- [ ] Hasilnya (ListVolume, firtsTimeAktif, timeNonaktif, secondTimeAktif, bilasAktif) disimpan ke cache.
- [ ] Perubahan menu baru berlaku di transaksi berikutnya, tidak mengubah transaksi yang sedang berjalan.
- [ ] `GET /api/profile` dipanggil setiap 15 menit untuk mendeteksi suspend.

#### US-006 [Kiosk] Idle: iklan layar penuh
**Deskripsi:** Sebagai pemilik, saya ingin layar mesin menampilkan iklan saat tidak dipakai, agar menarik pembeli.

**Kriteria penerimaan:**
- [ ] Iklan memenuhi seluruh layar (`cover`) dan berganti setiap ± 8 detik.
- [ ] Di bagian bawah ada ajakan "Sentuh layar untuk isi air" dan titik penanda urutan iklan.
- [ ] Di pojok kanan atas ada titik status kecil: hijau = online, kuning = offline.
- [ ] Sentuhan di mana saja membuka layar Pilih jumlah.
- [ ] Menekan pojok kiri atas selama 3 detik membuka Menu petugas.
- [ ] Bila belum ada iklan tersimpan, tampil layar merek default (logo + ajakan).
- [ ] Mesin kembali ke Idle setelah 30 detik tanpa sentuhan, kecuali saat bayar, bilas, atau isi.
- [ ] Verifikasi visual sesuai mockup layar 2.

#### US-007 [Kiosk] Unduh dan perbarui iklan harian
**Deskripsi:** Sebagai pemilik, saya ingin iklan yang saya unggah di dashboard tampil di semua mesin tanpa membebani internet depo.

**Kriteria penerimaan:**
- [ ] `GET /api/GetIklan` dipanggil saat login dan sekali sehari (default 02:00).
- [ ] Hanya file yang belum ada di mesin yang diunduh, dan disimpan ke folder sementara.
- [ ] Daftar putar diganti dan file lama dihapus **hanya** bila semua unduhan berhasil.
- [ ] Bila offline atau unduhan gagal, mesin tetap memutar iklan lama dan mencoba lagi setiap 1 jam.
- [ ] Format item respons yang ganjil (`"iklan\/x.jpg"`) diurai dengan benar.

### C. Transaksi pembeli

#### US-008 [Kiosk] Pilih jumlah
**Deskripsi:** Sebagai pembeli, saya ingin memilih berapa liter yang mau saya isi dengan satu sentuhan.

**Kriteria penerimaan:**
- [ ] Kartu paket dibuat dari ListVolume (liter, harga, keterangan), diurutkan menurut liter.
- [ ] Paket dengan liter terbesar ditampilkan sebagai kartu lebar.
- [ ] Menyentuh kartu langsung menuju pembayaran, tanpa tombol "Lanjut".
- [ ] Tombol Kembali dan 30 detik tanpa sentuhan → Idle.
- [ ] Verifikasi visual sesuai mockup layar 3.

#### US-009 [Kiosk] Bayar QRIS
**Deskripsi:** Sebagai pembeli, saya ingin membayar dengan QRIS dari aplikasi apa saja.

**Kriteria penerimaan:**
- [ ] Saat online, aplikasi memanggil `GET /api/generate-qris` dan menampilkan QR dari `qr_content`, beserta total dan hitung mundur dari `expiredAt` (7 menit).
- [ ] Status diperiksa lewat `GET /api/CekPymentLokal` setiap 3 detik.
- [ ] Saat status `success`, aplikasi langsung lanjut tanpa sentuhan pembeli.
- [ ] Bila generate-qris gagal, aplikasi beralih ke layar bayar offline (tunai).
- [ ] Verifikasi visual sesuai mockup layar 4.

#### US-010 [Kiosk] Batal atau QR kedaluwarsa
**Deskripsi:** Sebagai pemilik, saya tidak ingin ada order QR yang menggantung berstatus pending.

**Kriteria penerimaan:**
- [ ] Tombol Batal dan habisnya waktu memanggil endpoint batalkan order (US-B03), lalu kembali ke Pilih jumlah.
- [ ] Bila server menjawab bahwa order sudah lunas (409), transaksi diperlakukan sebagai lunas QRIS dan **tidak** dibatalkan.
- [ ] Bila offline saat membatalkan, permintaan batal disimpan di antrean dan dikirim nanti.

#### US-011 [Kiosk] Konfirmasi tunai oleh petugas
**Deskripsi:** Sebagai petugas, saya ingin mengganti pembayaran QRIS menjadi tunai bila pembeli membayar dengan uang.

**Kriteria penerimaan:**
- [ ] Di layar QRIS ada tombol bergaris putus "Bayar tunai ke petugas".
- [ ] Tombol itu membuka popup "Uang Rp X sudah diterima?" dengan pilihan **Tidak** dan **Ya, sudah**.
- [ ] Tidak → kembali ke layar QRIS, dan polling tetap berjalan.
- [ ] Ya → order QR dibatalkan dengan alasan `switch_cash`, lalu transaksi dicatat `paymentMethod=OFFLINE` atas nama petugas login.
- [ ] Tanpa PIN (keputusan pemilik, v1).
- [ ] Verifikasi visual sesuai mockup layar 5.

#### US-012 [Kiosk] Bayar saat offline
**Deskripsi:** Sebagai pemilik, saya ingin mesin tetap berjualan saat internet putus.

**Kriteria penerimaan:**
- [ ] Saat offline, layar bayar menampilkan banner "QRIS sedang tidak tersedia" dan tombol "Tunai diterima".
- [ ] Tombol itu membuka popup konfirmasi yang sama seperti US-011.
- [ ] Transaksi masuk antrean lokal dengan `paymentMethod=OFFLINE` dan `client_txn_id` unik.
- [ ] Verifikasi visual sesuai mockup layar 6.

#### US-013 [Kiosk] Bilas otomatis (SOP)
**Deskripsi:** Sebagai pemilik, saya ingin setiap galon dibilas sebelum diisi demi kebersihan, tanpa bergantung pada pilihan pembeli.

**Kriteria penerimaan:**
- [ ] Setelah lunas, bila `bilasAktif = true` dan `firtsTimeAktif > 0`, layar "Balik galon, mulut di bawah" tampil. Pembeli tidak ditanya.
- [ ] Bila bilas tidak aktif, aplikasi langsung ke layar "Tegakkan galon".
- [ ] "Mulai bilas" menjalankan:
  - sesi 1 selama `firtsTimeAktif` detik
  - jeda `timeNonaktif` detik
  - sesi 2 selama `secondTimeAktif` detik (dilewati bila 0)
- [ ] Hitung mundur per sesi ditampilkan, dan tombol Jeda menutup katup serta menyimpan sisa waktu.
- [ ] Bilas tidak dicatat di nota maupun log2.
- [ ] Verifikasi visual sesuai mockup layar 7–8.

#### US-014 [Kiosk] Pengisian dengan flow sensor
**Deskripsi:** Sebagai pembeli, saya ingin galon terisi sesuai liter yang saya bayar.

**Kriteria penerimaan:**
- [ ] "Mulai isi" mereset hitungan flow sensor dan membuka katup isi + pompa.
- [ ] Liter terisi tampil real-time (desimal satu angka), dengan sisa liter dan perkiraan waktu.
- [ ] Katup dan pompa menutup saat liter terukur ≥ liter paket.
- [ ] Jeda: katup menutup, lalu muncul pilihan Lanjut (hitungan tidak di-reset) / Selesai.
- [ ] Bila tidak ada aliran selama 10 detik, katup menutup, pesan "Air tidak mengalir, panggil petugas" tampil, dan transaksi dicatat dengan liter aktual.
- [ ] Verifikasi visual sesuai mockup layar 9–10.

#### US-015 [Kiosk] Simpan dan kirim transaksi
**Deskripsi:** Sebagai pemilik, saya ingin setiap transaksi masuk ke app.insaf.id tepat satu kali.

**Kriteria penerimaan:**
- [ ] Setelah pengisian berhenti, transaksi **selalu** ditulis dulu ke antrean lokal, lalu dikirim.
- [ ] Field yang ditulis: `client_txn_id`, `id_device`, `user_id`, `totalLitter`, `totalGalon`, `totalHarga`, `paymentMethod`, `orderID`, `contractID`, `waktu`.
- [ ] Saat online, `POST /api/PushLog2` dikirim langsung. Bila gagal atau offline, transaksi dikirim oleh proses latar lewat `POST /api/PushLogHistory`.
- [ ] Item dihapus dari antrean hanya setelah server menjawab sukses atau `duplicate`.
- [ ] `totalLitter` berisi total liter aktual, bukan liter per galon.

#### US-016 [Kiosk] Layar selesai
**Deskripsi:** Sebagai pembeli, saya ingin tahu pengisian sudah selesai dan bisa mengambil galon.

**Kriteria penerimaan:**
- [ ] Layar menampilkan centang, liter terisi, dan pratinjau nota.
- [ ] Tombol "Cetak nota" hanya tampil bila printer dikonfigurasi. Tombol "Selesai" selalu ada.
- [ ] Mesin kembali ke Idle setelah 15 detik atau saat "Selesai" ditekan.
- [ ] Verifikasi visual sesuai mockup layar 11.

### D. Nota

#### US-017 [Kiosk] Cetak nota Bluetooth
**Deskripsi:** Sebagai pembeli, saya ingin nota bila saya membutuhkannya.

**Kriteria penerimaan:**
- [ ] Nota dicetak ke printer thermal Bluetooth Classic SPP (80 mm, 48 kolom) dengan ESC/POS, memakai urutan sambung → cetak → potong → putus.
- [ ] Isi dan tata letak nota mengikuti SRS §8: logo, slogan, alamat/WA, No RCP, Tgl, Operator, item, TOTAL, Bayar QRIS/TUNAI, terima kasih.
- [ ] Nomor RCP dibuat di mesin (`RCP-YYYYMMDD-<id_device>-NNNN`, urut harian) dan tetap jalan saat offline.
- [ ] Status kertas dicek sebelum mencetak. Kertas habis atau printer mati → pesan jelas, dan transaksi tetap tersimpan.
- [ ] Data receipt dikirim ke `POST /api/kiosk/receipts` dan setiap cetak dicatat ke `POST /api/kiosk/receipt-prints` (`action=print`), lewat antrean lokal.
- [ ] Tidak ada login kedua: token petugas yang sama dipakai.

#### US-018 [Kiosk] Cetak ulang nota
**Deskripsi:** Sebagai petugas, saya ingin mencetak ulang nota yang hilang atau gagal tercetak.

**Kriteria penerimaan:**
- [ ] Menu petugas menampilkan nota hari ini (maksimal 50 terakhir), dan cetak ulang memakai nomor RCP yang sama.
- [ ] Setiap cetak ulang dicatat `action=reprint` dengan `user_id` petugas.

### E. Menu petugas dan teknisi

#### US-019 [Kiosk] Rekap shift
**Deskripsi:** Sebagai petugas, saya ingin tahu total uang yang harus saya setor.

**Kriteria penerimaan:**
- [ ] Rekap sejak login berisi jumlah transaksi, total liter, total QRIS, dan total tunai. Datanya dihitung dari transaksi lokal petugas tersebut.
- [ ] Rekap bisa dicetak ke printer.

#### US-020 [Kiosk] Status printer dan antrean
**Deskripsi:** Sebagai petugas, saya ingin tahu apakah printer siap dan apakah semua transaksi sudah terkirim.

**Kriteria penerimaan:**
- [ ] Menu menampilkan nama printer terpasang, status terakhir, dan tombol cetak tes.
- [ ] Jumlah transaksi/audit yang belum terkirim tampil, beserta tombol "Kirim sekarang".

#### US-021 [Kiosk] Perawatan (teknisi)
**Deskripsi:** Sebagai teknisi, saya ingin menguji perangkat keras tanpa membuat transaksi.

**Kriteria penerimaan:**
- [ ] Menu Perawatan hanya tampil untuk role 1 dan 2.
- [ ] Isinya:
  - uji katup isi, katup bilas, dan pompa (maksimal 10 detik per uji)
  - kalibrasi flow sensor (isi wadah ukur 1 L, lalu simpan pulsa/liter)
  - buka layar setup
- [ ] Selama Perawatan, layar pelanggan menampilkan "Tidak tersedia".

### F. Keandalan

#### US-022 [Kiosk] Heartbeat
**Deskripsi:** Sebagai pemilik, saya ingin melihat mesin mana yang menyala dan sehat di dashboard.

**Kriteria penerimaan:**
- [ ] `POST /api/kiosk/heartbeat` dikirim setiap 60 detik saat online.
- [ ] Isinya: versi aplikasi, petugas, status printer, dan jumlah antrean.
- [ ] Kegagalan heartbeat tidak mengganggu layar pelanggan.

#### US-023 [Kiosk] Layar "Tidak tersedia"
**Deskripsi:** Sebagai pembeli, saya ingin tahu kalau mesin sedang tidak bisa dipakai, sebelum saya membayar.

**Kriteria penerimaan:**
- [ ] Layar ini tampil saat mesin suspend, saat error perangkat keras (sensor/pompa/katup), atau saat mode Perawatan.
- [ ] Offline dan batas liter service **tidak** memicu layar ini.
- [ ] Isinya alasan dalam satu kalimat, kontak pengelola, dan ID mesin.
- [ ] Verifikasi visual sesuai mockup layar 13.

#### US-024 [Kiosk] Keselamatan perangkat keras
**Deskripsi:** Sebagai pemilik, saya tidak ingin air terus mengalir karena aplikasi macet.

**Kriteria penerimaan:**
- [ ] Semua katup dan pompa tertutup saat boot, saat error, dan saat reset watchdog.
- [ ] Watchdog perangkat keras aktif. Bila loop utama tidak memberi sinyal selama 5 detik, mesin di-reset dan katup tertutup.
- [ ] Batas keras pengisian = liter paket + 10%. Melewati batas ini menutup katup apa pun yang terbaca dari sensor.
- [ ] Batas keras bilas = durasi sesi + 5 detik.

### G. Perubahan backend app.insaf.id

#### US-B01 [Backend] Pengaturan bilas
**Kriteria penerimaan:**
- [ ] Setting Global punya sakelar **Bilas aktif** dan isian jeda antar sesi.
- [ ] `GET /api/GetLastValue` menambah `bilasAktif` (boolean) dan `timeNonaktif` (detik).
- [ ] Respons lama tetap kompatibel (field baru hanya ditambahkan).

#### US-B02 [Backend] Anti duplikat transaksi
**Kriteria penerimaan:**
- [ ] Kolom `log2.client_txn_id` (unik, nullable untuk data lama).
- [ ] `PushLog2` dan `PushLogHistory` menerima `client_txn_id`. Duplikat → 200 `{status:"duplicate"}` tanpa insert.
- [ ] `PushLogHistory` mewajibkan `paymentMethod`.

#### US-B03 [Backend] Batalkan order QR
**Kriteria penerimaan:**
- [ ] `POST /api/kiosk/orders/{order_number}/cancel` mengubah status `pending` → `cancelled`.
- [ ] Order yang sudah `success` → 409, order tidak ditemukan atau bukan milik device → 404.
- [ ] Halaman Transaksi dashboard menampilkan status `cancelled`.

#### US-B04 [Backend] Heartbeat dan status online
**Kriteria penerimaan:**
- [ ] `POST /api/kiosk/heartbeat` menyimpan `device.last_seen` dan `device.app_version`.
- [ ] Dashboard dan list-device memakai `last_seen` < 3 menit sebagai "Online", menggantikan logika transaksi < 12 jam.
- [ ] Versi aplikasi per mesin tampil di list-device.

#### US-B05 [Backend] Receipt dan audit cetak
**Kriteria penerimaan:**
- [ ] Tabel `kiosk_receipts` dan `kiosk_receipt_prints` (lihat SRS §7).
- [ ] Endpoint batch idempoten: `POST /api/kiosk/receipts` dan `POST /api/kiosk/receipt-prints`.
- [ ] Dashboard (history/detail-device) menampilkan nomor RCP dan jumlah cetak/cetak ulang per transaksi.

#### US-B06 [Backend] Alert batas liter service
**Kriteria penerimaan:**
- [ ] Dashboard menampilkan alert (badge merah + daftar mesin) bila liter sejak service ≥ 90% `litterSetpoint`, dan alert kritis bila ≥ 100%.
- [ ] Kiosk tidak memblokir penjualan karena batas ini.

#### US-B07 [Backend] Harga dihitung server
**Kriteria penerimaan:**
- [ ] `generate-qris` menerima `id_volume` + `qty` dan menghitung `totalPrice` dari `listvolume`.
- [ ] `totalPrice` dari klien yang tidak cocok ditolak dengan 422.

#### US-B08 [Backend] Keamanan API
**Kriteria penerimaan:**
- [ ] Fallback QR statis (milik merchant lain) di `generateQris` dihapus; tanpa `qrContent` dari Winpay → error, tanpa order.
- [ ] Callback sukses untuk order `cancelled` dicatat `paid_after_cancel` dan muncul di dashboard untuk refund.
- [ ] `order_number` unik antarmesin (mengandung `id_device`).
- [ ] Route publik `GET /api/tes-callback` dihapus.
- [ ] Semua endpoint yang dipakai kiosk memeriksa bahwa `id_device` termasuk device user token (`user_devices`, atau role 1/2).
- [ ] `callbackSubmerchant` memverifikasi signature.

## 5. Functional Requirements

Daftar rinci ada di SRS. Ringkasan wajib:

- FR-1: Aplikasi hanya dapat dipakai pembeli bila ada petugas yang login dan mesin tidak suspend.
- FR-2: Login hanya untuk user yang `allowDevice`-nya memuat `id_device` mesin, atau `"All"` (role 1/2).
- FR-3: Semua transaksi tercatat dengan `user_id` petugas yang login saat transaksi dimulai.
- FR-4: Jalur pembayaran: QRIS (online) dan TUNAI (konfirmasi petugas). Saat offline hanya TUNAI.
- FR-5: Bilas berjalan otomatis setelah lunas bila aktif di setting, tidak bisa dilewati pembeli, dan tidak dicatat.
- FR-6: Pengisian berhenti berdasarkan flow sensor, dengan batas keras liter paket + 10%.
- FR-7: Transaksi ditulis ke penyimpanan lokal sebelum dikirim, dan dikirim tepat satu kali berkat `client_txn_id`.
- FR-8: Iklan Idle layar penuh dari server, disimpan lokal, diperiksa setiap hari.
- FR-9: Nota 80 mm / 48 kolom lewat Bluetooth Classic SPP. Nomor RCP lokal, audit dikirim ke server.
- FR-10: Heartbeat setiap 60 detik. Konfigurasi dan suspend diperiksa setiap 15 menit.
- FR-11: Aplikasi tetap berfungsi penuh untuk penjualan tunai tanpa internet, dan menyinkronkan otomatis.
- FR-12: Menu petugas hanya lewat tekan lama pojok kiri atas 3 detik di layar Idle. Perawatan hanya untuk role 1/2.

## 6. Di luar cakupan (Non-Goals)

- Undian / kupon (`CekNumberUndian`, `InsertLogUndian`) dinonaktifkan di v1.
- PIN atau otorisasi tambahan untuk konfirmasi tunai.
- QRIS saat offline (secara teknis tidak mungkin).
- Iklan video. v1 hanya gambar.
- Mengubah pengaturan (menu harga, timer) dari mesin. Semua pengaturan dilakukan di dashboard.
- Perbaikan bug dashboard yang tidak terkait kiosk (dicatat di kebutuhan-fitur.md §7).
- Multi-bahasa. v1 hanya Bahasa Indonesia.
- Pembayaran selain QRIS dan tunai (kartu, e-money NFC).
- Pengembalian dana (refund) otomatis bila pengisian gagal. Ditangani manual oleh petugas.

## 7. Pertimbangan desain

- Mockup: [index.html](index.html), 13 layar, masing-masing di 7" dan 10,1".
- Design system: [design-system/design-system.md](design-system/design-system.md), token di `design-system/tokens.*`, ikon di `assets/icons/`.
- Prinsip: satu layar satu keputusan, angka paling besar, target sentuh ≥ 10 mm, warna punya arti tetap, ramah LVGL (tanpa blur dan bayangan berlapis).

## 8. Pertimbangan teknis

- **Platform belum final.** Printer Bluetooth Classic hanya didukung ESP32 klasik, sedangkan panel 7"/10" umumnya butuh ESP32-S3/P4. Opsi yang ada dibahas di SRS §2.3.
- Backend adalah Laravel 12 + Sanctum di app.insaf.id. Token berlaku 30 hari dan diperpanjang otomatis.
- Pembayaran QRIS lewat Winpay. Kiosk tidak pernah memanggil Winpay langsung.
- Nama field API mengikuti kode yang ada, **termasuk salah eja**: `firtsTimeAktif`, `CekPymentLokal`, `motodePembayaran`. Jangan "dibetulkan" di sisi klien.
- Perubahan backend (US-B01 s.d. B08) harus selesai sebelum uji lapangan kiosk.

## 9. Ukuran keberhasilan

| Metrik | Target |
|---|---|
| Waktu dari sentuh Idle sampai QR tampil | ≤ 5 detik (online) |
| Jumlah sentuhan pembeli jalur QRIS (tanpa bilas) | ≤ 3 (sentuh idle, pilih paket, mulai isi) |
| Transaksi ganda di log2 akibat sinkron ulang | 0 |
| Transaksi hilang saat offline ≤ 72 jam | 0 |
| Order QR berstatus pending > 10 menit | 0 per hari per mesin |
| Akurasi status online dashboard | Mesin mati tampil offline ≤ 3 menit |
| Selisih liter terukur vs wadah ukur | ≤ 2% setelah kalibrasi |
| Nota gagal cetak tanpa pesan ke pengguna | 0 |

## 10. Pertanyaan terbuka

1. **Platform perangkat keras**: (a) tablet Android + ESP32 aktuator, (b) ESP32-S3/P4 + LVGL dengan printer USB/serial, atau (c) ESP32-S3 + ESP32 klasik untuk printer.
2. Konfirmasi teknisi bahwa `firtsTimeAktif`/`timeNonaktif`/`secondTimeAktif` memang timer bilas.
3. Format final nomor RCP, dan apakah data InsafPrint (`insafprint_receipts`) perlu digabung ke tabel baru.
4. Kebijakan bila pengisian gagal di tengah (air tidak mengalir): refund manual, isi ulang gratis, atau kredit?
5. Kontak pengelola di layar "Tidak tersedia": dari data device/pemilik di server, atau diisi saat setup?
