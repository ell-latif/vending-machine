# Kontrak Firmware ESP32-C3 untuk Insaf Air — v1

Dokumen ini menjadi spesifikasi yang harus diikuti firmware `mesin-c3`. Firmware P4 v8 menggunakan kontrak ini. Pin yang sudah tercatat di proyek dipertahankan:

| Fungsi | GPIO C3 |
|---|---:|
| UART RX dari P4 GPIO28 TX | 20 |
| UART TX ke P4 GPIO29 RX | 21 |
| Flowmeter | 4 |
| Valve | 5 |
| Stop input | 6 |
| LED status | 7 |

UART: 115200 baud, 8 data bit, no parity, 1 stop bit. Satu pesan JSON per baris, diakhiri `\n`.

## 1. Perintah dari P4 ke C3

### Status

```json
{"cmd":"status"}
```

### Mulai pengeluaran

```json
{"cmd":"dispense","ml":19000,"order":"P4-1A2B3C4D-1"}
```

Validasi C3 wajib: `ml` 1–100000; `order` 1–31 karakter `[A-Za-z0-9_-]`; valve hanya boleh aktif jika kondisi keselamatan terpenuhi dan state sebelumnya `idle`.

### Stop

```json
{"cmd":"stop"}
```

Stop harus mematikan output valve secepatnya, terlepas dari state aplikasi. Stop bukan perintah untuk melanjutkan otomatis.

## 2. Status dari C3 ke P4

Minimal kompatibel dengan format lama:

```json
{"state":"idle","ml":0,"msg":"","fw":"1.0.0-c3"}
{"state":"running","ml":1200,"msg":"","fw":"1.0.0-c3","order":"P4-1A2B3C4D-1"}
{"state":"done","ml":19000,"msg":"","fw":"1.0.0-c3","order":"P4-1A2B3C4D-1"}
{"state":"error","ml":1200,"msg":"flow timeout","fw":"1.0.0-c3","order":"P4-1A2B3C4D-1"}
```

`order` direkomendasikan dan harus di-echo untuk mengikat status ke transaksi. `ml` adalah volume pada segmen perintah `dispense` saat ini; saat P4 melakukan resume, P4 menambahkan volume segmen baru ke volume sebelum jeda. C3 mengirim `running` segera setelah perintah diterima dan output diaktifkan. C3 mengirim `done` hanya setelah target tercapai dan valve sudah OFF. C3 mengirim `error` setelah valve OFF dan kesalahan terdeteksi.

Status `idle` dikirim berkala (1 detik disarankan). Frame valid wajib memiliki `state`, `ml`, `msg`, dan `fw` (field `order` direkomendasikan). Nilai state hanya `idle`, `running`, `done`, `error`.

## 3. Aturan keselamatan wajib pada C3

1. Saat boot/reset, output valve/pompa harus OFF sebelum inisialisasi sensor atau UART.
2. Default state `idle`; jangan pernah memulihkan output ON dari NVS.
3. `dispense` hanya diterima ketika state `idle`, flowmeter sehat, emergency/stop input tidak aktif, dan parameter valid.
4. Duplikat `order` yang sama ketika state masih `running` harus diabaikan. Order yang sama boleh dipakai untuk segmen resume hanya setelah C3 menerima `stop`, mematikan output, kembali `idle`, dan P4 mengirim perintah segmen berikutnya. C3 tidak boleh memulai dua segmen bersamaan.
5. `stop`, sensor flow abnormal, timeout, watchdog, atau kehilangan kondisi keselamatan harus mematikan valve/pompa.
6. `done` hanya dikirim sesudah output dipastikan OFF.
7. Bila listrik padam saat pengisian, boot berikutnya harus tetap valve OFF dan melaporkan state `idle`/fault recovery; jangan melanjutkan transaksi otomatis.
8. Volume dihitung dari pulsa flowmeter dengan faktor kalibrasi yang ditentukan saat commissioning. Jangan menganggap faktor generik sebagai nilai final.
9. `ml` tidak boleh menurun selama satu segmen `running`.
10. Stop input fisik harus memiliki prioritas lebih tinggi daripada perintah UART.

## 4. Resume

P4 menghentikan segmen dengan `stop`. Setelah C3 melaporkan `idle`, P4 boleh mengirim perintah baru dengan `ml` sebesar sisa volume dan `order` yang sama. C3 memperlakukan ini sebagai segmen baru; `ml` pada status segmen dimulai dari nol. Jika C3 belum kembali `idle`, P4 tidak akan mengirim resume.

## 5. Timeout dan fail-safe

- P4 menunggu `running` maksimum 5 detik setelah perintah `dispense`.
- P4 menganggap link stale jika tidak menerima frame valid selama 5 detik.
- C3 harus memiliki timeout internal untuk flow tidak terdeteksi / laju di luar batas yang ditentukan saat kalibrasi.
- Ketika komunikasi putus, C3 sebaiknya tetap menyelesaikan batas keselamatan lokal; jangan mengandalkan P4 sebagai satu-satunya watchdog.

## 6. Uji penerimaan C3

- Boot tanpa P4: valve OFF.
- Perintah dispense tanpa kondisi idle: ditolak.
- Perintah dispense valid: satu kali `running`, volume naik monoton, lalu `done` dan valve OFF.
- Perintah identik berulang: tidak ada siklus kedua.
- Stop ketika running: valve OFF, state kembali idle/fault sesuai implementasi.
- Flowmeter terputus / tidak ada pulsa: valve OFF dan `error`.
- Restart ketika running: tidak ada auto-resume.
- Echo `order` sesuai order aktif.
