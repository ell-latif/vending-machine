# Changelog v6

- Menambahkan layar pengaturan harga dan volume paket yang tersimpan di NVS.
- Menambahkan layar riwayat transaksi lokal dan dashboard dari data journal.
- Menambahkan upsert transaksi agar satu order memiliki satu record aktif pada ring buffer.
- Menyimpan volume berkala per kenaikan sekitar 1 liter untuk mengurangi flash wear.
- Konfirmasi tunai memerlukan autentikasi PIN lokal.
- Menolak dispense tanpa flag pembayaran terverifikasi atau koneksi C3.
- Menandai penghentian parsial/kegagalan pasca pembayaran sebagai refund review.
- Menonaktifkan QRIS demo/dummy secara default dan menghapus simulasi lunas lewat sentuhan QR.
- Customer kiosk memulai di layar idle; daftar login demo tidak lagi menjadi jalur awal.

Belum termasuk: backend/provider QRIS, Wi-Fi C6, firmware C3, RTC/NTP, printer, backup/export, multi-user, dan validasi fisik.
