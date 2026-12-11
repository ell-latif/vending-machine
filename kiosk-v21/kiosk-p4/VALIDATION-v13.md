# Validasi INSAF AIR Kiosk v13

## Berhasil
- Host test transaksi/journal: PASS.
- Host test multi-user, role, audit ring, checkpoint konfigurasi, dan restore: PASS.
- Kompilasi application services menggunakan g++ C++17 dengan `-Wall -Wextra -Werror`: PASS melalui `tests/host/run.sh`.
- Pemeriksaan struktur ZIP: dilakukan setelah paket dibuat.

## Belum dilakukan
- Arduino/ESP32-P4 target compile: belum dilakukan (Arduino CLI/PlatformIO tidak tersedia pada lingkungan build ini).
- Validasi API LVGL pada target dan ukuran layout di LCD 800x1280: belum dilakukan.
- Uji fisik UART dengan ESP32-C3, pompa, valve, sensor flow, LCD, dan touchscreen: belum dilakukan.
- Uji pemadaman daya saat tulis NVS/checkpoint: belum dilakukan.

## Catatan keselamatan
- Restore hanya mengembalikan konfigurasi paket/depo. Tidak mengubah journal transaksi, akun, atau PIN.
- Checkpoint berada di NVS lokal perangkat yang sama; lakukan backup eksternal sebelum deployment produksi.
- Tidak menjalankan aktuator dari halaman perawatan karena telemetri dan endpoint diagnostik aktuator C3 belum tersedia/terverifikasi.
- QRIS tetap dinonaktifkan sampai provider/backend produksi tervalidasi.
