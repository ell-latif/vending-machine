# Insaf Air Modular v8

- Memperketat UART dispense: hanya bisa dimulai saat C3 terhubung, state `idle`, dan status masih segar.
- Menambahkan state `starting`/`stopping`, pending command, target volume segmen, dan timeout 5 detik menunggu C3 mulai.
- Menolak frame state tidak dikenal dan JSON angka volume yang malformed/overflow.
- Mengabaikan frame `idle` lama saat perintah dispense sedang menunggu `running`, sehingga status lama tidak menutup state start.
- Menambahkan optional echo `order` untuk mencegah status transaksi silang.
- Mencegah resume sebelum C3 kembali idle dan memastikan kegagalan resume masuk pemeriksaan transaksi.
- Menambahkan kontrak firmware C3 yang dapat dijadikan spesifikasi implementasi mesin-c3.
- Menambahkan kontrak integrasi backend/provider QRIS; QRIS tetap nonaktif sampai provider terverifikasi.
