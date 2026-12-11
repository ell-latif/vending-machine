# Time Service v1

- `ins_time_set_epoch(unix_epoch)` menetapkan basis waktu dari sumber tepercaya (NTP/RTC/backend).
- `ins_time_now_epoch()` menghasilkan epoch berbasis `millis()` sejak sinkronisasi terakhir.
- `ins_time_is_valid()` menunjukkan apakah sinkronisasi pernah berhasil sejak boot.
- Nilai epoch nol berarti waktu kalender belum tersedia; jangan menampilkan atau menganggapnya sebagai tanggal transaksi yang sah.
- Timestamp transaksi baru diisi saat order dibuat. Transaksi lama yang memiliki epoch nol tetap tidak diketahui waktunya; jangan mengarang tanggal untuk data historis.
- Basis waktu v15 hanya hidup di RAM. Setelah reboot harus disinkronkan kembali dari RTC/NTP. Integrasi sumber waktu dan penyimpanan RTC belum diaktifkan.
- `millis()` digunakan hanya untuk menghitung detik sejak sinkronisasi dan aman terhadap rollover melalui pengurangan unsigned.
