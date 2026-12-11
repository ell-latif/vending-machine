<?php
declare(strict_types=1);

/**
 * Tiruan sebagian API Insaf untuk uji di kompak.fun.
 * QRIS tidak ada di sini: generate-qris dan CekPymentLokal tetap ke app.insaf.id.
 *
 *   POST /api/login
 *   GET  /api/profile
 *   GET  /api/CekInternet
 *   POST /api/logout
 *   GET  /api/GetLastValue?id_device=...
 */

header('Content-Type: application/json; charset=utf-8');

$config = require __DIR__ . '/paket.php';

function send(int $code, array $body): void
{
    http_response_code($code);
    echo json_encode($body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function path_name(): string
{
    $uri = parse_url($_SERVER['REQUEST_URI'] ?? '/', PHP_URL_PATH);
    $uri = is_string($uri) ? $uri : '/';
    $uri = preg_replace('#/index\.php#', '', $uri) ?? $uri;
    if (preg_match('#/api/?(.*)$#', $uri, $match) === 1) {
        return trim($match[1], '/');
    }
    return '';
}

function bearer(): string
{
    $header = $_SERVER['HTTP_AUTHORIZATION'] ?? $_SERVER['REDIRECT_HTTP_AUTHORIZATION'] ?? '';
    if (!is_string($header)) {
        return '';
    }
    if (preg_match('/Bearer\s+(\S+)/i', $header, $match) === 1) {
        return $match[1];
    }
    return '';
}

function require_token(array $config): void
{
    if (!hash_equals((string) $config['token'], bearer())) {
        send(401, ['message' => 'Unauthenticated.']);
    }
}

function json_body(): array
{
    $raw = file_get_contents('php://input');
    if (!is_string($raw) || $raw === '') {
        return [];
    }
    $data = json_decode($raw, true);
    return is_array($data) ? $data : [];
}

function user_public(array $config): array
{
    $user = $config['user'];
    return [
        'id' => $user['id'],
        'name' => $user['name'],
        'email' => $user['email'],
        'email_verified_at' => null,
        'role' => $user['role'],
        'created_at' => '2026-01-10T03:00:00.000000Z',
        'updated_at' => '2026-01-10T03:00:00.000000Z',
        'deleted_at' => null,
        'namaRole' => $user['namaRole'],
    ];
}

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
$path = path_name();

if ($path === 'login' && $method === 'POST') {
    $body = json_body();
    $email = isset($body['email']) ? (string) $body['email'] : '';
    $password = isset($body['password']) ? (string) $body['password'] : '';
    if (!hash_equals((string) $config['email'], $email) || !hash_equals((string) $config['password'], $password)) {
        send(401, ['message' => 'Login gagal']);
    }
    send(200, [
        'message' => 'Login berhasil',
        'access_token' => $config['token'],
        'token_type' => 'Bearer',
        'user' => user_public($config),
        'allowDevice' => [
            'id_device' => 'All',
            'status' => 'allow',
            'keterangan' => null,
        ],
    ]);
}

if ($path === 'logout' && $method === 'POST') {
    require_token($config);
    send(200, ['message' => 'Logout berhasil']);
}

if ($path === 'profile' && $method === 'GET') {
    require_token($config);
    $profile = user_public($config);
    $profile['allowDevice'] = [
        'id_device' => 'All',
        'status' => 'allow',
        'keterangan' => null,
    ];
    send(200, $profile);
}

if ($path === 'CekInternet' && $method === 'GET') {
    require_token($config);
    send(200, ['status' => 'sukses']);
}

if ($path === 'GetLastValue' && $method === 'GET') {
    require_token($config);
    $device = isset($_GET['id_device']) ? trim((string) $_GET['id_device']) : '';
    if ($device === '') {
        send(200, ['status' => 'error', 'message' => 'Ada parameter yang Kurang']);
    }
    $list = [];
    foreach ($config['volumes'] as $row) {
        $list[] = [
            'id' => $row['id'],
            'litter' => $row['litter'],
            'price' => $row['price'],
            'keterangan' => $row['keterangan'],
            'user_id' => $config['user']['id'],
            'created_at' => '2026-01-10 10:00:00',
        ];
    }
    send(200, [
        'status' => 'sukses',
        'message' => 'Sukse Ambil Data',
        'value' => [
            'id_device' => $device,
            'total_setpoint' => 0,
            'waktu_terakhir' => null,
            'jumlah_log' => 0,
            'firtsTimeAktif' => '5',
            'secondTimeAktif' => '5',
            'BatasVolume' => '5000',
            'timeNonaktif' => 3,
            'bilasAktif' => true,
        ],
        'ListVolume' => $list,
    ]);
}

if ($path === 'generate-qris' || $path === 'CekPymentLokal' || $path === 'cek-payment') {
    send(501, [
        'status' => 'error',
        'message' => 'QRIS tidak ditiru di kompak.fun. Pakai https://app.insaf.id/api.',
    ]);
}

send(404, ['status' => 'error', 'message' => 'Endpoint uji tidak ada.']);
