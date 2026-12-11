# Insaf Air application services — v6

## Auth
- PIN lokal 6–8 digit, salt acak 128-bit, hash SHA-256, lockout lima kali salah selama 30 detik.
- Sesi berada di RAM dan diakhiri saat tombol keluar panel digunakan.
- PIN masih single-admin; belum ada multi-user, role, reset terotorisasi, atau auto-timeout.

## Settings
- `ins_settings_load/save` mengelola nama depo, 3 harga, 3 volume, durasi bilas, dan brightness.
- UI saat ini menghubungkan harga dan volume paket ke layar pilihan pelanggan. Field nama depo, bilas, dan brightness masih menunggu halaman konfigurasi lanjutan.
- Batas validasi harga Rp500–Rp1.000.000; volume 1.000–100.000 ml.

## Transaction journal
- NVS ring buffer maksimal 20 order. `ins_tx_upsert` memperbarui order berdasarkan `order_id`.
- Status: pending, paid, dispensing, done, failed, refund review.
- Volume disimpan tiap kira-kira 1.000 ml atau ketika status berubah untuk membatasi flash wear.
- v9 menambahkan envelope record versi 2 dengan CRC32. Record v1 (raw struct) dimigrasikan saat dibaca pertama kali; record dengan ukuran, versi, CRC, atau payload tidak valid ditandai tidak terbaca.
- Transisi status bersifat maju: `pending → paid/failed → dispensing → done/refund_review` sesuai jalur yang diizinkan. Status terminal tidak dapat diturunkan kembali; nilai volume tidak boleh berkurang dan metadata order tidak boleh berubah.
- `ins_tx_journal_health()` memeriksa semua record aktif; hasilnya dicetak saat boot. Jika ada record rusak, jangan menganggap histori lengkap.
- `epoch` belum diisi karena belum ada RTC/NTP. Backup/restore terpisah dan ekspor ledger belum dibuat; journal lokal bukan ledger keuangan legal.

## Payment safety
- `INSAF_QRIS_PROVIDER_ENABLED` default 0. Tidak ada QR dummy dan tidak ada event sentuh yang dapat mengesahkan pembayaran.
- Pembayaran tunai harus dikonfirmasi melalui sesi PIN petugas.
- Flag `payment_verified` hanya diset oleh jalur tunai terautentikasi saat ini. Adapter QRIS belum dibuat.
- Jangan mengaktifkan QRIS sampai provider/backend, signature verification, TLS, idempotency, expiry, dan komunikasi terautentikasi ke perangkat selesai.

## Machine safety
- P4 memeriksa koneksi C3 sebelum memulai dispense.
- Source C3 tidak disertakan dalam ZIP basis, sehingga interlock hardware, flow sensor, timeout, emergency stop, dan proteksi pompa kering belum dapat divalidasi.
- Jangan menganggap status UI menggantikan proteksi firmware C3 atau hardware.

## Transaction integrity — v9
- Manual stop selama pengisian produksi selalu menghasilkan `refund_review`; tombol stop bukan bukti mesin telah mengirim state `done`. Hanya jalur C3 `done` dengan volume target yang dapat menandai `done`.
- Journal v2 memakai CRC32 per record dan migrasi baca v1. Record corrupt tidak dibaca sebagai transaksi valid.
- Transisi status dan monotonic volume divalidasi pada service, bukan hanya mengandalkan UI.
- Validasi host dilakukan dengan stub Preferences/Arduino; ini menguji logika service, bukan flash NVS fisik atau target ESP32-P4.
