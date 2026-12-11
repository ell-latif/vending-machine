# INSAF AIR Kiosk v13

## Fitur baru
- Audit trail lokal berbentuk ring buffer 16 event dengan CRC32: login/logout, pembuatan/nonaktif akun, perubahan PIN, penyimpanan pengaturan, checkpoint/restore, dan perubahan state transaksi.
- Timestamp audit menggunakan `millis()` (uptime), bukan waktu kalender. Data audit lama bertahan di NVS saat reboot, tetapi uptime kembali mulai dari nol pada boot baru.
- Checkpoint konfigurasi lokal: Administrator dapat menyimpan dan memulihkan nama depo, harga/volume paket, durasi bilas, dan nilai kecerahan.
- Pemulihan memvalidasi magic, versi, dan CRC32 sebelum menerapkan konfigurasi. Tidak mengubah akun, PIN, maupun transaksi.
- Halaman diagnostik: status UART/C3, state controller, firmware, kesehatan journal transaksi, heap bebas, dan uptime.
- Pusat perawatan menampilkan telemetri C3 yang memang tersedia dan dapat meminta status terbaru.

## Batasan yang disengaja
- Checkpoint adalah salinan internal NVS perangkat yang sama, bukan ekspor ke USB/PC/SD/cloud. Tidak melindungi dari kerusakan total perangkat.
- Audit trail hanya menyimpan 16 event terakhir; detail transaksi tidak memuat data pembayaran sensitif.
- Tidak ada RTC/NTP; waktu audit berupa uptime sejak boot.
- Protokol C3 saat ini belum menyampaikan status terpisah pompa, valve, sensor flow, level air, atau sensor lain. UI tidak mengarang nilai dan tidak menyediakan tombol uji aktuator.
- LCD/touchscreen belum memiliki self-test elektrik; halaman diagnostik hanya menandai firmware berjalan.
- QRIS tetap nonaktif.
