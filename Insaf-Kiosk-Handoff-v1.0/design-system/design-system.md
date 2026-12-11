# Design System — Insaf Kiosk

Versi 1.0 · 16 Nov 2026. Turunan dari tampilan app.insaf.id (dashboard dan halaman login), disederhanakan
untuk layar sentuh portrait di mesin isi ulang air. Token mesin-baca: [tokens.css](tokens.css), [tokens.json](tokens.json).
Contoh penerapan di semua layar: [../index.html](../index.html).

## 1. Prinsip

1. **Satu layar, satu keputusan.** Setiap layar hanya meminta satu tindakan dari pelanggan.
2. **Angka paling besar.** Liter dan rupiah adalah informasi terpenting, jadi ukurannya paling besar di layar.
3. **Sentuh tanpa ragu.** Target sentuh minimal 10 mm. Tombol utama setinggi 82 px di layar 7".
4. **Warna punya arti tetap.** Biru = lanjut, hijau = mulai/berhasil, merah = berhenti, kuning = perhatian, gelap = mesin tidak bisa dipakai.
5. **Ramah LVGL.** Hanya warna solid, tanpa blur, tanpa efek kaca, tanpa bayangan berlapis. Gradien hanya di tombol utama dan logo, sehingga di LVGL bisa diganti warna `blue` solid.

## 2. Ukuran layar dan satuan

| Panel | Resolusi (portrait) | 1 cqw |
|---|---|---|
| 7" | 480 × 800 | 4,8 px |
| 10,1" | 800 × 1280 | 8 px |

- Semua ukuran ditulis dalam **cqw** (persen lebar layar), sehingga satu layout pas di dua panel.
- Untuk LVGL atau firmware: `px = cqw × lebar_layar / 100`, dibulatkan.
- Panel lain dengan rasio sama tinggal mengikuti rumus. Panel 1024×600 (rasio 0,59) perlu dicek ulang tata letaknya.

## 3. Warna

| Token | Hex | Asal Tailwind | Dipakai untuk |
|---|---|---|---|
| `blue` | `#2563eb` | blue-600 | Aksi utama, kata aksen di judul, progres |
| `indigo` | `#4338ca` | indigo-700 | Ujung gradien tombol utama dan logo |
| `navy` | `#0a4b8f` | — (landing) | Merek, materi iklan |
| `blue-50` / `blue-100` | `#eff6ff` / `#dbeafe` | | Kartu terpilih, cincin fokus |
| `ink` | `#1e293b` | slate-800 | Teks utama |
| `ink-2` | `#334155` | slate-700 | Teks tombol sekunder |
| `muted` | `#64748b` | slate-500 | Teks sekunder |
| `faint` | `#94a3b8` | slate-400 | Label kecil kapital |
| `line` | `#e2e8f0` | slate-200 | Border |
| `soft` | `#f1f5f9` | slate-100 | Latar isian dan catatan |
| `bg` | `#f8fafc` | slate-50 | Latar layar |
| `night` | `#0f172a` | slate-900 | Layar "Tidak tersedia" |
| `ok` | `#10b981` | emerald-500 | Mulai isi, tunai diterima, selesai |
| `warn` | `#f59e0b` | amber-500 | Offline, peringatan |
| `bad` | `#f43f5e` | rose-500 | Jeda, error |

Kontras teks: `ink` dan `ink-2` di atas `bg`/`card` lolos WCAG AA. `muted` lolos AA untuk teks ≥ 18 px (body di 7" = 18 px). `faint` hanya untuk label dekoratif, bukan informasi penting.

## 4. Tipografi

Font: **Plus Jakarta Sans** (dipakai di landing app.insaf.id), berat 600 dan 800. Untuk LVGL, konversi dua berat ini dengan `lv_font_conv`, cukup karakter Latin + angka + `Rp.,:/-×`.

| Peran | cqw | 7" | 10" | Gaya |
|---|---|---|---|---|
| Display (liter berjalan) | 15 | 72 px | 120 px | 800, angka tabular |
| Volume di kartu | 11 | 53 px | 88 px | 800, letter-spacing −0,05em |
| Total bayar | 8,5 | 41 px | 68 px | 800 |
| Judul layar (H1) | 8 | 38 px | 64 px | 800, −0,035em; kata kunci diwarnai `blue` |
| Brand | 5,6 | 27 px | 45 px | 800, kapital |
| Tombol | 4,6 | 22 px | 37 px | 800, kapital, +0,1em |
| Body | 3,8 | 18 px | 30 px | 600 |
| Kecil | 3,2 | 15 px | 26 px | 600 |
| Label | 2,7 | 13 px | 22 px | 800, kapital, +0,2em, warna `faint` |

Pola judul mengikuti dashboard app.insaf.id: dua bagian, bagian kedua berwarna biru. Contoh: "Mau isi **berapa liter?**"

## 5. Ruang, radius, target sentuh

| Token | cqw | 7" | 10" |
|---|---|---|---|
| Padding layar | 4 | 19 px | 32 px |
| Jarak antar blok | 3,2 | 15 px | 26 px |
| Radius kartu | 6 | 29 px | 48 px |
| Radius tombol | 5 | 24 px | 40 px |
| Tinggi tombol utama | 17 | 82 px | 136 px |
| Tinggi tombol sekunder | 13 | 62 px | 104 px |
| Target sentuh minimum | 11 | 53 px (≈ 10 mm) | 88 px |

## 6. Komponen

| Komponen | Anatomi | Varian / keadaan | Dipakai di |
|---|---|---|---|
| **Bar atas** | Logo (lingkaran gradien + tetes) · "INSAF AIR" · sub "ISI ULANG MANDIRI" · pill status di kanan | Status: Siap (titik hijau), Mengisi/Membilas (titik biru), Offline (kuning), Berhenti | Semua layar kecuali idle |
| **Tombol utama** | Ikon + teks kapital, tinggi 17cqw, gradien biru→indigo | `pri` (lanjut), `ok` hijau (mulai/terima), `stop` merah (jeda), `ghost` putih bergaris (batal/selesai) | Semua |
| **Tombol petugas** | Garis putus-putus, teks abu kapital | Hanya untuk aksi petugas, agar tidak tertekan pelanggan | "Bayar tunai ke petugas" |
| **Kartu paket** | Angka liter besar + satuan · nama paket · harga biru | Biasa, Lebar (paket terbesar, latar `blue-50`, tag "Paling laris") | Pilih jumlah |
| **Kartu ringkasan** | Label paket · total besar · pill metode | — | Bayar |
| **QR** | QR di kotak putih · "QRIS · Scan dengan aplikasi apa saja" · bar hitung mundur | Berjalan, hampir habis (< 60 dtk: bar merah) | Bayar QRIS |
| **Popup konfirmasi** | Layar redup 55% · kartu putih tengah · ikon · pertanyaan dengan nominal biru · 2 tombol (Tidak / Ya) | — | Konfirmasi tunai |
| **Cincin progres** | Lingkaran 10 px · nilai besar di tengah · label kecil | Bilas: hitung mundur detik. Isi: liter berjalan, gradien | Bilas berjalan, Mengisi |
| **Siklus** | Dua kotak "Bilas 1 / Bilas 2" + durasi | Menunggu, Berjalan (biru), Selesai (hijau) | Bilas |
| **Chip status** | Ikon centang + teks kapital kecil, latar `ok-50` | — | Setelah lunas, setelah bilas |
| **Catatan** | Ikon info + kalimat pendek, latar `soft` | — | Pilih jumlah, Bilas |
| **Langkah** | 3 garis horizontal, yang sudah dilalui biru | 1/3 Pilih · 2/3 Bayar · 3/3 Bilas/Isi | Alur transaksi |
| **Iklan layar penuh** | Gambar `cover` · gradasi gelap bawah · titik penanda · ajakan transparan berdenyut · titik status pojok | Tanpa iklan → layar merek default | Idle |
| **Nota** | Pratinjau 48 kolom monospace, tepi bawah bergerigi | — | Selesai |
| **Item menu** | Ikon kotak biru · judul + sub · nilai/status di kanan | Status hijau (ok) / merah (perlu tindakan) | Menu petugas |

## 7. Ikon

- Gaya: garis (mirip Lucide), stroke 2,5, ujung bulat, viewBox 24.
- File: `../assets/icons/*.svg`, warna default `#1e293b`. Ganti `stroke`/`fill` sesuai konteks.
- `logo-insaf.svg`: lingkaran gradien + tetes air (dari halaman login app.insaf.id).
- `logo-tetes.svg` dan `centang-putih.svg` berwarna putih, dipakai di atas latar berwarna.
- Untuk LVGL: konversi ke gambar A8 (alpha) ukuran 24/32/48 px, lalu warnai dengan `lv_obj_set_style_img_recolor`.

| File | Arti |
|---|---|
| `sentuh` | Ajakan sentuh layar |
| `kembali`, `panah-kanan` | Navigasi |
| `centang`, `centang-putih` | Berhasil |
| `mulai`, `jeda` | Mulai / jeda aliran air |
| `bilas` | Semprot bilas |
| `galon` | Ilustrasi paket galon |
| `tunai` | Pembayaran tunai |
| `printer`, `laporan` | Nota, rekap |
| `sinkron` | Antrean sinkron |
| `perawatan` | Menu teknisi |
| `pengguna`, `kunci`, `keluar` | Login petugas |
| `info`, `peringatan` | Catatan, peringatan |

## 8. Ilustrasi

Ilustrasi digambar datar dengan dua warna, `blue` dan `blue-100`/putih, plus abu `#cbd5e1` untuk alas:
- galon tegak di bawah keran (layar Letakkan wadah)
- galon terbalik di atas nozel bilas dengan semburan putus-putus (layar Bilas)

Tanpa bayangan dan tanpa gradien, agar mudah diubah ke bitmap LVGL.

## 9. Gerak

| Elemen | Gerak | Durasi |
|---|---|---|
| Ajakan idle, titik "menunggu pembayaran" | Berdenyut (opasitas 1 → 0,25) | 1,4–2,2 dtk, berulang |
| Pergantian iklan | Potong langsung atau geser | ± 8 dtk per gambar |
| Cincin progres | Bergerak mengikuti data sensor | Real-time |
| Perpindahan layar | Tanpa animasi (instan) | — |

Gerakan sengaja dibuat minimal supaya ringan di ESP32 dan tidak mengalihkan perhatian.

## 10. Bahasa

- Bahasa Indonesia sehari-hari dengan kalimat pendek. Untuk pelanggan pakai kata ganti "Anda".
- Tombol berupa kata kerja: "Mulai isi", "Mulai bilas", "Ya, sudah", "Batal".
- Angka memakai pemisah ribuan titik ("Rp 9.500") dan desimal koma ("12,4 L").
- Pesan error menyebut apa yang terjadi dan apa yang harus dilakukan, misalnya "Mesin sedang offline. Silakan bayar tunai ke petugas."
