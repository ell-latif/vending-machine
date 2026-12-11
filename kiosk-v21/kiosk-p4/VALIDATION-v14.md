# Validasi INSAF AIR Kiosk v14

## Berhasil
- Host test transaksi/journal: PASS.
- Host test multi-user, role, audit ring, checkpoint konfigurasi, dan restore: PASS.
- Host test laporan transaksi dan kesehatan penyimpanan: PASS.
- Kompilasi application services dengan g++ C++17, `-Wall -Wextra -Werror`: PASS melalui `tests/host/run.sh`.
- ZIP diperiksa dengan `unzip -t`: PASS.

## Belum dilakukan
- Compile Arduino/ESP32-P4: belum dilakukan.
- Validasi layout layar Laporan pada LCD 800x1280: belum dilakukan.
- Pengujian UART dengan ESP32-C3 dan perangkat fisik: belum dilakukan.
- Pengujian listrik padam saat penulisan NVS: belum dilakukan.

## Interpretasi laporan
- Omzet hanya menjumlah transaksi berstatus `DONE`.
- `PAID`, `DISPENSING`, dan `REFUND_REVIEW` dipisahkan sebagai transaksi yang memerlukan pemeriksaan; nominalnya bukan omzet final.
- Volume tercatat mencakup transaksi `DONE` dan transaksi yang memerlukan pemeriksaan.
- Laporan hanya memakai maksimal 20 transaksi terakhir. Angka tidak boleh dipakai sebagai laporan periode penuh atau rekonsiliasi pembayaran.
- Pemeriksaan kesehatan hanya mendeteksi record tidak terbaca; tidak melakukan repair otomatis.
