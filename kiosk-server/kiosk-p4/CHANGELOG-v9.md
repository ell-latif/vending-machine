# Insaf Air Modular v9

- Menambahkan format journal transaksi v2 dengan magic, versi, ukuran payload, dan CRC32.
- Menambahkan migrasi otomatis record journal v1 (raw struct) ke v2 saat record dibaca.
- Menolak record transaksi dengan CRC, versi, ukuran, atau payload yang tidak valid.
- Menambahkan pemeriksaan kesehatan journal dan ringkasan valid/rusak saat boot.
- Menegakkan transisi status satu arah dan melarang penurunan volume atau perubahan metadata order.
- Tombol stop manual saat pengisian produksi selalu mengarahkan transaksi ke `refund_review`; UI tidak boleh mengklaim `done` tanpa konfirmasi state `done` C3.
- Menambahkan dokumentasi state machine transaksi.

## Batas yang tetap berlaku

- QRIS tetap nonaktif (`INSAF_QRIS_PROVIDER_ENABLED=0`); backend/provider belum disediakan.
- Wi-Fi C6, NTP/RTC, backup/restore operasional, printer, multi-user, dan integrasi source C3 belum diselesaikan pada build ini.
- Belum ada kompilasi board ESP32-P4 atau uji perangkat fisik.
