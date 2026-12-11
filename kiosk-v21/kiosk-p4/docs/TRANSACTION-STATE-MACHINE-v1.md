# Insaf Air — Transaction State Machine v1

## Status

| State | Makna | Terminal |
|---|---|---|
| `pending` | Order dibuat, pembayaran belum diverifikasi | Tidak |
| `paid` | Pembayaran telah diverifikasi oleh jalur yang diizinkan | Tidak |
| `dispensing` | Perintah pengisian telah dimulai | Tidak |
| `done` | C3 mengonfirmasi selesai dan volume target tercapai | Ya |
| `failed` | Order pending ditutup tanpa pembayaran terverifikasi | Ya |
| `refund_review` | Ada pembayaran/air yang perlu pemeriksaan petugas | Ya |

## Transisi yang diizinkan

- `pending → paid`
- `pending → failed` (pemulihan order pending saat boot)
- `paid → dispensing`
- `paid → refund_review`
- `dispensing → done`
- `dispensing → refund_review`
- State boleh diperbarui tanpa perubahan state untuk memperbarui volume/record.

Transisi dari `done`, `failed`, atau `refund_review` ke state lain ditolak oleh service. Penurunan `delivered_ml` dan perubahan `amount`, `target_ml`, atau `package_id` untuk order yang sama juga ditolak.

## Aturan penyelesaian mesin

1. P4 membuat order `pending`.
2. Pembayaran tunai hanya dapat dikonfirmasi oleh sesi petugas terautentikasi; QRIS tidak aktif sampai provider/backend diverifikasi.
3. Setelah pembayaran diverifikasi, order menjadi `paid`.
4. Sebelum perintah UART, P4 memeriksa status C3 `idle` yang masih segar.
5. Setelah perintah diterima dan proses dimulai, order menjadi `dispensing`.
6. `done` hanya boleh diberikan ketika C3 melaporkan `done` dan volume terukur mencapai target.
7. Stop manual, error, putus koneksi, atau hasil volume tidak sesuai target harus masuk `refund_review`.
8. Saat boot, `pending` menjadi `failed`; `paid` dan `dispensing` menjadi `refund_review`. Tidak ada dispense replay otomatis.

## Penyimpanan journal

Record v2 berisi magic `IATX`, versi, ukuran payload, payload transaksi, dan CRC32. Record lama v1 dibaca sebagai raw struct lalu dimigrasikan saat pembacaan. Record rusak tidak dianggap valid. Pemeriksaan journal saat boot hanya melaporkan integritas record aktif; tidak menggantikan backup/restore.
