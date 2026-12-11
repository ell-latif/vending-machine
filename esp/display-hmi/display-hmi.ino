/*
  Display HMI 2.8" (ILI9341 + touch) — UI kiosk yang bicara ke ESP32-C3.

  Board: ESP32S3 Dev Module (atau ESP32 Dev Module — sesuaikan pin di config.h)
  USB CDC On Boot: Enabled
  PSRAM: Disabled (buffer parsial LVGL)

  Library:
    1) GFX Library for Arduino (Arduino_GFX) — moononournation
    2) lvgl (disarankan 8.3.11; jika v9, sesuaikan API sedikit)
    3) Salin lv_conf.h sketch ini ke folder libraries/lvgl/ (atau aktifkan LV_CONF_INCLUDE_SIMPLE)

  Alur:
    Pilih paket -> Bayar (QRIS demo / tunai) -> Kirim dispense ke C3 -> pantau ml -> selesai
*/

#include <Arduino.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include "config.h"
#include "mesin_link.h"

static Arduino_DataBus *bus =
    new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO);
static Arduino_GFX *gfx =
    new Arduino_ILI9341(bus, TFT_RST, 0 /* rotation */, true /* IPS */);

static lv_disp_draw_buf_t drawBuf;
static lv_color_t *buf1 = nullptr;
static lv_disp_drv_t dispDrv;
static lv_indev_drv_t indevDrv;

enum ScreenId {
  SCR_PICK = 0,
  SCR_PAY,
  SCR_RUN,
  SCR_DONE,
  SCR_ERR
};

static ScreenId screen = SCR_PICK;
static int selected = 0;
static bool payQris = true;
static char orderId[40] = "";
static char qrPayload[320] = "";
static uint32_t targetMl = 0;
static uint32_t payAmount = 0;

static lv_obj_t *scrRoot = nullptr;
static lv_obj_t *titleLbl = nullptr;
static lv_obj_t *infoLbl = nullptr;
static lv_obj_t *statusLbl = nullptr;
static lv_obj_t *bar = nullptr;
static lv_obj_t *qrObj = nullptr;
static lv_obj_t *btnBox = nullptr;

static void showScreen(ScreenId id);
static void rebuildButtons();

static void myDispFlush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)&color_p->full, w, h);
  lv_disp_flush_ready(drv);
}

// Touch resistif XPT2046 sederhana via SPI bitbang-ish read (Arduino_GFX tidak selalu include touch).
// Untuk ketepatan kalibrasi, ganti dengan XPT2046_Touchscreen bila perlu.
#include <SPI.h>
static bool readTouch(int16_t *x, int16_t *y) {
  pinMode(TOUCH_IRQ, INPUT);
  if (digitalRead(TOUCH_IRQ) == HIGH) return false;
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(TOUCH_CS, LOW);
  SPI.transfer(0xB1); // Y
  uint16_t rawY = SPI.transfer16(0) >> 3;
  SPI.transfer(0xD1); // X
  uint16_t rawX = SPI.transfer16(0) >> 3;
  digitalWrite(TOUCH_CS, HIGH);
  SPI.endTransaction();
  // Kalibrasi kasar 2.8" — sesuaikan angka setelah uji
  *x = map(rawX, 200, 3800, 0, SCREEN_W - 1);
  *y = map(rawY, 200, 3800, 0, SCREEN_H - 1);
  if (*x < 0) *x = 0;
  if (*y < 0) *y = 0;
  if (*x >= SCREEN_W) *x = SCREEN_W - 1;
  if (*y >= SCREEN_H) *y = SCREEN_H - 1;
  return true;
}

static void myTouchRead(lv_indev_drv_t *drv, lv_indev_data_t *data) {
  int16_t x = 0, y = 0;
  if (readTouch(&x, &y)) {
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = x;
    data->point.y = y;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

static void setQrText(const char *text) {
  if (!qrObj) return;
#if LV_USE_QRCODE
  lv_qrcode_update(qrObj, text, strlen(text));
#else
  (void)text;
#endif
}

static void buildQrDemo(uint32_t amount, const char *order) {
#if DEMO_QRIS
  snprintf(qrPayload, sizeof(qrPayload),
           "DEMO-QRIS|%s|%lu", order, (unsigned long)amount);
#else
  // Ganti dengan qrContent dari Insaf generate-qris.
  snprintf(qrPayload, sizeof(qrPayload),
           "00020101021226650016COM.NO.QRIS.DEMO52045%s6304ABCD", order);
#endif
}

static void onProduct(lv_event_t *e) {
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  if (idx < 0 || idx >= PRODUCT_COUNT) return;
  selected = idx;
  targetMl = PRODUCTS[idx].ml;
  payAmount = PRODUCTS[idx].price;
  snprintf(orderId, sizeof(orderId), "UI-%lu", (unsigned long)millis());
  buildQrDemo(payAmount, orderId);
  showScreen(SCR_PAY);
}

static void onCashOk(lv_event_t *e) {
  (void)e;
  mesinSendDispense(targetMl, orderId);
  showScreen(SCR_RUN);
}

static void onQrisPaid(lv_event_t *e) {
  (void)e;
  // Mode demo: tombol "Sudah bayar" mensimulasikan lunas.
  // Nanti diganti poll CekPymentLokal Insaf.
  mesinSendDispense(targetMl, orderId);
  showScreen(SCR_RUN);
}

static void onCancel(lv_event_t *e) {
  (void)e;
  mesinSendStop();
  showScreen(SCR_PICK);
}

static void onBackDone(lv_event_t *e) {
  (void)e;
  showScreen(SCR_PICK);
}

static lv_obj_t *makeBtn(lv_obj_t *parent, const char *txt, lv_event_cb_t cb, void *ud) {
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_width(btn, SCREEN_W - 24);
  lv_obj_set_height(btn, 44);
  lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, ud);
  lv_obj_t *lbl = lv_label_create(btn);
  lv_label_set_text(lbl, txt);
  lv_obj_center(lbl);
  return btn;
}

static void clearChildren(lv_obj_t *obj) {
  lv_obj_clean(obj);
}

static void showScreen(ScreenId id) {
  screen = id;
  clearChildren(btnBox);
  if (qrObj) {
    lv_obj_add_flag(qrObj, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);

  const MesinStatus &ms = mesinGet();
  char link[48];
  snprintf(link, sizeof(link), "C3: %s", ms.linked ? (ms.fw[0] ? ms.fw : "ok") : "tidak terhubung");

  if (id == SCR_PICK) {
    lv_label_set_text(titleLbl, "Pilih ukuran");
    lv_label_set_text(infoLbl, "Setelah bayar, air dikirim ke ESP32-C3.");
    lv_label_set_text(statusLbl, link);
    for (int i = 0; i < PRODUCT_COUNT; i++) {
      char line[64];
      snprintf(line, sizeof(line), "%s — Rp %lu", PRODUCTS[i].label, (unsigned long)PRODUCTS[i].price);
      makeBtn(btnBox, line, onProduct, (void *)(intptr_t)i);
    }
  } else if (id == SCR_PAY) {
    char info[96];
    snprintf(info, sizeof(info), "%s\nRp %lu", PRODUCTS[selected].label, (unsigned long)payAmount);
    lv_label_set_text(titleLbl, payQris ? "Bayar QRIS" : "Bayar tunai");
    lv_label_set_text(infoLbl, info);
    lv_label_set_text(statusLbl, link);
    if (payQris) {
      if (qrObj) {
        lv_obj_clear_flag(qrObj, LV_OBJ_FLAG_HIDDEN);
        setQrText(qrPayload);
      }
      makeBtn(btnBox, "Sudah bayar (lanjut air)", onQrisPaid, nullptr);
    } else {
      makeBtn(btnBox, "Tunai diterima — keluar air", onCashOk, nullptr);
    }
    makeBtn(btnBox, "Batal", onCancel, nullptr);
  } else if (id == SCR_RUN) {
    lv_label_set_text(titleLbl, "Air mengalir");
    lv_label_set_text(infoLbl, "Menunggu ESP32-C3...");
    lv_label_set_text(statusLbl, link);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_HIDDEN);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    makeBtn(btnBox, "Stop", onCancel, nullptr);
  } else if (id == SCR_DONE) {
    lv_label_set_text(titleLbl, "Selesai");
    char info[64];
    snprintf(info, sizeof(info), "Keluar %lu ml", (unsigned long)ms.ml);
    lv_label_set_text(infoLbl, info);
    lv_label_set_text(statusLbl, link);
    makeBtn(btnBox, "Kembali", onBackDone, nullptr);
  } else {
    lv_label_set_text(titleLbl, "Gagal");
    lv_label_set_text(infoLbl, ms.msg[0] ? ms.msg : "Pengeluaran gagal");
    lv_label_set_text(statusLbl, link);
    makeBtn(btnBox, "Kembali", onBackDone, nullptr);
  }
}

static void buildUi() {
  scrRoot = lv_obj_create(NULL);
  lv_scr_load(scrRoot);
  lv_obj_set_style_bg_color(scrRoot, lv_color_hex(0xF8FAFC), 0);

  titleLbl = lv_label_create(scrRoot);
  lv_obj_set_style_text_font(titleLbl, &lv_font_montserrat_20, 0);
  lv_obj_align(titleLbl, LV_ALIGN_TOP_MID, 0, 8);

  infoLbl = lv_label_create(scrRoot);
  lv_label_set_long_mode(infoLbl, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(infoLbl, SCREEN_W - 20);
  lv_obj_align(infoLbl, LV_ALIGN_TOP_MID, 0, 40);

  statusLbl = lv_label_create(scrRoot);
  lv_obj_set_style_text_color(statusLbl, lv_color_hex(0x64748B), 0);
  lv_obj_align(statusLbl, LV_ALIGN_BOTTOM_MID, 0, -8);

  bar = lv_bar_create(scrRoot);
  lv_obj_set_size(bar, SCREEN_W - 40, 16);
  lv_obj_align(bar, LV_ALIGN_CENTER, 0, 40);
  lv_bar_set_range(bar, 0, 100);
  lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);

#if LV_USE_QRCODE
  qrObj = lv_qrcode_create(scrRoot, 140, lv_color_black(), lv_color_white());
  lv_obj_align(qrObj, LV_ALIGN_TOP_MID, 0, 90);
  lv_obj_add_flag(qrObj, LV_OBJ_FLAG_HIDDEN);
#endif

  btnBox = lv_obj_create(scrRoot);
  lv_obj_set_size(btnBox, SCREEN_W - 8, 150);
  lv_obj_align(btnBox, LV_ALIGN_BOTTOM_MID, 0, -36);
  lv_obj_set_flex_flow(btnBox, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(btnBox, 6, 0);
  lv_obj_set_style_border_width(btnBox, 0, 0);
  lv_obj_set_style_bg_opa(btnBox, LV_OPA_TRANSP, 0);

  // Mode bayar default QRIS; tekan lama title untuk toggle tunai (sederhana).
  payQris = true;
  showScreen(SCR_PICK);
}

static void syncRunUi() {
  if (screen != SCR_RUN) return;
  const MesinStatus &ms = mesinGet();
  char info[80];
  snprintf(info, sizeof(info), "%lu / %lu ml\n%s",
           (unsigned long)ms.ml, (unsigned long)targetMl,
           ms.state);
  lv_label_set_text(infoLbl, info);
  uint32_t pct = targetMl ? (ms.ml * 100UL) / targetMl : 0;
  if (pct > 100) pct = 100;
  lv_bar_set_value(bar, pct, LV_ANIM_OFF);

  if (strcmp(ms.state, "done") == 0) {
    showScreen(SCR_DONE);
  } else if (strcmp(ms.state, "error") == 0) {
    showScreen(SCR_ERR);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  pinMode(TOUCH_CS, OUTPUT);
  digitalWrite(TOUCH_CS, HIGH);

  if (!gfx->begin()) {
    Serial.println("LCD gagal begin");
  }
  gfx->fillScreen(BLACK);

  lv_init();
  const uint32_t bufPixels = SCREEN_W * 40;
  buf1 = (lv_color_t *)heap_caps_malloc(sizeof(lv_color_t) * bufPixels, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf1) buf1 = (lv_color_t *)malloc(sizeof(lv_color_t) * bufPixels);
  lv_disp_draw_buf_init(&drawBuf, buf1, NULL, bufPixels);

  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = SCREEN_W;
  dispDrv.ver_res = SCREEN_H;
  dispDrv.flush_cb = myDispFlush;
  dispDrv.draw_buf = &drawBuf;
  lv_disp_drv_register(&dispDrv);

  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER;
  indevDrv.read_cb = myTouchRead;
  lv_indev_drv_register(&indevDrv);

  mesinBegin();
  buildUi();
  Serial.println("Display HMI siap — tautan C3 UART");
}

void loop() {
  mesinPoll();
  syncRunUi();
  static uint32_t lastStatus = 0;
  if (millis() - lastStatus > 1000) {
    lastStatus = millis();
    mesinRequestStatus();
    if (screen == SCR_PICK || screen == SCR_PAY) {
      const MesinStatus &ms = mesinGet();
      char link[64];
      snprintf(link, sizeof(link), "C3: %s", ms.linked ? (ms.fw[0] ? ms.fw : "ok") : "tidak terhubung");
      lv_label_set_text(statusLbl, link);
    }
  }
  lv_timer_handler();
  delay(5);
}
