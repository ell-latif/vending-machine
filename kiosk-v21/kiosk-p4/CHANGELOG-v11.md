# INSAF AIR Kiosk — v11

## Perubahan
- Login petugas kini menampilkan pilihan akun Administrator dan seluruh akun operator/teknisi aktif yang tersimpan.
- PIN diverifikasi terhadap akun yang dipilih; sesi dan role mengikuti akun tersebut.
- Label panel petugas menampilkan nama pengguna aktif.
- Menu pengaturan hanya ditampilkan untuk Administrator/Teknisi; menu perawatan hanya untuk Administrator/Teknisi.
- Username `admin` dicadangkan untuk akun administrator legacy agar tidak terjadi benturan identitas.
- Hak konfirmasi tunai tetap dibatasi pada Administrator/Operator melalui pemeriksaan layanan.

## Batasan yang masih ada
- UI pembuatan, pengubahan PIN, dan penonaktifan akun belum tersedia; API layanan multi-user sudah tersedia.
- Administrator legacy masih memakai PIN lama tersimpan; akun baru memakai record multi-user.
- Hash PIN masih SHA-256 bersalt, belum KDF khusus password seperti PBKDF2/Argon2id.
- QRIS provider tetap nonaktif. Tidak ada perubahan hardware, LCD/touch driver, pin, maupun kontrak UART P4-C3.
