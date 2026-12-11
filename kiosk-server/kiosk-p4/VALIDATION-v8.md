# Validasi v8

## Pemeriksaan yang berhasil

- `mesin_link.cpp` berhasil dikompilasi sebagai C++17 dengan stub Arduino dan opsi `-Wall -Wextra -Werror`.
- Uji host state machine UART berhasil: status idle → dispense diterima → double command ditolak → frame idle lama tidak menghapus state starting → running → done → idle siap lagi.
- Pemeriksaan alur UI: start pengisian dan resume memakai `mesin_is_ready()` dan memeriksa hasil pengiriman perintah.
- Status C3 yang malformed/unknown ditolak; `ml` wajib numerik dan dibatasi agar tidak overflow.
- Jika C3 menyatakan `done` sebelum volume target tercapai, transaksi masuk `REFUND_REVIEW`, bukan `DONE`.
- Jika volume target tercapai tetapi C3 masih menyatakan `running`, P4 mengirim stop dan menandai transaksi untuk pemeriksaan.
- Kontrak C3 diselaraskan dengan pin/protokol yang sudah tercatat di README sumber.
- QRIS tetap nonaktif; tidak ada klaim verifikasi pembayaran produksi.

## Belum dapat diklaim

- Belum compile dengan Arduino-ESP32 core dan board package ESP32-P4 target.
- Belum diuji pada unit JC8012P4A1 fisik.
- Belum diuji terhadap firmware ESP32-C3 karena source `mesin-c3` tidak ada pada arsip sumber yang tersedia.
- Belum ada backend/provider QRIS aktif.
- Belum dilakukan uji debit air, kalibrasi flowmeter, emergency stop, kebocoran, atau uji keselamatan listrik.

## Catatan kontrak

Build P4 v8 mengharapkan C3 mengirim `running` setelah menerima dispense dan `done` setelah output OFF. Field `order` direkomendasikan; P4 menerima frame lama tanpa `order`, tetapi bila C3 mengirim `order`, nilainya harus cocok dengan transaksi aktif.
