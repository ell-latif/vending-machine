# Insaf Air Modular v10

## Fokus
Fondasi multi-user dan hak akses berbasis peran untuk panel petugas.

## Perubahan
- Menambahkan role `ADMIN`, `OPERATOR`, dan `TECHNICIAN`.
- Menambahkan penyimpanan akun lokal NVS hingga lima slot aktif.
- Username dibatasi 3–15 karakter: huruf, angka, `_`, dan `-`.
- PIN akun 6–8 digit, salt acak 128-bit, hash SHA-256.
- Record akun memakai magic, versi, dan CRC32 untuk mendeteksi record rusak.
- Menambahkan login akun, ganti PIN sendiri, reset PIN oleh admin, dan nonaktifkan akun oleh admin.
- Slot akun yang dinonaktifkan dapat digunakan kembali.
- Sesi menyimpan role, username, dan nama tampilan; auto logout tetap 10 menit.
- Hak akses: operator dapat konfirmasi tunai; teknisi dapat mengelola pengaturan/perawatan; admin dapat mengelola akun dan seluruh fungsi.
- Jalur konfirmasi tunai, pengaturan, dan perawatan pada UI kini memeriksa capability role, bukan hanya flag sesi login.

## Kompatibilitas
- PIN administrator lama tetap berfungsi sebagai akun legacy `admin` dengan role ADMIN.
- Format Transaction Journal v2 tidak diubah.
- Driver JD9365, GSL3680, resolusi 800x1280, dan kontrak UART P4-C3 tidak diubah.

## Batasan yang diketahui
- UI login yang tersedia masih menggunakan keypad PIN administrator legacy; pemilihan username dan layar CRUD akun belum dihubungkan ke UI. API multi-user sudah tersedia di application service dan diuji host.
- Pengelolaan user belum menyediakan ekspor/import akun.
- Hash SHA-256 bersalt mengikuti pola PIN lama; untuk deployment berisiko tinggi, upgrade ke PBKDF2/Argon2id dengan parameter terukur dan proteksi akses fisik NVS perlu dilakukan.
- Tidak ada Wi-Fi/NTP/QRIS aktif pada versi ini.
