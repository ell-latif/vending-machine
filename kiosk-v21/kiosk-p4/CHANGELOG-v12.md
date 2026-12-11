# INSAF AIR Kiosk — v12

## Perubahan utama
- Menambahkan layar Manajemen Akun khusus Administrator.
- Administrator dapat membuat akun Operator/Teknisi dengan username, nama tampilan, dan PIN.
- Daftar akun tambahan aktif ditampilkan; Administrator dapat menonaktifkan akun lain. Akun yang sedang digunakan tidak dapat dinonaktifkan.
- Pengguna akun tambahan dapat mengubah PIN sendiri dari layar Manajemen Akun.
- Pengaturan depo kini mencakup nama depo, harga/volume tiga paket, durasi bilas, dan nilai kecerahan tersimpan.
- Durasi bilas dua tahap kini mengambil nilai `rinse_seconds` dari pengaturan, bukan angka tetap 20 detik.
- Penambahan screen ID `SCR_USERS`; tidak mengubah konfigurasi pin, LCD/touch driver, atau protokol UART P4-C3.

## Catatan batasan
- Nilai kecerahan disimpan di NVS, tetapi belum diterapkan ke driver backlight karena API board yang tersedia saat ini hanya dipanggil sebagai on/off. Tidak diasumsikan bahwa parameter tersebut menerima level PWM.
- UI pembuatan akun menggunakan LVGL TextArea/Keyboard dan Dropdown; layout dan event keyboard wajib diuji pada layar fisik 800x1280.
- PIN admin legacy tetap diubah melalui mekanisme admin legacy yang sudah ada; tombol ubah PIN mandiri hanya ditampilkan untuk akun tambahan.
- Penonaktifan akun menghapus akses login tetapi mempertahankan record NVS untuk audit dan penggunaan slot kembali sesuai mekanisme layanan.
- Hash PIN masih SHA-256 bersalt; peningkatan KDF dan pembatasan percobaan lintas restart tetap menjadi pekerjaan keamanan sebelum deployment komersial.
- QRIS tetap nonaktif sampai integrasi provider dan verifikasi backend tersedia.
