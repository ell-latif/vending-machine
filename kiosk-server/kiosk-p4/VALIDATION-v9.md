# Validasi Insaf Air Modular v9

## Lulus pada lingkungan host

- `src/app/insaf_services.cpp` dikompilasi dengan C++17, `-Wall -Wextra -Werror`, memakai stub Arduino/Preferences/mbedTLS.
- Uji service: pending → paid → dispensing → done berhasil.
- Penurunan state done → dispensing ditolak.
- Penurunan delivered_ml ditolak.
- Pembacaan kembali transaksi dan pemeriksaan journal health berhasil.
- Pemeriksaan statis memastikan tombol stop manual produksi masuk `refund_review`, bukan mengklaim `done`.
- Pemeriksaan statis memastikan CRC32, versi record, migrasi, dan health check terpasang.

Jalankan ulang uji host dari folder proyek:

```bash
./tests/host/run.sh
```

Stub hanya untuk pengujian logika service. Stub tidak mensimulasikan karakteristik flash/NVS, timing UART, LVGL, driver display, maupun hardware.

## Belum diverifikasi

- Kompilasi Arduino-ESP32 core untuk ESP32-P4 target JC8012P4A1.
- Integrasi firmware ESP32-C3 dan uji komunikasi UART fisik.
- Uji LCD/touch, pompa, valve, flowmeter, emergency stop, debit, kebocoran, dan keselamatan listrik.
- Migrasi journal v1 ke v2 pada perangkat dengan data NVS nyata.
- Uji pemutusan daya ketika proses tulis NVS berlangsung.
- Backend/provider QRIS, Wi-Fi C6, NTP/RTC, backup/restore operasional, printer, dan multi-user.

## Catatan produksi

QRIS tetap nonaktif (`INSAF_QRIS_PROVIDER_ENABLED=0`). Jangan mengoperasikan pompa dengan air sampai firmware C3 dan interlock hardware diuji. Journal lokal bukan pengganti sistem pembukuan/backup server.
