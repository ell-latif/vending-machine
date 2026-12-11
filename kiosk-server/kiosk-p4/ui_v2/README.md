# Insaf Air UI v2 — modular portrait layer

Lapisan UI modular untuk panel Guition JC8012P4A1, resolusi 800 x 1280 portrait, LVGL 9.x.

## Struktur

- `theme/ui_theme.*` — konstanta warna dan tema global.
- `components/ui_components.*` — komponen label, card, tombol, header, dan badge.
- `screens/screen_dashboard.*` — dashboard pengelola dengan indikator kosong (bukan data palsu).
- `screens/screen_admin.*` — menu pengelola dan halaman kerangka Petugas, Wi-Fi, Pengaturan, Perawatan, Riwayat, serta Pemulihan Transaksi.

## Integrasi uji layar

Lapisan ini sengaja tidak otomatis menggantikan `ui_init()`/`ui_show()` pada firmware utama. Alur pelanggan dan kendali mesin yang sudah ada di `screens.c`, `mesin_link.cpp`, serta `qris.c` tetap menjadi jalur aktif.

Untuk uji visual dari callback yang aman (misalnya setelah autentikasi petugas), panggil:

```c
#include "ui_v2/theme/ui_theme.h"
#include "ui_v2/screens/screen_dashboard.h"

ins_ui_theme_init();
lv_obj_t *screen = ins_screen_dashboard_create();
lv_screen_load(screen);
```

Dashboard memiliki tombol **Buka Menu Pengelola** yang menuju menu admin. Tiap menu membuka halaman kerangka dan tombol kembali ke dashboard.

## Batas fungsional saat ini

Semua angka dashboard ditampilkan sebagai `—` sampai service transaksi, pembayaran, meter, dan status ESP32-C3 dihubungkan. Halaman admin hanya menyediakan tata letak dan navigasi; belum melakukan perubahan akun, Wi-Fi, tarif, aktuator, atau transaksi. Badge `MODE DEMO`/`BELUM TERHUBUNG` menandai kondisi tersebut.

Jangan menganggap tombol/menu ini sebagai autentikasi atau kontrol produksi. Integrasikan akses dashboard setelah login petugas tervalidasi. Jangan menghapus atau mengganti komunikasi UART P4-C3, driver LCD JD9365, driver touch GSL3680, maupun screen flow pelanggan saat menguji lapisan ini.

## Tahap integrasi berikutnya

1. Kaitkan autentikasi petugas ke akses dashboard admin.
2. Definisikan model data dan service untuk transaksi, paket/tarif, Wi-Fi, mesin, dan riwayat.
3. Hubungkan halaman admin ke service satu per satu dengan validasi dan konfirmasi aksi.
4. Uji kompilasi pada versi board package, LVGL, dan konfigurasi yang sama dengan perangkat target.
5. Uji touch, layout, navigasi, serta perilaku saat UART/mesin/jaringan terputus pada panel fisik.
