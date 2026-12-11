# INSAF AIR — Advertising / Standby Media Design v1

## 1. Rekomendasi arsitektur

Gunakan **model hybrid: CMS/API untuk distribusi + cache lokal pada kiosk**. API bukan tempat layar mengambil gambar terus-menerus. API hanya dipakai untuk mengambil manifest/metadata dan mengunduh materi baru; saat standby, layar memutar materi yang sudah tersimpan lokal.

Alasan:
- Iklan tetap tampil ketika internet putus.
- Tidak ada buffering jaringan saat pelanggan berada di depan kiosk.
- Pengelola dapat mengganti materi dari satu dashboard untuk banyak kiosk.
- Kiosk tidak perlu menerima firmware baru setiap kali materi iklan berubah.

API adalah jalur sinkronisasi, sedangkan CMS/dashboard adalah tempat operator mengelola materi dan jadwal.

## 2. Alur update materi

1. Pengelola mengunggah materi ke CMS.
2. CMS memvalidasi ukuran, format, rasio, periode tayang, dan status persetujuan.
3. CMS menerbitkan manifest versi baru untuk `device_id` atau grup kiosk.
4. Kiosk memeriksa manifest secara berkala ketika jaringan tersedia.
5. Kiosk mengunduh file ke nama sementara, memeriksa ukuran dan SHA-256, lalu mengganti file aktif secara atomik.
6. Playlist baru baru diaktifkan setelah seluruh file wajib berhasil diunduh dan lolos validasi.
7. Jika unduhan gagal, playlist lama tetap dipakai. Jika tidak ada materi tersimpan, tampilkan layar standby default.

Jangan menghapus playlist aktif sebelum playlist pengganti terverifikasi. Batasi ukuran cache dan sediakan kebijakan retensi.

## 3. Cara update yang disarankan

Prioritas metode:
- **Utama — CMS/API HTTPS:** cocok untuk banyak kiosk atau lokasi berjauhan. Kiosk melakukan polling manifest, bukan menerima koneksi masuk dari internet.
- **Alternatif — portal lokal:** admin membuka halaman kiosk melalui jaringan lokal untuk unggah materi. Cocok untuk lokasi tanpa layanan cloud, jika modul jaringan dan keamanan sudah tersedia.
- **Recovery — USB/SD oleh teknisi:** berguna saat jaringan tidak tersedia. Hanya aktif setelah media fisik dan filesystem pada board dipastikan. Paket harus memiliki manifest dan checksum.

Untuk tahap awal satu kiosk, tidak perlu langsung membangun backend kompleks. Mulai dengan format paket iklan dan player/cache lokal; kemudian tambahkan API sebagai sumber distribusi ketika jaringan perangkat telah dipastikan.

## 4. Aturan playback

- Iklan hanya diputar pada mode standby/idle, ketika tidak ada transaksi aktif, dialog pembayaran, pengisian, atau error yang memerlukan perhatian.
- Ketika pelanggan menyentuh layar atau transaksi dimulai, hentikan/keluar dari playlist dan tampilkan UI transaksi.
- Setelah transaksi selesai dan kembali idle, mulai playlist dari awal atau dari materi berikutnya sesuai kebijakan.
- Sediakan tombol/area akses petugas yang tidak tertutup iklan.
- Jangan menampilkan iklan yang menghalangi tombol keselamatan, status mesin, instruksi pembayaran, atau informasi harga.
- Default durasi gambar: 8–15 detik per materi; dapat diatur pada playlist.
- Urutan dapat berupa sequential atau weighted rotation. Batasi frekuensi materi yang sama agar tidak terlalu sering.

## 5. Format media tahap awal

Tahap awal direkomendasikan **gambar statis JPEG/PNG** dengan ukuran kanvas portrait 800×1280 (atau rasio yang cocok dengan panel), dikompresi agar hemat penyimpanan. Sediakan safe area untuk logo/branding dan jangan menaruh teks penting terlalu dekat tepi.

Video/animasi jangan diaktifkan sebelum kemampuan decode, RAM/PSRAM, konsumsi daya, temperatur, dan kelancaran LVGL pada board aktual diuji. Bila video kelak dipakai, gunakan profil encoding yang dibatasi dan fallback ke gambar.

## 6. Manifest konseptual

Contoh payload (format final dapat disesuaikan saat backend dibuat):

```json
{
  "schema_version": 1,
  "playlist_id": "standby-ungaran-01",
  "revision": 12,
  "valid_from": "2026-12-01T00:00:00Z",
  "valid_until": "2027-01-01T00:00:00Z",
  "items": [
    {
      "id": "promo-air-001",
      "type": "image",
      "path": "media/promo-air-001.jpg",
      "sha256": "<64-hex-digest>",
      "size": 184320,
      "duration_seconds": 10,
      "enabled": true
    }
  ]
}
```

Manifest produksi harus ditandatangani server atau dilindungi autentikasi yang kuat. Jangan percaya hanya pada nama file, URL, atau checksum yang tidak terikat pada manifest tepercaya. Gunakan HTTPS dengan validasi sertifikat; jangan menonaktifkan TLS verification.

## 7. Backend/API konseptual

- `GET /api/v1/kiosks/{device_id}/ad-manifest` — manifest terbaru untuk kiosk.
- `GET /api/v1/ad-assets/{asset_id}` — file materi iklan.
- `POST /api/v1/kiosks/{device_id}/ad-sync-status` — status versi playlist dan hasil sinkronisasi (opsional).

Perangkat menggunakan identitas unik dan token/device credential yang dapat dicabut. Terapkan rate limit, ukuran maksimum, validasi MIME dan hash, serta rotasi kredensial. Jangan menanam secret global yang sama di semua perangkat.

## 8. Model data CMS

Entitas minimum: `AdAsset`, `Playlist`, `PlaylistItem`, `Device`, `DeviceGroup`, `CampaignSchedule`, `SyncLog`, `Approval`. Status materi: draft, pending_review, approved, scheduled, active, expired, rejected. Perubahan playlist harus memiliki revision dan audit log.

## 9. Hal yang belum boleh diasumsikan

- Belum dipastikan apakah P4 atau C3 akan menjadi client Wi-Fi/Ethernet untuk sinkronisasi.
- Belum dipastikan filesystem FAT partition 9 MB sudah dimount dan aman dipakai untuk cache.
- Belum dipastikan kemampuan decode video.
- Belum ada endpoint/backend iklan yang aktif.

Karena itu v15 hanya menetapkan arsitektur dan kontrak. Player dan sinkronisasi jaringan tidak diaktifkan sebelum jalur jaringan, filesystem, dan batas kapasitas perangkat diverifikasi.
