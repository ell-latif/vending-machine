# Insaf Air v7

## Perubahan

1. **Session timeout pengelola**
   - Sesi PIN otomatis berakhir setelah 10 menit tanpa aktivitas sentuh.
   - Aktivitas layar memperbarui waktu aktivitas saat sesi masih terbuka.
   - Logout manual juga menghapus penanda aktivitas sesi.

2. **Pemulihan transaksi saat boot**
   - Transaksi `pending` yang tertinggal ditutup sebagai `failed`.
   - Transaksi `paid` atau `dispensing` yang tertinggal dipindahkan ke `refund_review`.
   - Firmware tidak pernah mengirim ulang perintah pengisian dari journal ketika boot.
   - Pemulihan dipanggil setelah NVS berhasil dibuka dan sebelum UI pelanggan aktif.

3. **Validasi perintah dispense**
   - Volume dibatasi 1–100.000 ml.
   - Order ID hanya menerima karakter alfanumerik, tanda hubung, dan underscore.
   - Panjang Order ID dibatasi agar tidak dapat menyisipkan JSON atau memotong buffer.

## Batasan

- Timeout sesi berbasis aktivitas sentuh lokal; tidak menggantikan manajemen role multi-user.
- Status `refund_review` memerlukan pemeriksaan operator/backend; tidak otomatis memutuskan pengembalian dana.
- Pemulihan journal belum menjamin atomicity saat daya terputus di tengah operasi NVS.
- QRIS tetap dinonaktifkan sampai provider/backend nyata terintegrasi.
- Firmware ESP32-C3 dan interlock fisik masih harus diverifikasi dengan source C3 dan perangkat.
