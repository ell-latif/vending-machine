# Validasi Insaf Air v10

Tanggal: 2026-12-06

## Host tests
Dijalankan dengan `tests/host/run.sh`:
- Transaction journal/state transitions: PASS.
- Multi-user role/auth lifecycle: PASS.
- Build host C++17 dengan `-Wall -Wextra -Werror`: PASS.

## Yang dicakup test multi-user
- Setup PIN administrator legacy dan autentikasi.
- Admin membuat operator dan teknisi.
- Duplikasi username ditolak.
- Operator mendapat izin konfirmasi tunai, tetapi tidak dapat mengelola akun/pengaturan.
- Pengguna dapat mengganti PIN sendiri.
- Operator tidak dapat menonaktifkan akun.
- Admin dapat menonaktifkan akun; slot dinonaktifkan dihitung tidak aktif.

## Belum diverifikasi
- Kompilasi Arduino target ESP32-P4.
- NVS fisik, restart/power-loss, dan wear endurance.
- Integrasi UI untuk login username dan CRUD akun.
- Integrasi QRIS/provider, Wi-Fi/NTP, dan backend.
- Pengujian UART serta mesin ESP32-C3 fisik.
