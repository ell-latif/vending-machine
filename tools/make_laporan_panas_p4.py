from pathlib import Path

from docx import Document
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.shared import Cm, Pt


def main() -> None:
    doc = Document()
    for section in doc.sections:
        section.top_margin = Cm(2)
        section.bottom_margin = Cm(2)
        section.left_margin = Cm(2.2)
        section.right_margin = Cm(2.2)

    normal = doc.styles["Normal"]
    normal.font.name = "Calibri"
    normal.font.size = Pt(11)

    def heading(text: str, level: int = 1) -> None:
        doc.add_heading(text, level=level)

    def para(text: str) -> None:
        p = doc.add_paragraph()
        run = p.add_run(text)
        run.font.size = Pt(11)

    def bullets(items: list[str]) -> None:
        for item in items:
            doc.add_paragraph(item, style="List Bullet")

    def numbered(items: list[str]) -> None:
        for item in items:
            doc.add_paragraph(item, style="List Number")

    title = doc.add_paragraph()
    title.alignment = WD_ALIGN_PARAGRAPH.CENTER
    run = title.add_run("LAPORAN INVESTIGASI TEKNIS")
    run.bold = True
    run.font.size = Pt(16)

    subtitle = doc.add_paragraph()
    subtitle.alignment = WD_ALIGN_PARAGRAPH.CENTER
    run = subtitle.add_run(
        "Panas Berlebih pada Modul LCD Guition ESP32-P4\n"
        "(JC8012P4A1C-I-W-Y1 / Panel JD9365 MIPI-DSI)"
    )
    run.bold = True
    run.font.size = Pt(13)

    meta = doc.add_paragraph()
    meta.alignment = WD_ALIGN_PARAGRAPH.CENTER
    meta.add_run(
        "Proyek: Mesin Isi Ulang Air / Insaf Kiosk\n"
        "Dokumen: Investigasi hardware & firmware tampilan\n"
        "Tanggal penyusunan: 4 Desember 2026\n"
        "Status modul P4: ditunda (bukti panel); sistem aktif digeser ke tablet + ESP32-S3"
    )

    heading("1. Ringkasan eksekutif")
    para(
        "Menurut kesaksian uji awal operator, modul Guition ESP32-P4 sudah terasa "
        "tidak normal dan panas sejak tahap paling sederhana: sketch Hello World yang "
        "hanya diuji lewat Serial Monitor — jauh sebelum UI LVGL/kiosk yang rumit. "
        "Ini penting: panas bukan baru muncul “karena LVGL saja”."
    )
    para(
        "Pada tahap lanjut, setelah flash firmware tampilan, layar sempat hitam, "
        "berkedip, lalu sebagian panel sangat panas hingga daya dicabut. Analisis "
        "teknis kemudian mengaitkan beban termal panel 10,1\" dengan backlight GPIO23 "
        "aktif-tinggi penuh, yang pada demo/vendor sering dinyalakan full ON, dan "
        "diperparah saat firmware crash-loop / MIPI belum terkunci serta uji "
        "framebuffer putih / PWM kedip."
    )
    para(
        "Kesimpulan yang diselaraskan dengan fakta awal: (1) ada indikasi kondisi "
        "abnormal/termal sejak awal (hardware, sisa firmware pabrik, atau backlight "
        "yang tidak dimatikan oleh sketch sederhana); (2) firmware tampilan yang "
        "belum stabil memperbesar risiko panas lokal. Setelah mitigasi "
        "backlight-off-until-ready, layar gelap saat crash-loop lebih aman secara "
        "termal, tetapi assert firmware belum tuntas. Proyek mengalihkan UI ke "
        "tablet Android + ESP32-S3."
    )

    heading("2. Objek uji dan spesifikasi")
    heading("2.1 Modul", 2)
    bullets(
        [
            "Modul: GUITION JC8012P4A1C-I-W-Y1",
            "MCU utama: ESP32-P4NRW32",
            "Radio companion: ESP32-C6-MINI-1U-N4 (di board)",
            "Panel: 10,1 inci kapasitif, resolusi 800 × 1280",
            "Controller panel: JD9365, antarmuka MIPI-DSI 2-lane",
            "Touch: GSL3680 (I2C)",
            "Memori: PSRAM in-package ~32 MB (HEX), Flash 16 MB",
            "Acuan vendor/demo: repositori sukesh-ak/JC8012P4A1-GUITION-ESP32-P4_ESP32-C6",
        ]
    )

    heading("2.2 Pin penting tampilan (sesuai pins_config vendor)", 2)
    bullets(
        [
            "LCD reset: GPIO27",
            "Backlight / LED: GPIO23 (aktif HIGH; vendor memakai full ON, bukan PWM)",
            "Touch SDA/SCL: GPIO7 / GPIO8",
            "Touch RST/INT: GPIO22 / GPIO21",
            "Daya MIPI DPHY: LDO internal channel 3 @ 2500 mV",
            "Framebuffer DPI RGB565: 800×1280×2 ≈ 2 MB (wajib dari SPIRAM/PSRAM)",
        ]
    )

    heading("2.3 Port USB di PC uji", 2)
    bullets(
        [
            "USB-TTL CH340C: biasanya COM15 (VID_1A86 / PID_7523) — stabil untuk flash dengan default-reset",
            "USB-Serial/JTAG native Espressif: VID_303A / PID_1001 (pernah COM14) — rawan hilang saat crash-loop + toggle DTR/RTS",
        ]
    )

    heading("3. Kronologi gejala yang diamati")
    numbered(
        [
            "Fase awal (sebelum UI kiosk): operator mengunggah/uji sketch sederhana Hello World dan memantau Serial Monitor. Modul sudah terasa tidak normal dan panas sejak tahap ini.",
            "Catatan: sketch Hello World tipikal tidak menyentuh GPIO backlight/MIPI. Jika area LCD tetap panas, kemungkinan backlight masih ON dari firmware sebelumnya/pabrik, GPIO23 tidak dipaksa OFF, atau ada isu daya/hardware bawaan modul.",
            "Fase lanjut: flash firmware tampilan (kiosk/LVGL). Layar hitam / tidak ada gambar, kemudian backlight menyala tanpa isi yang benar.",
            "Muncul kedipan saat eksperimen dimming backlight dengan LEDC PWM (~5 kHz, duty 80/255).",
            "Sebagian area LCD menjadi sangat panas; operator mencabut daya. Pertanyaan operator saat itu: apakah daya LED layar terlalu maksimal?",
            "Gejala visual lain: pusat putih / sisi hitam — dicurigai stres/kerusakan panel setelah panas.",
            "Setelah mitigasi (backlight OFF sampai ui_init + refresh), saat crash-loop layar tetap mati (gelap) — lebih aman termal.",
            "Rencana unggah demo resmi Guition/LVGL widgets untuk bukti kaca panel; jalur kiosk-P4 kemudian ditunda; produk aktif pindah ke tablet + ESP32-S3.",
        ]
    )

    heading("4. Analisis penyebab panas")
    heading("4.0 Fakta kunci dari uji awal (Hello World)", 2)
    para(
        "Operator menegaskan panas dan perilaku tidak normal sudah ada saat hanya "
        "Hello World + Serial Monitor. Implikasi analisis:"
    )
    bullets(
        [
            "Penyebab awal tidak bisa digantungkan hanya pada LVGL, DPI 80 MHz, atau crash assert kiosk.",
            "Sketch Hello World biasanya hanya Serial.begin / println: tidak menginisialisasi MIPI dan tidak mematikan backlight.",
            "Pada modul all-in-one Guition, backlight (GPIO23) atau sisa firmware pabrik bisa tetap menyalakan LED panel meski aplikasi user “kosong”.",
            "Kemungkinan paralel yang harus dipertimbangkan sejak awal: cacat/ketidaksesuaian hardware (panel, boost backlight, daya USB), firmware pabrik yang terhapus/tertimpa tanpa kontrol backlight, atau GPIO23 mengambang/aktif sehingga LED full.",
            "Panas di “bagian LCD” pada fase Hello World lebih mengarah ke jalur backlight/panel daripada inti CPU P4 saja (inti bisa hangat, tetapi “panas banget di area layar” khas LED strip / boost).",
        ]
    )

    heading("4.1 Mekanisme panas pada fase firmware tampilan (memperparah)", 2)
    para(
        "Backlight panel 10,1 inci dikontrol GPIO23 aktif-tinggi pada level penuh (100%). "
        "Demo vendor memang memakai full ON. Pada fase kiosk/LVGL, risiko termal naik tajam ketika:"
    )
    bullets(
        [
            "Firmware masuk crash-loop (reset berulang) sebelum atau selama inisialisasi MIPI/DPI selesai dengan benar.",
            "Backlight sudah atau tetap ON (full) selama loop tersebut.",
            "LED backlight / rangkaian boost terus menyala tanpa aliran video MIPI yang sehat → energi menjadi panas lokal.",
            "Jika driver JD9365 / link MIPI tidak lock, IC panel juga dapat ikut mengalami kondisi tidak normal.",
            "Uji putih penuh + backlight 100% menambah beban optik/termal maksimum.",
        ]
    )
    para(
        "Ringkas: fase Hello World menunjukkan masalah termal/abnormal sudah ada; "
        "fase firmware tampilan yang tidak stabil memperbesar dan mempercepat panas lokal di panel."
    )

    heading("4.2 Faktor pemicu firmware", 2)
    bullets(
        [
            "Tanpa PSRAM di heap allocator, esp_lcd_new_panel_dpi gagal (“no memory for frame buffer”) dan ESP_ERROR_CHECK dapat abort sebelum UI siap.",
            "Uji isi layar putih / show_color() yang memanggil draw_bitmap berulang cepat memicu “previous draw operation is not finished”, lalu Guru Meditation / Load access fault.",
            "Crash sesudah “psram init OK” dengan assert xQueueSemaphoreTake … (pxQueue) lalu rst:0xc (SW_CPU_RESET). Sempat terkait gpio_config backlight (initializer tidak lengkap); diperbaiki dengan gpio_config_t = {}, tetapi assert masih muncul — indikasi sisa bug init LCD/GPIO/ISR.",
            "Mismatch timing DPI: demo Guition lama ~60 MHz; header Espressif JD9365 modern ~80 MHz, vsync porch 12/30, format warna in/out RGB565. Timing salah memperbesar risiko link tidak stabil.",
            "PWM backlight (LEDC) membuat kesan berkedip dan tidak dipakai vendor; dikembalikan ke GPIO on/off. Full-on saat loop reboot berbahaya secara termal.",
        ]
    )

    heading("4.3 Faktor yang memperparah", 2)
    bullets(
        [
            "Framebuffer uji putih full-screen + backlight 100% = beban optik/termal tertinggi.",
            "Resolusi besar (800×1280 RGB565) menuntut bandwidth MIPI dan daya backlight tinggi dibanding panel SPI kecil.",
            "Crash-loop membuat kondisi buruk berulang tanpa kesempatan pendinginan.",
            "Port USB native yang hilang saat reset menyulitkan recovery; flash via CH340 lebih andal tetapi tidak mencegah panas jika backlight sudah ON.",
        ]
    )

    heading("5. Temuan teknis ringkas")
    heading("5.1 Bukti serial / perilaku", 2)
    bullets(
        [
            "Log: psram init berhasil, kemudian assert semaphore / SW_CPU_RESET berulang.",
            "Bin kiosk yang di-flash sempat ~1.041.040 byte (terkompresi ~523 KB) via COM15.",
            "Setelah backlight ditunda hingga setelah ui_init + lv_refr_now: saat crash-loop layar tetap gelap (relatif aman termal), konsisten dengan “sekarang mati”.",
        ]
    )

    heading("5.2 Perubahan mitigasi di sumber kiosk-p4", 2)
    bullets(
        [
            "begin() LCD: nyalakan LDO MIPI 2,5 V, konfigurasi GPIO backlight zero-init, paksa backlight OFF dulu.",
            "Jangan nyalakan backlight sebelum UI siap; di kiosk-p4.ino backlight ON hanya setelah ui_init() dan lv_refr_now(disp).",
            "Hapus / jangan panggil loop draw_bitmap ketat (show_color) dari setup.",
            "Sesuaikan makro DPI ke timing Espressif 80 MHz + porch 12/30 + lane_num = 2 + format RGB565 in/out.",
            "Touch begin() tidak lagi ESP_ERROR_CHECK keras (UI tetap jalan jika touch gagal).",
        ]
    )

    heading("5.3 Gejala kerusakan panel", 2)
    para(
        "Laporan visual “tengah putih, pinggir hitam” setelah kejadian panas mengarah pada kemungkinan "
        "stres backlight/area panel (atau driver), bukan hanya software. Pembuktian yang direncanakan: "
        "unggah demo resmi Guition LVGL widgets apa adanya. Jalur kiosk-P4 kemudian di-pause; produk "
        "aktif memakai tablet + ESP32-S3."
    )

    heading("6. Akar penyebab (root cause statement)")
    para(
        "Root cause awal (sesuai kesaksian uji Hello World): modul sudah abnormal/panas "
        "sebelum UI kompleks. Hipotesis paling selaras: jalur backlight/panel 10,1\" "
        "sudah berbeban (LED/boost ON atau hardware tidak sehat) bahkan saat sketch user "
        "hanya Serial Monitor dan tidak mengendalikan GPIO23/MIPI. Ini membuka kemungkinan "
        "sisa firmware pabrik, backlight default ON, atau cacat/ketidaksesuaian daya-panel "
        "sejak unit diuji pertama kali."
    )
    para(
        "Root cause yang memperparah (fase firmware tampilan): backlight full-on (GPIO23) "
        "tetap aktif saat inisialisasi MIPI/DPI gagal atau crash-loop, sehingga rangkaian "
        "backlight (dan berpotensi IC panel) menerima daya penuh tanpa sesi tampilan yang sehat, "
        "diperburuk uji putih penuh / kedip PWM."
    )
    para(
        "Root cause teknis crash-loop kiosk (terpisah dari panas awal): inisialisasi "
        "MIPI-DSI/DPI JD9365 + alokasi framebuffer/PSRAM + draw tidak aman → assert "
        "FreeRTOS queue/semaphore / fault memori — belum 100% ditutup saat jalur P4 ditunda."
    )

    heading("7. Dampak dan keputusan proyek")
    bullets(
        [
            "Risiko hardware: panas lokal dapat merusak backlight/panel; uji agresif (putih full + BL 100% + reboot loop) dihentikan.",
            "Keputusan arsitektur: UI kiosk dialihkan ke tablet Android (Mesin Air / Insaf); ESP32-S3 menangani flowmeter + katup via USB JSON 115200 tanpa Wi-Fi.",
            "Modul Guition ESP32-P4: status “paused for panel proof” — boleh dilanjutkan hanya dengan protokol aman.",
        ]
    )

    heading("8. Protokol uji aman jika P4 dilanjutkan")
    numbered(
        [
            "Selalu flash lewat port CH340 (COM yang stabil), bukan mengandalkan native USB saat chip crash-loop.",
            "Backlight default OFF; nyalakan hanya setelah init panel + frame pertama valid.",
            "Dimming: pakai tingkat bertahap (mis. 20% → 50% → 100%) setelah gambar stabil; jangan full-on saat debug crash.",
            "Jangan biarkan uji full-white lama pada backlight 100%.",
            "Pastikan PSRAM terinisialisasi dan masuk heap sebelum membuat panel DPI.",
            "Pakai timing DPI sesuai header Espressif JD9365 (jangan asumsi pinout Waveshare).",
            "Batasi waktu powered-on jika serial menunjukkan reset berulang; cabut daya jika area panel terasa panas.",
            "Validasi panel dengan demo vendor resmi sebelum firmware kiosk kustom.",
        ]
    )

    heading("9. Rekomendasi")
    bullets(
        [
            "Jangka pendek: tetap pakai tablet + ESP32-S3 untuk produksi/uji lapangan (flow, QRIS Insaf/Winpay, APK 1.3.1).",
            "Setiap sketch uji P4 (termasuk Hello World) sebaiknya secara eksplisit: pinMode(23, OUTPUT); digitalWrite(23, LOW); di awal setup — jangan biarkan backlight tidak terkendali.",
            "Jika Hello World + backlight OFF masih panas di area LCD: curigai hardware/daya (boost backlight, panel, supply USB) dan hentikan uji lama; pertimbangkan RMA/modul pengganti.",
            "Jika kembali ke Guition P4: prioritaskan stabilitas init + thermal guard backlight; baru port UI LVGL.",
            "Dokumentasikan pinout Guition secara ketat; jangan mencampur pinout board lain.",
        ]
    )

    heading("10. Lampiran referensi internal")
    bullets(
        [
            "Firmware kiosk: esp/kiosk-p4/kiosk-p4.ino, esp/kiosk-p4/src/lcd/jd9365_lcd.cpp",
            "Demo vendor (salinan kerja): .tools/guition-demo",
            "Catatan investigasi: crash-loop COM15, assert xQueueSemaphoreTake, backlight GPIO23, DPI 80 MHz / 2-lane",
            "Keputusan lanjutan: mesin-air ESP32-S3 USB-only + Android MesinAir.apk",
        ]
    )

    heading("11. Penutup")
    para(
        "Revisi penting berdasarkan klarifikasi operator: panas dan perilaku tidak normal "
        "sudah muncul sejak uji Hello World + Serial Monitor. Jadi laporan ini tidak lagi "
        "memosisikan LVGL/kiosk sebagai satu-satunya pemicu awal. Yang paling masuk akal: "
        "beban backlight/panel (atau hardware/daya modul) sudah bermasalah sejak awal, lalu "
        "firmware tampilan yang crash-loop + backlight penuh memperparah hingga sebagian "
        "layar sangat panas dan dicabut. Mitigasi backlight-off-until-ready mengurangi risiko "
        "termal pada fase debug berikutnya; jalur produk aktif digeser ke tablet + ESP32-S3."
    )
    para(
        "Dokumen ini disusun berdasarkan kesaksian uji awal operator, log serial/flash, "
        "kode sumber kiosk-p4, dan catatan investigasi proyek Insaf/Mesin Air."
    )

    out = Path(r"d:\home project\vending machine\Laporan-Panas-LCD-ESP32-P4-Guition-revisi.docx")
    try:
        doc.save(out)
    except PermissionError:
        out = Path(r"d:\home project\vending machine\Laporan-Panas-LCD-ESP32-P4-Guition-revisi2.docx")
        doc.save(out)
    print(f"Wrote {out} ({out.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
