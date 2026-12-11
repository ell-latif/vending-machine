# Insaf Air UI v2 — modular portrait layer

Lapisan UI modular untuk panel Guition JC8012P4A1, 800x1280 portrait, LVGL 9.x.

## Isi
- `theme/ui_theme.*`: warna dan tema global.
- `components/ui_components.*`: header, card, button, label, badge yang reusable.
- `screens/screen_login.*`: login username/password (prototipe, tanpa bypass).
- `screens/screen_home.*`: home pelanggan + nav Beli/Menu.
- `screens/screen_dashboard.*`: contoh dashboard staff dengan data dummy.

## Integrasi tahap ini
Folder `ui_v2` sengaja belum dipanggil dari `kiosk-p4.ino` sehingga UI lama (`screens.c` + settings/WiFi) tetap menjadi entry point dan tidak terjadi dua screen manager aktif bersamaan. File `.c` dalam folder ini dikompilasi oleh Arduino build system bila berada di folder sketch; untuk uji visual, integrasikan `ins_screen_dashboard_create()` dari screen manager setelah memanggil `ins_ui_theme_init()`.

Sumber: ChatGPT *Insaf Air UI Modular v2* (disalin ke firmware aktif `INSAFLCD/kiosk-p4`, bukan mengganti alur lama).

Contoh pemanggilan dari callback navigasi:

```c
#include "ui_v2/screens/screen_dashboard.h"
lv_obj_t *screen = ins_screen_dashboard_create();
lv_screen_load(screen);
```

## Catatan penting
- Resolusi portrait 800x1280 sudah diatur di `kiosk-p4.ino` (`lv_display_create(800, 1280)`). Jangan ubah driver LCD/touch untuk mengganti desain UI.
- Komponen memakai API LVGL 9 dan font Montserrat bawaan yang telah digunakan firmware.
- Dashboard berisi angka dummy. Ganti dengan data dari transaction/storage/machine service sebelum produksi.
- Authentication, QRIS verification, Wi-Fi, sinkronisasi server, dan kontrol mesin tidak diimplementasikan oleh komponen visual ini.
