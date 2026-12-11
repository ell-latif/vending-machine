<?php
declare(strict_types=1);

/* Salin berkas ini menjadi paket.php, lalu isi sandi uji. */
return [
    'email' => 'petugas@kompak.fun',
    'password' => 'ganti-sandi-uji',
    'token' => 'ganti-token-uji',
    'user' => [
        'id' => 7,
        'name' => 'Petugas Uji',
        'email' => 'petugas@kompak.fun',
        'role' => 1,
        'namaRole' => 'Pemilik',
    ],
    'volumes' => [
        ['id' => 1, 'litter' => 5, 'price' => 3000, 'keterangan' => 'Gelas 5 L'],
        ['id' => 2, 'litter' => 10, 'price' => 5000, 'keterangan' => 'Jerigen 10 L'],
        ['id' => 3, 'litter' => 19, 'price' => 8000, 'keterangan' => 'Galon 19 L'],
    ],
];
