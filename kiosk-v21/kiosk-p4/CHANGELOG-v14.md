# INSAF AIR Kiosk v14

## Laporan transaksi lokal
- Menambahkan `ins_tx_report_read()` untuk agregasi transaksi dari journal lokal.
- Metrik: jumlah record, DONE, FAILED, transaksi yang perlu pemeriksaan (PAID/DISPENSING/REFUND_REVIEW), PENDING, omzet transaksi DONE, nominal yang perlu pemeriksaan, dan volume tercatat.
- Laporan hanya mencakup maksimal 20 transaksi terakhir yang tersimpan di ring journal. Bukan laporan periode akuntansi dan bukan rekonsiliasi pembayaran provider.
- Omzet hanya menghitung transaksi `DONE`; transaksi `PAID`, `DISPENSING`, dan `REFUND_REVIEW` dipisahkan sebagai nominal yang perlu pemeriksaan.
- Menambahkan layar Laporan Transaksi yang dapat dibuka dari menu petugas.

## Pemeriksaan kesehatan penyimpanan
- Menambahkan `ins_storage_health_read()` untuk menghitung record transaksi dan audit yang valid/tidak terbaca.
- Diagnostik sistem kini menampilkan integritas audit trail selain journal transaksi.
- Tidak menghapus atau memperbaiki record yang rusak secara otomatis.

## Batasan
- Tidak ada tanggal kalender/periode karena RTC/NTP belum tersedia; laporan berbasis jendela record lokal.
- Kapasitas transaksi tetap 20 record dan audit tetap 16 event.
- Tidak ada perubahan pin, driver LCD/touch, UART, kontrak C3, atau kebijakan QRIS.
- Compile target ESP32-P4 dan uji fisik belum dilakukan.
