#pragma once

// Guition JC8012P4A1 — LCD 10.1" (800x1280) + tautan UART ke ESP32-C3 mesin air.
// Unit ini: SKU 10153002-v2, stiker batch 2633 → panel V2 (LCD_PANEL_V2 1).
// Unggah: port COM15 (CH340), lihat sketch.yaml / upload.ps1.
//
// UART ke C3 memakai header EXTEND2 (hindari CN2/UART0 yang bentrok CH340):
//   P4 GPIO28 TX  -->  C3 GPIO20 RX
//   P4 GPIO29 RX  <--  C3 GPIO21 TX
//   GND bersama
//
// Bila teknisi memakai pin lain, ubah dua define di bawah saja.

#ifndef PIN_C3_TX
#define PIN_C3_TX 28
#endif
#ifndef PIN_C3_RX
#define PIN_C3_RX 29
#endif
#ifndef C3_BAUD
#define C3_BAUD 115200
#endif

// Panel LCD JC8012P4A1 beda per batch (lihat angka di stiker belakang casing):
//   2627 ke bawah  = panel V1 -> 0
//   2628 ke atas   = panel V2/V3 -> 1 (urutan init, pixel clock, lane rate berbeda)
// Init yang salah = layar gelap + panel panas. Jangan tebak, cek stikernya.
#ifndef LCD_PANEL_V2
#define LCD_PANEL_V2 1
#endif

// true = progress isi air tetap simulasi lokal (tanpa C3)
#ifndef DEMO_FILL_LOCAL
#define DEMO_FILL_LOCAL 0
#endif


// QRIS tidak boleh dianggap lunas hanya karena QR disentuh. Aktifkan hanya setelah
// integrasi backend/provider dengan callback/status pembayaran terverifikasi.
#ifndef INSAF_QRIS_PROVIDER_ENABLED
#define INSAF_QRIS_PROVIDER_ENABLED 1
#endif

// QRIS statis merchant (teks dari stiker / portal, diawali 000201... diakhiri 6304XXXX).
// Firmware mengubahnya jadi dinamis (nominal paket) + CRC baru.
// KOSONGKAN / ganti dengan QRIS Insaf Anda agar GoPay/OVO menerima pembayaran.
// String di bawah = contoh sintaks valid (NMID dummy) — bisa di-scan reader, bayar sungguhan perlu NMID asli.
#ifndef QRIS_STATIC_PAYLOAD
#define QRIS_STATIC_PAYLOAD \
    "00020101021126660017ID.CO.EXAMPLE.WWW011893600014000001234502120001234567890303UMI" \
    "51440014ID.CO.QRIS.WWW0215ID10200123456780303UMI5204581253033605802ID5911TOKO CONTOH" \
    "6007JAKARTA61051011062070703A0163049BEC"
#endif
