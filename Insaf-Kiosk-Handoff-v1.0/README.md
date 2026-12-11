# Paket Serah-Terima: Kiosk Vending Air Insaf

Versi 1.0 · 16 November 2026 · untuk developer aplikasi kiosk dan developer backend app.insaf.id.

## Mulai dari sini

| Urutan baca | File | Isi |
|---|---|---|
| 1 | [PRD.md](PRD.md) | Apa yang dibangun dan kenapa: tujuan, user story + kriteria penerimaan, di luar cakupan, metrik |
| 2 | [flowchart.html](flowchart.html) | Alur aplikasi lengkap. Buka di browser |
| 3 | [index.html](index.html) | Mockup 13 layar, portrait 7" (480×800) dan 10,1" (800×1280). Buka di browser |
| 4 | [SRS.md](SRS.md) | Spesifikasi teknis: state machine, I/O perangkat keras, protokol, data lokal, format nota, error, skenario uji |
| 5 | [api/api-contract.md](api/api-contract.md) | Kontrak setiap endpoint (request, response, error, contoh curl) |
| 6 | [api/openapi.yaml](api/openapi.yaml) | Kontrak yang sama dalam format OpenAPI 3 (buka di Swagger Editor / Postman) |
| 7 | [design-system/design-system.md](design-system/design-system.md) | Warna, tipografi, ukuran, komponen, ikon. Token: `tokens.css`, `tokens.json` |
| 8 | [kebutuhan-fitur.md](kebutuhan-fitur.md) | Keputusan pemilik dan pemetaan fitur dashboard ↔ data mesin |

## Isi folder

```
README.md               ← file ini
PRD.md · SRS.md · kebutuhan-fitur.md
index.html              mockup (butuh internet hanya untuk font Plus Jakarta Sans; tanpa internet memakai font sistem)
flowchart.html          flowchart (tanpa library eksternal selain font)
api/                    openapi.yaml, api-contract.md
design-system/          design-system.md, tokens.css, tokens.json
assets/icons/           21 ikon SVG (garis, stroke 2,5) + logo-insaf.svg
assets/iklan/           contoh materi iklan 9:16
```

## Keputusan yang sudah diambil pemilik

- Bayar tunai: popup "Uang Rp X sudah diterima?" (Ya/Tidak) oleh petugas, tanpa PIN.
- Bilas: SOP otomatis setelah lunas bila aktif di setting, gratis, dan tidak dicatat.
- Nota: cetak langsung ke printer Bluetooth. Nomor RCP + audit cetak/cetak ulang disimpan di app.insaf.id. Tidak ada login kedua.
- Login: hanya user yang ditugaskan ke mesin. Teknisi juga boleh.
- Undian: dinonaktifkan di v1.
- Heartbeat: ditambahkan. Batas liter service jadi alert di dashboard, tidak memblokir mesin.
- Offline: tetap berjualan tunai, cache lokal, sinkron otomatis.
- Idle: iklan layar penuh, diunduh dari server, dicek pembaruannya setiap hari.

## Yang masih harus diputuskan

1. **Platform perangkat keras** (SRS §2.3). Printer Bluetooth Classic hanya bisa dari ESP32 klasik atau Android, sedangkan panel 7"/10" butuh ESP32-S3/P4.
2. Konfirmasi bahwa timer `firtsTimeAktif` / `timeNonaktif` / `secondTimeAktif` = durasi bilas.
3. Format final nomor RCP.
4. Kebijakan bila pengisian gagal di tengah jalan.

## Prasyarat backend sebelum uji lapangan

Perubahan **US-B01 s.d. US-B08** di PRD (bilas setting, anti duplikat, batalkan order, heartbeat,
receipt/audit, alert service, harga dari server, keamanan API) harus sudah terpasang di app.insaf.id.
