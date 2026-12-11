# Validasi v12

## Berhasil
- `tests/host/run.sh`
  - transaction transition/journal test PASS
  - multi-user role/auth test PASS
- Pemeriksaan integritas arsip ZIP PASS.

## Pemeriksaan sumber
- Screen ID `SCR_USERS` ditambahkan dan dipetakan ke builder `show_users`.
- Hak akses layar manajemen akun diperiksa melalui `ins_auth_can_manage_users()`.
- Pembuatan/nonaktif akun menggunakan API layanan NVS yang sudah ada.
- Durasi bilas menggunakan `ins_settings_t.rinse_seconds`.

## Belum dilakukan
- Compile Arduino/ESP32-P4: toolchain target tidak tersedia di lingkungan validasi ini.
- Pengujian LVGL TextArea/Keyboard/Dropdown pada perangkat fisik.
- Uji perubahan brightness terhadap backlight: belum dihubungkan karena API backlight board yang terverifikasi hanya on/off.
- Uji hardware UART, pompa, katup, alur bilas, dan transaksi.

Host test bukan pengganti compile target maupun pengujian perangkat fisik.
