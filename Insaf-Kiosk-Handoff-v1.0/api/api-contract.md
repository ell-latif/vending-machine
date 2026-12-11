# Kontrak API kiosk vending Insaf

Disusun 2026-11-16 dari kode di repo ini (backend produksi `app.insaf.id`). Spesifikasi mesin:
[openapi.yaml](openapi.yaml). Rujukan langkah: [flowchart.html](../flowchart.html) · kebutuhan:
[kebutuhan-fitur.md](../kebutuhan-fitur.md).

Status:
- **existing**: sudah ada, tidak diubah.
- **modify**: sudah ada, perlu perubahan (bagian "Usulan").
- **new**: belum ada, usulan.

Untuk `existing`/`modify`, nama field, pesan, dan kode status disalin persis dari kode, termasuk salah eja.

## Ringkasan

| # | Method + path | Status | Langkah flowchart | Fungsi |
|---|---|---|---|---|
| 1 | `POST /login` | existing | 2.4–2.5 | Login petugas, token 30 hari |
| 2 | `POST /logout` | existing | bagian 8 (Ganti petugas) | Hapus token aktif |
| 3 | `GET /profile` | existing | 2.7–2.8, latar C | Profil + `allowDevice` (cek suspend) |
| 4 | `GET /CekInternet` | existing | 2.6, 3.3 | Ping + cek token |
| 5 | `GET /GetLastValue` | **modify** | 2.9, 3.8, latar C | Timer bilas, batas liter, ListVolume |
| 6 | `GET /GetIklan` | existing (bug format) | 2.9, latar D | Daftar file iklan |
| 7 | `GET /generate-qris` | **modify** | 3.4 | Buat order + QR Winpay |
| 8 | `GET /CekPymentLokal` | existing | 3.6 | Polling status order (DB lokal) |
| 9 | `GET /cek-payment` | existing | 3.6 (cadangan) | Tanya status langsung ke Winpay |
| 10 | `POST /PushLog2` | **modify** | 3.12 | Catat 1 transaksi |
| 11 | `POST /PushLogHistory` | **modify** | latar A | Batch antrean offline |
| 12 | `POST /kiosk/heartbeat` | **new** | latar B | Tanda hidup tiap 60 detik |
| 13 | `POST /kiosk/orders/{order_number}/cancel` | **new** | 3.6 | Batalkan order QR |
| 14 | `POST /kiosk/receipts` | **new** | 6.2, 6.8 | Batch nota (RCP) |
| 15 | `POST /kiosk/receipt-prints` | **new** | 6.8, bagian 8 | Batch audit cetak/cetak ulang |

Jumlah: 7 existing dipakai kiosk, 4 modify, 4 new. Ada 9 endpoint existing lain yang tidak dipakai kiosk (lihat bagian terakhir).

## Aturan umum

**Base URL:** `https://app.insaf.id/api`

**Header** (semua endpoint kecuali `/login`):

```
Authorization: Bearer <access_token>
Accept: application/json
Content-Type: application/json   (untuk POST)
```

- **`Accept: application/json` wajib.** Tanpa header ini, token yang tidak valid tidak menghasilkan 401 JSON. Laravel malah me-redirect ke halaman login web (route `login`, `routes/auth.php:15`).
- **401** untuk semua endpoint ber-auth: `{"message":"Unauthenticated."}`. Kiosk lalu kembali ke 2.4 (layar login).
- **Token**
  - Dibuat oleh `/login` dengan nama `android-token`, berlaku 30 hari.
  - Setiap request yang lolos auth memperpanjangnya menjadi 30 hari lagi bila sisanya < 29 hari, jadi ditulis paling sering sekali sehari (`AppServiceProvider.php:28-33`). Artinya token baru kedaluwarsa setelah 30 hari tanpa aktivitas.
  - Setiap login membuat token baru dan token lama tidak dicabut. Kiosk sebaiknya `logout` sebelum ganti petugas.
- **Status di body.** Banyak error lama dikirim dengan **HTTP 200** + `status: "error"` (GetLastValue, PushLog2). Kiosk harus membaca field `status`, bukan hanya kode HTTP.
- **Pesan validasi** per field mengikuti `APP_LOCALE` (default `en`, `config/app.php:81`). Contoh di dokumen ini memakai teks Inggris. Jangan cocokkan teksnya.
- **String kosong** diubah menjadi `null` oleh middleware Laravel. `?id_device=` sama dengan tidak dikirim.
- **Waktu.** Zona aplikasi Asia/Jakarta. `created_at`/`updated_at` dari model Eloquent tampil ISO 8601 UTC (`2026-11-16T02:00:00.000000Z`). Kolom lain tampil `Y-m-d H:i:s` WIB tanpa zona.
- **Nilai bayar di log2** (`motodePembayaran`): tunai = `OFFLINE`, QRIS = `QRIS|ONLINE`. Dashboard menghitung tunai hanya bila `LOWER(TRIM(motodePembayaran)) = 'offline'` (`ViewController.php:572`).

### Aturan kepemilikan device (wajib untuk semua `/kiosk/*`)

Setiap `id_device` di request (dan `id_device` milik order/receipt yang dirujuk) harus milik user pemilik token:

- role 1 atau 2 → boleh semua device (sama dengan `allowDevice: "All"` di login);
- role 3 atau 4 → `id_device` harus ada di `user_devices` dengan `user_id` = user token;
- selain itu → **403** `{"status":"error","message":"Device tidak terdaftar untuk akun ini"}`;
- `id_device` yang tidak ada di tabel `device` → **422** (`exists:device,id_device`).

Disarankan memakai satu helper/middleware yang sama, mengikuti pola query di `AuthController.php:54-64`. Endpoint lama (generate-qris, CekPymentLokal, PushLog2, PushLogHistory, GetLastValue) saat ini **tidak** memeriksa ini. Lihat "Hal yang perlu diperhatikan" di akhir.

---

## 1. POST /login — existing

**Tujuan:** login petugas, mendapat token Sanctum dan daftar device yang boleh dipakai.
**Kapan:** langkah 2.4 → 2.5 (dan saat ganti petugas). Hasil `allowDevice` dipakai di 2.8.
**Header:** `Accept: application/json`, `Content-Type: application/json`. Tanpa Authorization.
**Sumber:** `AuthController.php:45-110`

**Body**

| Field | Tipe | Wajib | Contoh |
|---|---|---|---|
| `email` | string | ya* | `petugas@insaf.id` |
| `password` | string | ya* | `rahasia123` |

\* Tidak ada aturan validasi. Field yang hilang langsung berakhir 401.

**200**

```json
{
  "message": "Login berhasil",
  "access_token": "12|Xk2pQ...",
  "token_type": "Bearer",
  "user": {"id":7,"name":"Budi","email":"petugas@insaf.id","email_verified_at":null,
           "role":4,"created_at":"2026-01-10T03:00:00.000000Z","updated_at":"...","deleted_at":null,
           "namaRole":"Operator"},
  "allowDevice": [
    {"id_device":"device001","status":"allow","keterangan":null},
    {"id_device":"device002","status":"suspend","keterangan":"Tunggakan sewa"}
  ]
}
```

**Gagal**

| HTTP | Body | Penyebab |
|---|---|---|
| 401 | `{"message":"Login gagal"}` | email tidak ada, user soft-deleted (`deleted_at` terisi), atau password salah |
| 403 | `{"message":"Login Gagal","ket":"Forbidden"}` | role bukan 1–4 |

**Catatan / jebakan**

- **Bentuk `allowDevice` berbeda per role.**
  - Role 1/2: satu **objek** `{"id_device":"All","status":"allow","keterangan":null}`.
  - Role 3/4: **array** (bisa `[]`).
  - Parser kiosk harus menangani keduanya.
- Login tetap **200** walau mesin ini suspend atau tidak ada di daftar. Kiosk sendiri yang menolak di 2.8 ("Akun tidak terdaftar di mesin ini" / layar "Tidak tersedia").
- `user` berisi semua kolom users kecuali `password`/`remember_token`, ditambah `namaRole`. Tipe kolom `role` tidak terlihat di migrasi. Bandingkan sebagai angka setelah parse.

```bash
curl -X POST https://app.insaf.id/api/login \
  -H 'Accept: application/json' -H 'Content-Type: application/json' \
  -d '{"email":"petugas@insaf.id","password":"rahasia123"}'
```

## 2. POST /logout — existing

**Tujuan:** menghapus token yang sedang dipakai.
**Kapan:** menu petugas → "Ganti petugas" (bagian 8), lalu kembali ke 2.4.
**Sumber:** `AuthController.php:112-116`

- **200:** `{"message":"Logout berhasil"}`
- **401:** `{"message":"Unauthenticated."}`

Catatan: bila offline, hapus token lokal saja. Token di server tetap hidup sampai 30 hari tanpa aktivitas.

```bash
curl -X POST https://app.insaf.id/api/logout -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 3. GET /profile — existing

**Tujuan:** profil user token + `allowDevice` terbaru, untuk cek suspend.
**Kapan:**
- 2.7 → 2.8 saat mesin menyala dengan token tersimpan;
- proses latar C (tiap 15 menit saat idle).

**Sumber:** `AuthController.php:118-168`

**200:** atribut user di **level akar** (bukan dibungkus `user`) + `namaRole` + `allowDevice`:

```json
{"id":7,"name":"Budi","email":"petugas@insaf.id","email_verified_at":null,"role":4,
 "created_at":"2026-01-10T03:00:00.000000Z","updated_at":"...","deleted_at":null,"namaRole":"Operator",
 "allowDevice":[{"id_device":"device001","status":"allow","keterangan":null}]}
```

**Gagal**

| HTTP | Body |
|---|---|
| 401 | `{"message":"Unauthenticated."}` |
| 403 | `{"message":"Login Gagal","ket":"Forbidden"}` (role bukan 1–4) |

**Jebakan**
- `allowDevice` objek vs array, sama seperti di `/login`.
- `/profile` tidak memeriksa `deleted_at`. User yang dihapus di dashboard tetap lolos selama tokennya hidup. Kiosk sebaiknya menganggap `deleted_at != null` sebagai logout.

```bash
curl https://app.insaf.id/api/profile -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 4. GET /CekInternet — existing

**Tujuan:** memastikan server terjangkau dan token masih valid.
**Kapan:** 2.6 dan 3.3 ("Mesin online?").
**Sumber:** `AndroidController.php:14-17`

- **200:** `{"status":"sukses"}`
- **401:** `{"message":"Unauthenticated."}` (artinya online, tetapi token mati → ke 2.4)

Catatan: tidak mencatat apa pun. Status online di dashboard akan memakai `/kiosk/heartbeat`.

```bash
curl https://app.insaf.id/api/CekInternet -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 5. GET /GetLastValue — modify

**Tujuan:** konfigurasi mesin (timer bilas, batas liter service, akumulasi liter) dan menu paket `ListVolume`.
**Kapan:**
- 2.9 setelah login;
- proses latar C (tiap 15 menit saat idle);
- nilainya dipakai di 3.2 (kartu paket) dan 3.8 (bilas aktif?).

**Sumber:** `AndroidController.php:31-86`

**Query**

| Param | Tipe | Wajib | Contoh |
|---|---|---|---|
| `id_device` | string | ya | `device001` |

**200 sukses**

```json
{
  "status": "sukses",
  "message": "Sukse Ambil Data",
  "value": {
    "id_device": "device001",
    "total_setpoint": 1240,
    "waktu_terakhir": "2026-11-16 08:41:12",
    "jumlah_log": 98,
    "firtsTimeAktif": "5",
    "secondTimeAktif": "5",
    "BatasVolume": "5000",
    "timeNonaktif": 3,
    "bilasAktif": true
  },
  "ListVolume": [
    {"id":1,"litter":19,"price":5000,"keterangan":"Galon 19 L","user_id":1,"created_at":"2026-01-10 10:00:00"}
  ]
}
```

**Arti field `value`**

| Field | Arti |
|---|---|
| `firtsTimeAktif` | Durasi bilas sesi 1 (detik). Salah eja asli. `'-'` bila tidak ada baris settings. |
| `secondTimeAktif` | Durasi bilas sesi 2 (detik). `'-'` bila tidak ada baris settings. |
| `BatasVolume` | `settings.litterSetpoint`. Integer `0` bila tidak ada baris settings. |
| `total_setpoint` | Σ `log2.totalLitter` sejak service terakhir (`log_service.reset = '1'`). |
| `waktu_terakhir` | `max(log2.waktu)`, `null` bila belum ada log. |

**Asal data**
- Setting diambil dari baris `settings.id_device` = mesin, atau baris `all` bila mesin tidak punya baris sendiri.
- `ListVolume` = **seluruh** tabel `listvolume` (global), urut `litter` naik.

**Gagal**

| HTTP | Body |
|---|---|
| **200** | `{"status":"error","message":"Ada parameter yang Kurang"}` (id_device kosong) |
| 401 | `{"message":"Unauthenticated."}` |

**Tipe angka (jebakan)**
- Tidak ada migrasi untuk `settings`/`listvolume` di repo.
- Dashboard memvalidasi `firstTimeAktif`/`secondTimeAktif`/`litterSetpoint` sebagai **string** (`ViewController.php:1211-1229`), jadi kemungkinan besar kolomnya varchar dan dikirim sebagai string (`"5"`).
- `litter`/`price` divalidasi integer (`ProfileController.php:235-236`), tetapi tipe kolomnya tidak terlihat.
- Kiosk wajib menerima string **atau** angka dan mem-parse. `'-'` → anggap 0.

**Catatan lain**
- `id_device` tidak dicek keberadaan maupun kepemilikannya. Device yang tidak dikenal tetap mendapat `sukses` dengan setting `all`.
- `total_setpoint`/`BatasVolume` tidak dipakai kiosk untuk memblokir penjualan (alert hanya di dashboard).

**Usulan perubahan (modify)**

| Field baru di `value` | Tipe | Aturan |
|---|---|---|
| `timeNonaktif` | integer (detik) | Jeda antar sesi bilas (langkah 5.3). Baca dari `settings` dengan fallback baris `all` seperti field lain. **Catatan:** kolom `timeNonaktif` pasti ada di tabel `device` (`AndroidController.php:156`), tetapi keberadaannya di `settings` belum terlihat di kode. Tambahkan kolom bila belum ada. |
| `bilasAktif` | boolean | Sakelar eksplisit. Kiosk menjalankan bilas (3.8 → 3.9) **hanya bila `bilasAktif === true` DAN `firtsTimeAktif > 0`**. Sesi 2 dilewati bila `secondTimeAktif = 0`. Kolom baru `settings.bilasAktif`. |

Kirim keduanya sebagai angka/boolean asli (cast di server), bukan string. Klien lama yang tidak mengenal field ini tidak terganggu.

```bash
curl 'https://app.insaf.id/api/GetLastValue?id_device=device001' \
  -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 6. GET /GetIklan — existing (bug format)

**Tujuan:** daftar file iklan global untuk layar idle layar penuh.
**Kapan:**
- 2.9 (saat login);
- proses latar D (sekali sehari).

**Sumber:** `AndroidController.php:416-428`

**200** (persis di kabel):

```json
{"status":"sukses","result":"data berhasil dimasukkan ke database",
 "AdsList":["\"iklan\\/1731740000_a1b2c3.jpg\"","\"iklan\\/1731740100_d4e5f6.png\""]}
```

**Gagal**

| HTTP | Body |
|---|---|
| 401 | `{"message":"Unauthenticated."}` |
| 500 | error standar Laravel, bila baris `settings` dengan `id_device = 'all'` tidak ada |

**Bug format item `"iklan\/x.jpg"`**
- Dashboard menyimpan `settings.iklan` dengan `json_encode` (`ViewController.php:1271`), jadi isinya `["iklan\/a.jpg","iklan\/b.png"]`.
- GetIklan hanya membuang `[`, `]`, `'` dan spasi, lalu memecah per koma (`AndroidController.php:420-421`).
- Akibatnya tiap item (setelah JSON respons di-decode) adalah string **`"iklan\/a.jpg"` lengkap dengan kutip ganda dan backslash**.
- Kiosk harus membuang `"` dan `\` → `iklan/a.jpg`.
- Bila belum ada iklan, `AdsList` = `[""]` (satu string kosong). Abaikan item kosong.
- Pesan `result` salah konteks; abaikan.

**Unduh file:** `https://app.insaf.id/assesst/img/<item bersih>` (mis. `.../assesst/img/iklan/a.jpg`). Pola URL ini sama dengan yang dipakai dashboard (`asset('assesst/img/...')`, `listdevice.blade.php:70`), tetapi belum diverifikasi ke server.

Saran perbaikan server (opsional, tidak wajib untuk kiosk): kembalikan `json_decode($iklan, true)`. Kiosk tetap aman bila langkah bersih-bersihnya tidak mengubah string yang sudah bersih.

```bash
curl https://app.insaf.id/api/GetIklan -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 7. GET /generate-qris — modify

**Tujuan:** membuat order `pending` dan QR dinamis Winpay (berlaku **7 menit**).
**Kapan:**
- langkah 3.4, setelah pelanggan memilih paket dan mesin online;
- gagal → perlakukan seperti offline (3.3, tunai saja).

**Sumber:** `WinpayController.php:38-175`

**Query (sekarang)**

| Param | Tipe | Wajib | Aturan dari kode |
|---|---|---|---|
| `totalPrice` | angka | ya | Ditolak bila kosong atau `< 100` (pesan menyebut 1000, kode memakai 100, baris 45). Non-angka → `number_format` error 500. |
| `id_device` | string | ya | Hanya cek tidak kosong. Dipakai mencari sub-merchant. |
| `user_id` | integer | ya | Hanya cek tidak kosong. Disimpan ke `orders.user_id`. |

Urutan pengecekan: `totalPrice` → `id_device` → `user_id`.

**200**

```json
{
  "status": "sukses",
  "http_code": 200,
  "data": { "...jawaban Winpay apa adanya...": "",
            "qrContent": "000201...", "referenceNo": "45584",
            "additionalInfo": {"contractId": "ci7f...", "expiredAt": "2026-11-16T09:07:00+07:00"} },
  "order": {
    "order_number": "INV-1731740000", "contractId": "ci7f...", "id_device": "device001",
    "user_id": "7", "amount": "10000.00", "amount_payment": null, "payment_status": "pending",
    "qr_content": "000201...", "qr_url": null, "expiredAt": "2026-11-16 09:07:00",
    "winpay_reference": "45584", "updated_at": "2026-11-16T02:00:00.000000Z",
    "created_at": "2026-11-16T02:00:00.000000Z", "id": 321
  }
}
```

Simpan `order.order_number` dan `order.contractId` untuk 3.6, PushLog2 (`orderID`/`contractID`), dan pembatalan.

**Gagal**

| HTTP | Body |
|---|---|
| 400 | `{"status":"ERROR","message":"Harga tidak boleh kurang dari 1000"}` |
| 400 | `{"status":"ERROR","message":"ID Device tidak boleh kosong"}` |
| 400 | `{"status":"ERROR","message":"User ID tidak boleh kosong"}` |
| 401 | `{"message":"Unauthenticated."}` |
| 500 | `{"error":"<pesan cURL>"}` (Winpay tak terjangkau) |
| = kode Winpay (≠200) | `{"status":"ERROR","http_code":<kode>,"response_raw":"<body mentah Winpay>"}`. Kode HTTP Winpay diteruskan apa adanya (baris 145-151). |
| 500 | error Laravel bila Winpay 200 tetapi tanpa `additionalInfo.expiredAt` (baris 165) |

**Jebakan**
- **QR fallback hardcode.**
  - Bila Winpay tidak mengirim `qrContent`, `order.qr_content` diisi QR statis hardcode milik merchant lain (`WinpayController.php:163`).
  - Kiosk harus menampilkan QR dari **`data.qrContent`**. Bila kosong, perlakukan sebagai gagal (jangan tampilkan `order.qr_content`).
- **`order_number` bisa bentrok.** Nilainya `"INV-" + unix detik` (baris 101), jadi dua mesin yang generate di detik yang sama bisa mendapat nomor sama.
- **Bentuk nilai di `order`.**
  - `amount` berupa string `"10000.00"` (cast decimal:2).
  - `user_id` adalah gema string dari query.
  - `expiredAt` berupa `Y-m-d H:i:s` tanpa zona. Untuk hitung mundur, lebih aman memakai 7 menit sejak respons diterima.
- **Merchant tujuan.** Sub-merchant dicari dari `device.id_submerchant`, lalu dari `user_devices` pemilik. Bila tidak ada, `subMerchantId` tidak dikirim ke Winpay (baris 67-71, 103-105) sehingga dana masuk ke merchant induk.
- Method GET padahal membuat data. Jangan di-retry otomatis karena setiap panggilan membuat order baru.

**Usulan perubahan (modify)**

| Param baru | Tipe | Wajib | Aturan |
|---|---|---|---|
| `id_volume` | integer | ya (kiosk) | `exists:listvolume,id` |
| `qty` | integer | ya bila `id_volume` dikirim | `>= 1` |
| `totalPrice` | angka | opsional (deprecated) | Hanya cek silang |

Aturan server:
1. Bila `id_volume` ada, harga = `listvolume.price × qty`, dihitung server. Nilai ini yang dikirim ke Winpay dan disimpan ke `orders.amount`.
2. Bila `totalPrice` juga dikirim dan ≠ harga server → **422** `{"status":"ERROR","message":"totalPrice tidak cocok dengan harga server","expected_total":10000}`.
3. `id_volume`/`qty` tidak valid → **422** `{"status":"ERROR","message":"Validasi gagal","errors":{"id_volume":["The selected id volume is invalid."]}}`.
4. Tanpa `id_volume` → perilaku lama (sementara, untuk tablet lama). Jadwalkan penghapusan setelah semua mesin memakai kiosk.
5. Simpan `orders.id_volume` dan `orders.qty` (kolom baru); keduanya ikut di `order` respons.
6. Disarankan juga menerapkan aturan kepemilikan device (403) dan memakai user token sebagai `user_id`.

```bash
curl 'https://app.insaf.id/api/generate-qris?id_device=device001&user_id=7&id_volume=1&qty=2&totalPrice=10000' \
  -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 8. GET /CekPymentLokal — existing

**Tujuan:** membaca status order dari database server. Status diperbarui oleh callback Winpay.
**Kapan:** langkah 3.6, polling tiap 3 detik sampai `success` atau 7 menit habis.
**Sumber:** `WinpayController.php:489-513`

**Query:** `order_number` (string, wajib), mis. `INV-1731740000`. Nama endpoint memang salah eja (`Pyment`).

**200**

```json
{"status":"sukses","data":{"order_number":"INV-1731740000","amount":"10000.00",
 "qr_content":"000201...","qr_url":null,"payment_status":"success",
 "created_at":"2026-11-16T02:00:00.000000Z","expiredAt":"2026-11-16 09:07:00"}}
```

`payment_status`:
- `pending` → teruskan polling;
- `success` → lunas, lanjut 3.7;
- `failed` → callback Winpay mengirim status selain `00`; perlakukan seperti batal;
- `cancelled` → hanya setelah endpoint 13 ada.

**Gagal**

| HTTP | Body |
|---|---|
| 400 | `{"status":"error","message":"Order number is required"}` |
| 401 | `{"message":"Unauthenticated."}` |
| 404 | `{"status":"error","message":"Order not found"}` |

Catatan: tidak ada cek kepemilikan order. Token mana pun bisa membaca order mana pun.

```bash
curl 'https://app.insaf.id/api/CekPymentLokal?order_number=INV-1731740000' \
  -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 9. GET /cek-payment — existing

**Tujuan:** bertanya langsung ke Winpay (qr-mpm-query). Ini cadangan bila callback terlambat, mis. setelah hitung mundur hampir habis atau sebelum membatalkan.
**Kapan:** 3.6 (bagian 4), bukan untuk polling rutin.
**Sumber:** `WinpayController.php:177-250`

**Query**

| Param | Tipe | Wajib | Isi |
|---|---|---|---|
| `ReferenceNo` | string | ya | `order_number` (INV-…) |
| `contractId` | string | ya | dari generate-qris |

**Respons**

| HTTP | Body |
|---|---|
| **200 selalu** (walau Winpay error) | `{"http_code":<kode Winpay>,"data":<body Winpay ter-decode atau null>}` |
| 400 | `{"status":"ERROR","message":"ReferenceNo atau contractId tidak boleh kosong"}` |
| 401 | `{"message":"Unauthenticated."}` |
| 500 | `{"error":"<pesan cURL>"}` |

**Jebakan**
- Endpoint ini **tidak memperbarui** `orders`. Isi `data` tidak dibentuk server, jadi field Winpay tidak dijamin.
- Bila kiosk menyimpulkan lunas dari sini, `orders` di dashboard tetap `pending` sampai callback datang.
- Gunakan hanya untuk keputusan "jangan batalkan dulu".

```bash
curl 'https://app.insaf.id/api/cek-payment?ReferenceNo=INV-1731740000&contractId=ci7f...' \
  -H 'Accept: application/json' -H "Authorization: Bearer $TOKEN"
```

## 10. POST /PushLog2 — modify

**Tujuan:** mencatat satu transaksi selesai ke `log2`. Dashboard, analitik, history, service, dan InsafPrint membaca tabel ini.
**Kapan:**
- langkah 3.12, tepat setelah 3.11 (simpan ke antrean lokal);
- gagal/offline → item tetap di antrean, dikirim proses latar A lewat PushLogHistory.

**Sumber:** `AndroidController.php:229-280`

**Body**

| Field | Tipe | Wajib | Aturan kode / isi |
|---|---|---|---|
| `id_device` | string | ya | `required\|max:255\|exists:device,id_device` |
| `user_id` | integer | ya | `required\|exists:users,id`. Petugas login. |
| `totalLitter` | angka | ya | `required` saja (tanpa cek tipe). Total liter. |
| `totalGalon` | integer | ya | `required` saja. Jumlah galon. |
| `totalHarga` | integer | ya | `required` saja. Rupiah. |
| `orderID` | string\|null | tidak | → `log2.order_number`. Isi untuk QRIS. |
| `contractID` | string\|null | tidak | → `log2.contractId`. Isi untuk QRIS. |
| `paymentMethod` | string\|null | tidak | → `log2.motodePembayaran` (salah eja asli). Kosong → `QRIS\|ONLINE`. **Tunai wajib `OFFLINE`.** |
| `client_txn_id` | uuid | usulan | Lihat bawah. |

**Respons**

| HTTP | Body |
|---|---|
| 200 | `{"status":"sukses","message":"Data berhasil diinput"}` |
| **200** | `{"status":"error","message":"Gagal Input Ke database"}` (insert mengembalikan false; praktis jarang terjadi, error DB biasanya 500) |
| 401 | `{"message":"Unauthenticated."}` |
| 422 | `{"status":"error","message":"Validasi gagal","errors":{"id_device":["The selected id device is invalid."]}}` |

**Jebakan**
- `log2.waktu` = **jam server saat request diterima** (`now()`, baris 266), bukan waktu transaksi. Transaksi yang tertunda harus dikirim lewat PushLogHistory (yang membawa `waktu`), jangan lewat PushLog2.
- `totalLitter` harus sesuai `listvolume.litter × qty`. Analitik per ukuran mencocokkan liter dengan `listvolume.litter` (`ViewController.php:616`).

**Usulan perubahan (modify)**
- `client_txn_id` (UUID v4, dibuat kiosk di 3.11, unik per transaksi).
  - Kolom baru `log2.client_txn_id`, unik, nullable (untuk tablet lama).
  - Kiosk wajib mengirimnya.
- Bila `client_txn_id` sudah ada di `log2` → **200** `{"status":"duplicate","message":"Transaksi sudah tercatat","client_txn_id":"<uuid>"}`, tanpa insert.
- Kiosk memperlakukan `duplicate` sama dengan `sukses` (hapus dari antrean).
- `client_txn_id` yang sama dipakai bila transaksi itu nanti dikirim ulang lewat PushLogHistory. Kasus pentingnya: PushLog2 sukses di server tetapi respons hilang karena timeout.

```bash
curl -X POST https://app.insaf.id/api/PushLog2 \
  -H 'Accept: application/json' -H 'Content-Type: application/json' -H "Authorization: Bearer $TOKEN" \
  -d '{"client_txn_id":"9b0e4c1a-2f6d-4c3b-8e7a-5d1f2a3b4c5d","id_device":"device001","user_id":7,
       "totalLitter":19,"totalGalon":1,"totalHarga":5000,"orderID":null,"contractID":null,"paymentMethod":"OFFLINE"}'
```

## 11. POST /PushLogHistory — modify

**Tujuan:** mengirim batch transaksi dari antrean lokal (offline / gagal kirim) dengan waktu asli dari mesin.
**Kapan:** proses latar A: tiap 30 detik + saat online kembali; backoff 30 detik → 5 menit.
**Sumber:** `AndroidController.php:282-311`

**Body:** **array JSON di level akar** (bukan objek).

| Field per item | Tipe | Wajib sekarang | Isi |
|---|---|---|---|
| `id_device` | string | ya (tanpa cek exists) | |
| `id_user` | integer | ya | **`id_user`, bukan `user_id`** seperti PushLog2 |
| `totalLitter` | angka | ya | |
| `totalGalon` | integer | ya | |
| `totalHarga` | integer | ya | |
| `waktu` | string | ya | Disimpan apa adanya ke `log2.waktu`. Kirim `Y-m-d H:i:s` WIB. Format ISO dengan `T`/zona belum tentu diterima kolom DB (tidak diverifikasi). |
| `paymentMethod` | string | tidak (default **`OFFLINE`**) | Default ini **berbeda** dengan PushLog2 (`QRIS\|ONLINE`) |
| `orderID` | string\|null | tidak | → `order_number` |
| `contractID` | string\|null | tidak | → `contractId` |

**Respons sekarang**

| HTTP | Body |
|---|---|
| 200 | `{"status":"sukses","jumlah_data":3,"message":"Log berhasil disimpan"}` |
| 401 | `{"message":"Unauthenticated."}` |
| 422 | `{"message":"Data kosong"}` (body kosong) |
| 500 | Item tanpa salah satu field wajib (Undefined array key), atau error DB. **Seluruh batch gagal** (satu insert massal). |

**Jebakan**
- Tidak ada validasi dan **tidak ada dedup**. Kiriman ulang menggandakan transaksi di dashboard.
- Jangan pakai sebelum usulan dedup terpasang di server.

**Usulan perubahan (modify)**
1. **Bentuk body tetap** array akar (kompatibel).
2. **Validasi per item** (`*.field`):
   - semua field di tabel atas;
   - **`paymentMethod` wajib**, `in:OFFLINE,QRIS|ONLINE`;
   - `client_txn_id` wajib, uuid;
   - `id_device` `exists:device,id_device`;
   - `id_user` `exists:users,id`.
   - Gagal → **422** `{"status":"error","message":"Validasi gagal","errors":{"0.paymentMethod":["The 0.paymentMethod field is required."]}}`. Kunci = `<index>.<field>`.
3. **Dedup:**
   - item yang `client_txn_id`-nya sudah ada di `log2`, atau muncul dua kali di batch yang sama, tidak di-insert;
   - item tersebut dicantumkan di `duplicate`;
   - `jumlah_data` = baris yang benar-benar di-insert.
4. Respons:
   - ada yang tersimpan: `{"status":"sukses","jumlah_data":2,"duplicate":["9b0e..."],"message":"Log berhasil disimpan"}`
   - semua duplikat: `{"status":"duplicate","jumlah_data":0,"duplicate":["9b0e..."],"message":"Semua transaksi sudah tercatat"}`
   - Kiosk menghapus dari antrean semua item yang terkirim, baik tersimpan maupun duplikat.
5. Bungkus insert dalam transaksi DB agar batch tetap atomik.

```bash
curl -X POST https://app.insaf.id/api/PushLogHistory \
  -H 'Accept: application/json' -H 'Content-Type: application/json' -H "Authorization: Bearer $TOKEN" \
  -d '[{"client_txn_id":"9b0e4c1a-2f6d-4c3b-8e7a-5d1f2a3b4c5d","id_device":"device001","id_user":7,
        "totalLitter":19,"totalGalon":1,"totalHarga":5000,"paymentMethod":"OFFLINE",
        "orderID":null,"contractID":null,"waktu":"2026-11-16 08:15:02"}]'
```

---

Endpoint baru di bawah memakai prefix `/kiosk`, auth Sanctum, **aturan kepemilikan device**, dan bentuk error 422 yang sama dengan PushLog2: `{"status":"error","message":"Validasi gagal","errors":{...}}`.

## 12. POST /kiosk/heartbeat — new

**Tujuan:** menandai mesin hidup. Dashboard memakai `device.last_seen` untuk status online, menggantikan aturan "ada transaksi < 12 jam".
**Kapan:** proses latar B, tiap **60 detik** selama aplikasi berjalan (juga saat idle). Gagal → abaikan, coba di siklus berikutnya.

**Body**

| Field | Tipe | Wajib | Contoh |
|---|---|---|---|
| `id_device` | string | ya | `device001` |
| `app_version` | string (≤50) | ya | `1.0.0+12` |
| `operator_user_id` | integer\|null | tidak | `7` (null bila belum ada yang login) |
| `printer_status` | enum `connected\|disconnected\|paper_out\|unknown` | ya | `connected` |
| `queue_pending` | integer ≥ 0 | ya | `0` |
| `sent_at` | ISO 8601 | ya | `2026-11-16T09:00:00+07:00` |

**Perilaku server**
- `device.last_seen = now()` (jam server, **bukan** `sent_at`) dan `device.app_version` (kolom baru).
- Menyimpan `printer_status`/`queue_pending` bersifat opsional, tetapi berguna untuk alert dashboard.

**Respons**

| HTTP | Body |
|---|---|
| 200 | `{"status":"ok","server_time":"2026-11-16T09:00:01+07:00"}` |
| 401 | `{"message":"Unauthenticated."}` |
| 403 | `{"status":"error","message":"Device tidak terdaftar untuk akun ini"}` |
| 422 | bentuk Validasi gagal |

Catatan: `server_time` dipakai kiosk untuk mendeteksi jam mesin yang melenceng. Tanggal di nomor RCP bergantung pada jam mesin.

```bash
curl -X POST https://app.insaf.id/api/kiosk/heartbeat \
  -H 'Accept: application/json' -H 'Content-Type: application/json' -H "Authorization: Bearer $TOKEN" \
  -d '{"id_device":"device001","app_version":"1.0.0+12","operator_user_id":7,"printer_status":"connected","queue_pending":0,"sent_at":"2026-11-16T09:00:00+07:00"}'
```

## 13. POST /kiosk/orders/{order_number}/cancel — new

**Tujuan:** menutup order QR yang tidak dibayar, agar tidak tertinggal `pending` di halaman Transaksi.
**Kapan:** langkah 3.6:
- pelanggan tekan Batal (`user_cancel`);
- hitung mundur 7 menit habis (`timeout`);
- pembeli beralih tunai (`switch_cash`), setelah petugas menekan "Ya" di popup.

**Path:** `order_number`, mis. `INV-1731740000`.

**Body**

| Field | Tipe | Wajib | Isi |
|---|---|---|---|
| `contractId` | string | ya | dari generate-qris |
| `reason` | enum `user_cancel\|timeout\|switch_cash` | ya | |

**Perilaku server**
- Cari order dengan `order_number` + `contractId`. `orders.id_device` harus milik user token.
- `pending` atau `failed` → set `payment_status = 'cancelled'`, simpan `reason` (kolom baru), lalu 200.
- Sudah `cancelled` → 200 lagi (idempoten).

**Respons**

| HTTP | Body | Tindakan kiosk |
|---|---|---|
| 200 | `{"status":"ok","payment_status":"cancelled"}` | lanjut sesuai alasan (3.2 atau tunai 3.7) |
| 401 | `{"message":"Unauthenticated."}` | ke 2.4 |
| 404 | `{"status":"error","message":"Order not found"}` | tidak ada / contractId salah / bukan milik device user. Lanjutkan alur batal secara lokal. |
| **409** | `{"status":"error","message":"Order sudah lunas","payment_status":"success"}` | **Perlakukan sebagai lunas QRIS** → 3.7 dengan metode QRIS. Pada `switch_cash`, jangan terima uang tunai. |
| 422 | bentuk Validasi gagal | |

**Jebakan**
- **Callback tetap menimpa status.** Callback Winpay saat ini menimpa status tanpa melihat nilai lama (`WinpayController.php:340-348`). Bila pelanggan tetap membayar QR setelah order dibatalkan, order berubah menjadi `success`.
  - Server sebaiknya menandai kasus ini (mis. `paid_after_cancel`) untuk refund/rekonsiliasi.
  - Kode tidak memanggil API pembatalan QR di Winpay. QR tetap bisa dibayar sampai `validityPeriod` habis.
- **Dashboard perlu diperbarui.** Ringkasan di dashboard hanya menghitung `success`/`pending`/`failed` (`ViewController.php:880-883`), jadi status `cancelled` perlu ditambahkan ke ringkasan dan filter.
- **Offline:** simpan permintaan batal di antrean dan kirim ulang. Respons 404/409 saat kirim ulang ditangani seperti di tabel.

```bash
curl -X POST https://app.insaf.id/api/kiosk/orders/INV-1731740000/cancel \
  -H 'Accept: application/json' -H 'Content-Type: application/json' -H "Authorization: Bearer $TOKEN" \
  -d '{"contractId":"ci7f3a9c2e-xxxx","reason":"switch_cash"}'
```

## 14. POST /kiosk/receipts — new

**Tujuan:** menyimpan nota yang dibuat di mesin ke app.insaf.id. Nomor RCP dibuat lokal agar tetap bisa dicetak saat offline.
**Kapan:**
- nomor dibuat di 6.2;
- nota masuk antrean lokal dan dikirim proses latar (bersama/sebelum audit 6.8).

**Body:** `{"receipts":[ ... ]}`, 1–100 item.

| Field | Tipe | Wajib | Aturan |
|---|---|---|---|
| `client_txn_id` | uuid | ya | sama dengan transaksi log2-nya |
| `receipt_number` | string | ya | `RCP-YYYYMMDD-<id_device>-NNNN`. NNNN = urut harian per mesin. Segmen `<id_device>` harus = `id_device`. |
| `id_device` | string | ya | aturan kepemilikan |
| `order_number` | string\|null | wajib bila QRIS | INV-… |
| `operator_user_id` | integer | ya | `exists:users,id` |
| `issued_at` | ISO 8601 | ya | |
| `payment_method` | enum `QRIS\|TUNAI` | ya | Label nota. Padanan log2: `TUNAI` ↔ `OFFLINE`, `QRIS` ↔ `QRIS\|ONLINE`. |
| `items[]` | array ≥1 | ya | `{name: string (listvolume.keterangan), qty: int ≥1, price: int ≥0 (harga satuan)}` |
| `total` | integer | ya | harus = Σ `qty × price`, bila tidak → 422 |

**Perilaku server**
- Idempoten per `receipt_number`: nomor yang sudah ada tidak ditimpa dan masuk `duplicate`. Bila isinya berbeda, catat di log server untuk diperiksa.
- Satu item dengan device asing → 403 untuk seluruh batch.
- Skema tabel bisa meniru `insafprint_receipts` agar nanti bisa disatukan (kebutuhan-fitur §4).

**Respons**

| HTTP | Body |
|---|---|
| 200 | `{"saved":["RCP-20261116-device001-0007"],"duplicate":[]}` |
| 401 | `{"message":"Unauthenticated."}` |
| 403 | `{"status":"error","message":"Device tidak terdaftar untuk akun ini"}` |
| 422 | bentuk Validasi gagal, kunci mis. `receipts.0.total` |

Kiosk menghapus dari antrean semua yang ada di `saved` dan `duplicate`.

```bash
curl -X POST https://app.insaf.id/api/kiosk/receipts \
  -H 'Accept: application/json' -H 'Content-Type: application/json' -H "Authorization: Bearer $TOKEN" \
  -d '{"receipts":[{"client_txn_id":"3f1c2b9e-8a41-4d7e-9c55-0b6f0d2a7e11","receipt_number":"RCP-20261116-device001-0007",
       "id_device":"device001","order_number":"INV-1731740000","operator_user_id":7,"issued_at":"2026-11-16T09:03:10+07:00",
       "payment_method":"QRIS","items":[{"name":"Galon 19 L","qty":2,"price":5000}],"total":10000}]}'
```

## 15. POST /kiosk/receipt-prints — new

**Tujuan:** audit setiap cetak dan cetak ulang nota.
**Kapan:**
- langkah 6.8 setelah printer selesai (6.6–6.7);
- menu petugas "Cetak ulang nota" → `action: reprint`;
- dikirim dari antrean lokal.

**Body:** `{"prints":[ ... ]}`, 1–100 item.

| Field | Tipe | Wajib | Aturan |
|---|---|---|---|
| `receipt_number` | string | ya | harus sudah ada di server (kirim `/kiosk/receipts` dulu), bila belum → 422 |
| `action` | enum `print\|reprint` | ya | |
| `printed_at` | ISO 8601 | ya | |
| `user_id` | integer | ya | petugas yang menekan cetak, `exists:users,id` |
| `printer_name` | string | tidak | mis. `RPP02N` |

**Perilaku server**
- Aturan kepemilikan memakai `id_device` milik receipt.
- Dedup usulan pada (`receipt_number`, `action`, `printed_at`). Duplikat dilewati dan tidak dihitung, sehingga kiriman ulang aman.

**Respons**

| HTTP | Body |
|---|---|
| 200 | `{"saved":1}` |
| 401 | `{"message":"Unauthenticated."}` |
| 403 | `{"status":"error","message":"Device tidak terdaftar untuk akun ini"}` |
| 422 | bentuk Validasi gagal, mis. `{"errors":{"prints.0.receipt_number":["The selected prints.0.receipt_number is invalid."]}}` |

Urutan sinkron: kirim receipts lebih dulu. Bila prints mendapat 422 karena receipt belum ada, tunda sampai receipt terkirim.

```bash
curl -X POST https://app.insaf.id/api/kiosk/receipt-prints \
  -H 'Accept: application/json' -H 'Content-Type: application/json' -H "Authorization: Bearer $TOKEN" \
  -d '{"prints":[{"receipt_number":"RCP-20261116-device001-0007","action":"print","printed_at":"2026-11-16T09:03:15+07:00","user_id":7,"printer_name":"RPP02N"}]}'
```

---

## Endpoint yang TIDAK dipakai kiosk

| Endpoint | Auth | Keterangan |
|---|---|---|
| `PUT /UpdateLog` | Sanctum | Tabel `log` lama (v1). Kiosk tidak memakai. |
| `POST /PushLog` | Sanctum | Tabel `log` lama (v1). Kiosk memakai PushLog2. |
| `PUT /UpdateDevice` | Sanctum | Mengubah nama/timer di tabel `device` tanpa cek kepemilikan. Bukan fungsi kiosk. |
| `GET /CekNumberUndian` | Sanctum | Undian **dinonaktifkan**. |
| `POST /InsertLogUndian` | Sanctum | Undian **dinonaktifkan**. |
| `POST /DaftarUndian` | **tanpa auth** | Undian dinonaktifkan. Menyimpan KTP/telepon tanpa auth; pertimbangkan dimatikan. |
| `POST /callback-payment/v1.0/qr/qr-mpm-notify` | tanda tangan RSA Winpay | Callback server-ke-server. `latestTransactionStatus = "00"` → `success`, lainnya → `failed`. |
| `POST /callback-submerchant` | **tanpa auth/tanda tangan** | Callback aktivasi sub-merchant. Siapa pun bisa mengaktifkan sub-merchant. |
| `GET /tes-callback` | **tanpa auth** | **BERBAHAYA, harus dihapus.** Membuat callback "lunas" palsu bertanda tangan sah (amount 60000.00) untuk `orderNumber`+`contractId` apa pun (`WinpayController.php:415-487`). |

## Hal yang perlu diperhatikan / belum pasti

1. **Tipe kolom tidak terlihat.** Tidak ada migrasi untuk `settings`, `listvolume`, `log2`, `device`, `orders`, `user_devices`, `deviceSuspend`. Tipe angka di respons (string vs number) disimpulkan dari aturan validasi dashboard (`ViewController.php:1211-1229`, `ProfileController.php:235-236`). Kiosk harus toleran.
2. **Kolom `settings.timeNonaktif`** belum terlihat di kode. Yang terlihat hanya `device.timeNonaktif` (`AndroidController.php:156`). GetLastValue membaca dari `settings`, sedangkan UpdateDevice menulis ke `device`, jadi ada dua sumber timer.
3. **Arti timer = durasi bilas** masih dugaan (kebutuhan-fitur §3, konfirmasi ke teknisi).
4. **Format `log2.waktu`** yang diterima DB untuk PushLogHistory belum diverifikasi. Pakai `Y-m-d H:i:s`.
5. **Field jawaban Winpay** (`data` di generate-qris/cek-payment) tidak dibentuk server. Hanya `qrContent`, `qrUrl`, `referenceNo`, `additionalInfo.contractId`, `additionalInfo.expiredAt` yang dibaca kode (`WinpayController.php:157-166`).
6. **`generateSignature` saat private key hilang** mengembalikan objek respons, bukan string (`WinpayController.php:519-524`). Perilaku request ke Winpay dalam kasus itu tidak terdefinisi.
7. **Endpoint lama tanpa cek kepemilikan.** generate-qris, CekPymentLokal, cek-payment, PushLog2, PushLogHistory, GetLastValue menerima `id_device`/`user_id`/`order_number` milik siapa pun. Disarankan menerapkan aturan kepemilikan device juga di sana setelah tablet lama pensiun.
