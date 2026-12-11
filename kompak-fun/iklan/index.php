<?php
declare(strict_types=1);

session_start();

const SLOT_COUNT = 3;
const TARGET_W = 800;
const TARGET_H = 1280;
const MAX_BYTES = 1048576;

function password_value(): string
{
    $file = __DIR__ . '/rahasia.php';
    $value = is_file($file) ? include $file : '';
    return is_string($value) ? $value : '';
}

function h(string $value): string
{
    return htmlspecialchars($value, ENT_QUOTES, 'UTF-8');
}

function slot_name(int $index): string
{
    return sprintf('iklan-%02d.jpg', $index);
}

function slot_path(int $index): string
{
    return __DIR__ . '/' . slot_name($index);
}

function rewrite_list(): void
{
    $lines = ["# Daftar iklan kiosk. Jangan diedit tangan; halaman /iklan/ yang menulis berkas ini.", ''];
    for ($i = 1; $i <= SLOT_COUNT; $i++) {
        if (is_file(slot_path($i))) {
            $lines[] = '10 ' . slot_name($i);
        }
    }
    if (count($lines) === 2) {
        $lines[] = '# Belum ada gambar.';
    }
    $lines[] = '';
    file_put_contents(__DIR__ . '/daftar.txt', implode("\n", $lines), LOCK_EX);
}

function csrf_token(): string
{
    if (empty($_SESSION['csrf'])) {
        $_SESSION['csrf'] = bin2hex(random_bytes(16));
    }
    return $_SESSION['csrf'];
}

function csrf_ok(): bool
{
    $sent = $_POST['csrf'] ?? '';
    return is_string($sent) && isset($_SESSION['csrf']) && hash_equals($_SESSION['csrf'], $sent);
}

function fit_jpeg(string $tmp, string $dest, ?string &$error): bool
{
    $info = @getimagesize($tmp);
    if (!$info || ($info[2] ?? 0) !== IMAGETYPE_JPEG) {
        $error = 'Berkas harus JPEG.';
        return false;
    }
    if (!function_exists('imagecreatefromjpeg')) {
        if (filesize($tmp) > MAX_BYTES) {
            $error = 'Gambar lebih dari 1 MB dan server tidak bisa mengecilkannya.';
            return false;
        }
        return move_uploaded_file($tmp, $dest);
    }

    $src = @imagecreatefromjpeg($tmp);
    if (!$src) {
        $error = 'JPEG tidak bisa dibaca.';
        return false;
    }
    $sw = imagesx($src);
    $sh = imagesy($src);
    if ($sw < 1 || $sh < 1) {
        imagedestroy($src);
        $error = 'Ukuran gambar tidak valid.';
        return false;
    }

    $scale = max(TARGET_W / $sw, TARGET_H / $sh);
    $cropW = max(1, (int)round(TARGET_W / $scale));
    $cropH = max(1, (int)round(TARGET_H / $scale));
    $sx = (int)max(0, ($sw - $cropW) / 2);
    $sy = (int)max(0, ($sh - $cropH) / 2);

    $dst = imagecreatetruecolor(TARGET_W, TARGET_H);
    imagecopyresampled($dst, $src, 0, 0, $sx, $sy, TARGET_W, TARGET_H, $cropW, $cropH);
    imagedestroy($src);

    $tmpOut = $dest . '.tmp';
    $quality = 82;
    do {
        imagejpeg($dst, $tmpOut, $quality);
        $size = filesize($tmpOut) ?: 0;
        $quality -= 8;
    } while ($size > MAX_BYTES && $quality >= 50);
    imagedestroy($dst);

    if ($size < 32 || $size > MAX_BYTES) {
        @unlink($tmpOut);
        $error = 'Hasil gambar masih lebih dari 1 MB.';
        return false;
    }
    if (!rename($tmpOut, $dest)) {
        @unlink($tmpOut);
        $error = 'Gagal menyimpan gambar.';
        return false;
    }
    return true;
}

$notice = '';
$error = '';
$loggedIn = !empty($_SESSION['iklan_ok']);

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    if (!$loggedIn && isset($_POST['password'])) {
        $given = (string)$_POST['password'];
        $expected = password_value();
        if ($expected !== '' && hash_equals($expected, $given)) {
            session_regenerate_id(true);
            $_SESSION['iklan_ok'] = true;
            $loggedIn = true;
            $notice = 'Masuk.';
        } else {
            $error = 'Kata sandi salah.';
        }
    } elseif ($loggedIn && csrf_ok() && isset($_POST['logout'])) {
        $_SESSION = [];
        session_destroy();
        header('Location: /iklan/');
        exit;
    } elseif ($loggedIn && csrf_ok() && isset($_POST['save'])) {
        $changed = false;
        for ($i = 1; $i <= SLOT_COUNT; $i++) {
            if (!empty($_POST['hapus'][$i]) && is_file(slot_path($i))) {
                unlink(slot_path($i));
                $changed = true;
            }
            $file = $_FILES['gambar'] ?? null;
            $uploadError = (int)($file['error'][$i] ?? UPLOAD_ERR_NO_FILE);
            if ($uploadError === UPLOAD_ERR_NO_FILE) {
                continue;
            }
            if ($uploadError !== UPLOAD_ERR_OK) {
                $reason = match ($uploadError) {
                    UPLOAD_ERR_INI_SIZE, UPLOAD_ERR_FORM_SIZE => 'terlalu besar untuk batas server. Pilih JPEG di bawah 12 MB; halaman ini yang akan mengecilkannya.',
                    UPLOAD_ERR_PARTIAL => 'terputus di tengah jalan. Coba unggah lagi.',
                    UPLOAD_ERR_NO_TMP_DIR, UPLOAD_ERR_CANT_WRITE => 'server tidak bisa menulis berkas sementara.',
                    default => 'ditolak server (kode ' . $uploadError . ').',
                };
                $error = 'Gambar ' . $i . ' ' . $reason;
                break;
            }
            $tmp = $file['tmp_name'][$i] ?? '';
            $slotError = null;
            if (!is_string($tmp) || !fit_jpeg($tmp, slot_path($i), $slotError)) {
                $error = 'Gambar ' . $i . ': ' . ($slotError ?: 'gagal disimpan.');
                break;
            }
            $changed = true;
        }
        if ($error === '' && $changed) {
            rewrite_list();
            $notice = 'Daftar iklan diperbarui. Kiosk bisa mengunduhnya sekarang.';
        } elseif ($error === '' && !$changed) {
            $error = 'Belum ada gambar yang dipilih.';
        }
    } elseif ($loggedIn) {
        $error = 'Sesi habis. Muat ulang halaman, lalu simpan lagi.';
    }
}

$token = $loggedIn ? csrf_token() : '';
$slots = [];
for ($i = 1; $i <= SLOT_COUNT; $i++) {
    $path = slot_path($i);
    $slots[$i] = is_file($path) ? filemtime($path) : 0;
}
?>
<!DOCTYPE html>
<html lang="id">
  <head>
    <meta charset="utf-8" />
    <meta name="viewport" content="width=device-width, initial-scale=1" />
    <title>Iklan mesin air · KOMPAK</title>
    <link rel="stylesheet" href="/iklan/iklan.css" />
  </head>
  <body>
    <header class="bar">
      <p class="mark">KOMPAK</p>
      <p><a href="/">Kembali ke meja</a></p>
    </header>
    <main class="sheet">
      <section class="intro">
        <h1>Iklan mesin air.</h1>
        <p>
          Maksimal <?= (int)SLOT_COUNT ?> gambar. Yang keempat tidak disimpan.
          Setiap JPEG dipotong menjadi 800×1280. Kiosk mengambil
          <code>http://kompak.fun/iklan/daftar.txt</code>.
        </p>
      </section>

      <?php if ($notice !== ''): ?>
        <p class="banner ok"><?= h($notice) ?></p>
      <?php endif; ?>
      <?php if ($error !== ''): ?>
        <p class="banner bad"><?= h($error) ?></p>
      <?php endif; ?>

      <?php if (!$loggedIn): ?>
        <form class="panel" method="post">
          <label>
            Kata sandi
            <input type="password" name="password" autocomplete="current-password" required />
          </label>
          <button type="submit">Masuk</button>
        </form>
      <?php else: ?>
        <form class="panel" method="post" enctype="multipart/form-data">
          <input type="hidden" name="csrf" value="<?= h($token) ?>" />
          <?php for ($i = 1; $i <= SLOT_COUNT; $i++): ?>
            <fieldset>
              <legend>Gambar <?= $i ?></legend>
              <?php if ($slots[$i] > 0): ?>
                <img src="<?= h(slot_name($i)) ?>?v=<?= (int)$slots[$i] ?>" alt="Iklan <?= $i ?>" />
                <label class="check">
                  <input type="checkbox" name="hapus[<?= $i ?>]" value="1" />
                  Hapus gambar ini
                </label>
              <?php else: ?>
                <p class="empty">Masih kosong.</p>
              <?php endif; ?>
              <label>
                JPEG baru
                <input type="file" name="gambar[<?= $i ?>]" accept="image/jpeg,.jpg,.jpeg" />
              </label>
            </fieldset>
          <?php endfor; ?>
          <div class="actions">
            <button type="submit" name="save" value="1">Simpan ke daftar</button>
            <button type="submit" name="logout" value="1" class="ghost">Keluar</button>
          </div>
        </form>
      <?php endif; ?>
    </main>
  </body>
</html>
