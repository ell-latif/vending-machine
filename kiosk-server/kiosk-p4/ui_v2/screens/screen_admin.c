#include "screen_admin.h"
#include "../components/ui_components.h"
#include "../theme/ui_theme.h"

static const char *page_title(ins_admin_page_t page)
{
    switch (page) {
    case INS_ADMIN_STAFF: return "Pengelolaan Petugas";
    case INS_ADMIN_WIFI: return "Koneksi Wi-Fi";
    case INS_ADMIN_SETTINGS: return "Pengaturan Sistem";
    case INS_ADMIN_MAINTENANCE: return "Perawatan Mesin";
    case INS_ADMIN_HISTORY: return "Riwayat Transaksi";
    case INS_ADMIN_RECOVERY: return "Pemulihan Transaksi";
    default: return "Dashboard Pengelola";
    }
}

static void style_screen(lv_obj_t *screen)
{
    lv_obj_set_style_bg_color(screen, lv_color_hex(INS_COL_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 28, 0);
    lv_obj_set_style_pad_row(screen, 18, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(screen, LV_DIR_VER);
}

static void back_home_cb(lv_event_t *e)
{
    (void)e;
    lv_obj_t *screen = ins_screen_admin_create();
    lv_screen_load(screen);
}

static void open_page_cb(lv_event_t *e)
{
    ins_admin_page_t page = (ins_admin_page_t)(intptr_t)lv_event_get_user_data(e);
    lv_obj_t *screen = ins_screen_admin_page_create(page);
    lv_screen_load(screen);
}

static lv_obj_t *menu_button(lv_obj_t *parent, const char *title, const char *desc, ins_admin_page_t page)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_width(btn, LV_PCT(100));
    lv_obj_set_height(btn, 116);
    lv_obj_set_style_radius(btn, 20, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(INS_COL_CARD), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(INS_COL_LINE), 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_shadow_width(btn, 4, 0);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_10, 0);
    lv_obj_set_style_pad_all(btn, 18, 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *t = lv_label_create(btn);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(INS_COL_NAVY), 0);
    lv_obj_t *d = lv_label_create(btn);
    lv_label_set_text(d, desc);
    lv_label_set_long_mode(d, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(d, LV_PCT(100));
    lv_obj_set_style_text_font(d, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(d, lv_color_hex(INS_COL_MUTED), 0);
    lv_obj_add_event_cb(btn, open_page_cb, LV_EVENT_CLICKED, (void *)(intptr_t)page);
    return btn;
}

lv_obj_t *ins_screen_admin_create(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    style_screen(screen);
    ins_ui_header(screen, "PANEL PENGELOLA", "MODE DEMO");
    ins_ui_label(screen, "Dashboard Pengelola", &lv_font_montserrat_32, INS_COL_NAVY);
    ins_ui_label(screen, "Pilih modul untuk mengelola operasional Insaf Air.", &lv_font_montserrat_16, INS_COL_MUTED);

    lv_obj_t *summary = ins_ui_card(screen, LV_SIZE_CONTENT);
    ins_ui_label(summary, "Status perangkat", &lv_font_montserrat_20, INS_COL_NAVY);
    ins_ui_badge(summary, "BELUM TERHUBUNG", INS_COL_WARNING);
    ins_ui_label(summary, "Status mesin, jaringan, dan transaksi akan tampil setelah service perangkat diintegrasikan.", &lv_font_montserrat_14, INS_COL_MUTED);

    menu_button(screen, "Petugas", "Akun, PIN, dan hak akses petugas", INS_ADMIN_STAFF);
    menu_button(screen, "Jaringan Wi-Fi", "Status koneksi dan konfigurasi jaringan", INS_ADMIN_WIFI);
    menu_button(screen, "Pengaturan", "Identitas depo, tarif, dan preferensi kiosk", INS_ADMIN_SETTINGS);
    menu_button(screen, "Perawatan", "Status mesin, pemeriksaan, dan tindakan perawatan", INS_ADMIN_MAINTENANCE);
    menu_button(screen, "Riwayat Transaksi", "Daftar transaksi dan detail pembayaran", INS_ADMIN_HISTORY);
    menu_button(screen, "Pemulihan Transaksi", "Penanganan transaksi tertunda atau terputus", INS_ADMIN_RECOVERY);
    return screen;
}

lv_obj_t *ins_screen_admin_page_create(ins_admin_page_t page)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    style_screen(screen);
    ins_ui_header(screen, "PANEL PENGELOLA", "MODE DEMO");
    ins_ui_label(screen, page_title(page), &lv_font_montserrat_30, INS_COL_NAVY);
    ins_ui_badge(screen, "KERANGKA UI — BELUM TERHUBUNG", INS_COL_WARNING);

    lv_obj_t *card = ins_ui_card(screen, LV_SIZE_CONTENT);
    ins_ui_label(card, "Modul siap dikembangkan", &lv_font_montserrat_22, INS_COL_NAVY);
    ins_ui_label(card,
        "Layar dan navigasi modul sudah disiapkan. Data, penyimpanan, autentikasi, dan aksi perangkat belum diaktifkan pada tahap ini.",
        &lv_font_montserrat_16, INS_COL_MUTED);

    if (page == INS_ADMIN_STAFF) {
        ins_ui_label(card, "Rencana field: nama petugas, ID/PIN, peran, status akun, dan aktivitas terakhir.", &lv_font_montserrat_14, INS_COL_TEXT);
    } else if (page == INS_ADMIN_WIFI) {
        ins_ui_label(card, "Rencana field: SSID, status tersambung, alamat IP, kualitas sinyal, dan aksi konfigurasi.", &lv_font_montserrat_14, INS_COL_TEXT);
    } else if (page == INS_ADMIN_SETTINGS) {
        ins_ui_label(card, "Rencana field: nama depo, harga paket, volume, durasi bilas, bahasa, dan kecerahan layar.", &lv_font_montserrat_14, INS_COL_TEXT);
    } else if (page == INS_ADMIN_MAINTENANCE) {
        ins_ui_label(card, "Rencana field: status ESP32-C3, kode error, sensor, pompa, valve, dan checklist perawatan.", &lv_font_montserrat_14, INS_COL_TEXT);
    } else if (page == INS_ADMIN_HISTORY) {
        ins_ui_label(card, "Rencana field: nomor order, waktu, paket, volume, nilai pembayaran, dan status transaksi.", &lv_font_montserrat_14, INS_COL_TEXT);
    } else if (page == INS_ADMIN_RECOVERY) {
        ins_ui_label(card, "Rencana aksi: periksa status pembayaran, sinkronkan status mesin, lanjutkan, atau tandai perlu pemeriksaan manual.", &lv_font_montserrat_14, INS_COL_TEXT);
    }

    lv_obj_t *back = ins_ui_button(screen, "Kembali ke Dashboard", true);
    lv_obj_add_event_cb(back, back_home_cb, LV_EVENT_CLICKED, NULL);
    return screen;
}
