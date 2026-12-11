# QRIS Payment Provider Adapter — kontrak integrasi

QRIS produksi belum boleh diaktifkan hanya dengan membuat payload EMVCo. P4 tidak boleh menyatakan pembayaran lunas berdasarkan QR dipindai, tombol ditekan, screenshot, atau teks dari pelanggan.

## Alur yang diwajibkan

1. P4 membuat order lokal berstatus `PENDING` dengan order ID unik, nominal, paket, dan target volume.
2. Backend membuat invoice/payment intent ke provider resmi dan mengembalikan payload QRIS serta ID pembayaran provider.
3. P4 menampilkan payload QR dari provider. QR dinamis EMVCo lokal hanya boleh dipakai bila provider/aturan acquiring secara eksplisit mengizinkan skema tersebut.
4. Provider mengirim webhook ke backend. Backend memverifikasi signature, merchant, nominal, currency IDR, status final, dan idempotency.
5. P4 meminta status pembayaran ke backend melalui kanal terautentikasi. Hanya respons backend yang sudah tervalidasi yang boleh mengubah status menjadi `PAID`.
6. Backend menolak callback duplikat, nominal berbeda, order tidak dikenal, pembayaran kedaluwarsa, dan status non-final.
7. P4 menyimpan referensi provider dan waktu verifikasi pada transaction journal sebelum mengizinkan proses mesin.

## Interface abstrak yang perlu disediakan backend

- `POST /api/v1/orders` — buat order/payment intent.
- `GET /api/v1/orders/{order_id}` — status order yang sudah diverifikasi.
- `POST /api/v1/device/heartbeat` — status perangkat (opsional).

Contoh respons status yang diharapkan:

```json
{
  "order_id":"P4-1A2B3C4D-1",
  "payment_id":"provider-payment-reference",
  "status":"PAID",
  "amount":9500,
  "currency":"IDR",
  "verified":true,
  "verified_at":"2026-12-06T06:00:00+07:00"
}
```

Contoh di atas hanya skema data, bukan endpoint/provider aktif. Implementasi produksi harus memakai TLS, autentikasi device, validasi sertifikat, proteksi replay, dan kredensial di backend (bukan ditanam di firmware).

## Status saat ini

`INSAF_QRIS_PROVIDER_ENABLED` tetap `0`. Tombol UI tidak dapat memvalidasi pembayaran. Pembayaran tunai yang dikonfirmasi petugas melalui sesi PIN lokal tetap menjadi satu-satunya metode pembayaran yang dapat membuka alur mesin pada build ini.
