#pragma once

// Display HMI 2.8" ILI9341 SPI + XPT2046 (resistive) di ESP32-S3
// Komunikasi ke ESP32-C3 mesin air: UART JSON 115200
//
// Library (Library Manager):
//   - lvgl (v8.3.x atau v9.x — sesuaikan lv_conf)
//   - GFX Library for Arduino (Arduino_GFX) by moononournation
//
// Pin LCD (tidak bentrok rekomendasi mesin S3 lama; khusus board display):
#define TFT_SCK   12
#define TFT_MOSI  11
#define TFT_MISO  13
#define TFT_CS    10
#define TFT_DC    14
#define TFT_RST   21
#define TFT_BL    47

#define TOUCH_CS  9
#define TOUCH_IRQ 8

// UART ke ESP32-C3
// Display TX -> C3 RX(GPIO20)
// Display RX <- C3 TX(GPIO21)
#define PIN_C3_TX 17
#define PIN_C3_RX 18
#define C3_BAUD   115200

#define SCREEN_W  240
#define SCREEN_H  320

// Paket lokal (bisa diganti dari Insaf nanti)
struct Product {
  const char *sku;
  const char *label;
  uint16_t ml;
  uint32_t price;
};

static const Product PRODUCTS[] = {
  {"5L", "Galon kecil 5 L", 5000, 8000},
  {"10L", "10 liter", 10000, 8500},
  {"19L", "Galon 19 L", 19000, 9500},
};
static const int PRODUCT_COUNT = sizeof(PRODUCTS) / sizeof(PRODUCTS[0]);

// true: QR demo lokal (teks), tanpa Insaf
// false: wajib isi WIFI + token lewat serial perintah set (lihat README)
#ifndef DEMO_QRIS
#define DEMO_QRIS 1
#endif
