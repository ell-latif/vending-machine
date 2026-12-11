#include "ins_ad_storage_fs.h"

#if defined(ARDUINO)
#include <Arduino.h>
#include <FS.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <string.h>

namespace {
fs::FS *g_fs = nullptr;

bool safe_path(const char *path) {
  if (!path || path[0] != '/' || strstr(path, "..") != nullptr ||
      strchr(path, '\\') != nullptr || strlen(path) >= INS_AD_PATH_MAX + 16) {
    return false;
  }
  return true;
}

bool make_dirs_impl(const char *path, void *) {
  if (!g_fs || !safe_path(path)) return false;
  char current[INS_AD_PATH_MAX + 16]{};
  const size_t len = strlen(path);
  if (len >= sizeof(current)) return false;
  memcpy(current, path, len + 1);
  for (size_t i = 1; i <= len; ++i) {
    if (current[i] == '/' || current[i] == '\0') {
      const char saved = current[i];
      current[i] = '\0';
      if (current[1] != '\0' && !g_fs->exists(current) && !g_fs->mkdir(current))
        return false;
      current[i] = saved;
    }
  }
  return true;
}

bool file_size_impl(const char *path, uint32_t *size_out, void *) {
  if (!g_fs || !size_out || !safe_path(path)) return false;
  File f = g_fs->open(path, FILE_READ);
  if (!f || f.isDirectory()) { if (f) f.close(); return false; }
  const size_t n = f.size();
  f.close();
  if (n > UINT32_MAX) return false;
  *size_out = static_cast<uint32_t>(n);
  return true;
}

bool sha256_file_impl(const char *path, char hex_out[65], void *) {
  if (!g_fs || !hex_out || !safe_path(path)) return false;
  File f = g_fs->open(path, FILE_READ);
  if (!f || f.isDirectory()) { if (f) f.close(); return false; }
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  bool ok = (mbedtls_sha256_starts(&ctx, 0) == 0);
  uint8_t buffer[1024];
  while (ok && f.available()) {
    const int n = f.read(buffer, sizeof(buffer));
    if (n <= 0 || mbedtls_sha256_update(&ctx, buffer, static_cast<size_t>(n)) != 0)
      ok = false;
  }
  uint8_t digest[32]{};
  if (ok && mbedtls_sha256_finish(&ctx, digest) != 0) ok = false;
  mbedtls_sha256_free(&ctx);
  f.close();
  if (!ok) return false;
  static const char kHex[] = "0123456789abcdef";
  for (size_t i = 0; i < sizeof(digest); ++i) {
    hex_out[i * 2] = kHex[digest[i] >> 4];
    hex_out[i * 2 + 1] = kHex[digest[i] & 0x0f];
  }
  hex_out[64] = '\0';
  return true;
}

bool move_file_impl(const char *from, const char *to, void *) {
  if (!g_fs || !safe_path(from) || !safe_path(to) || g_fs->exists(to)) return false;
  return g_fs->rename(from, to);
}

bool remove_file_impl(const char *path, void *) {
  if (!g_fs || !safe_path(path)) return false;
  if (!g_fs->exists(path)) return true;
  return g_fs->remove(path);
}

/* FAT rename generally cannot replace an existing destination. Use a small
 * recoverable three-name protocol; keep .bak until the new file is installed.
 * On boot, caller may invoke ins_ad_storage_recover_atomic_files().
 */
bool write_atomic_impl(const char *path, const void *data, size_t size, void *) {
  if (!g_fs || !data || !safe_path(path)) return false;
  char tmp[INS_AD_PATH_MAX + 24]{};
  char bak[INS_AD_PATH_MAX + 24]{};
  if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) <= 0 ||
      snprintf(bak, sizeof(bak), "%s.bak", path) <= 0) return false;
  if (!safe_path(tmp) || !safe_path(bak)) return false;
  if (g_fs->exists(tmp) && !g_fs->remove(tmp)) return false;
  File f = g_fs->open(tmp, FILE_WRITE);
  if (!f) return false;
  const size_t written = f.write(static_cast<const uint8_t *>(data), size);
  f.flush();
  f.close();
  if (written != size) { g_fs->remove(tmp); return false; }

  const bool had_old = g_fs->exists(path);
  if (g_fs->exists(bak) && !g_fs->remove(bak)) { g_fs->remove(tmp); return false; }
  if (had_old && !g_fs->rename(path, bak)) { g_fs->remove(tmp); return false; }
  if (!g_fs->rename(tmp, path)) {
    if (had_old && g_fs->exists(bak)) g_fs->rename(bak, path);
    g_fs->remove(tmp);
    return false;
  }
  if (g_fs->exists(bak)) g_fs->remove(bak);
  return true;
}

bool read_file_impl(const char *path, void *data, size_t capacity,
                    size_t *size_out, void *) {
  if (!g_fs || !data || !size_out || !safe_path(path)) return false;
  File f = g_fs->open(path, FILE_READ);
  if (!f || f.isDirectory()) { if (f) f.close(); return false; }
  const size_t n = f.size();
  if (n > capacity) { f.close(); return false; }
  const size_t got = f.read(static_cast<uint8_t *>(data), n);
  f.close();
  if (got != n) return false;
  *size_out = n;
  return true;
}
} // namespace

extern "C" bool ins_ad_storage_recover_atomic_files(fs::FS *filesystem,
                                                        const char *path) {
  if (!filesystem || !safe_path(path)) return false;
  char tmp[INS_AD_PATH_MAX + 24]{};
  char bak[INS_AD_PATH_MAX + 24]{};
  if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) <= 0 ||
      snprintf(bak, sizeof(bak), "%s.bak", path) <= 0 ||
      !safe_path(tmp) || !safe_path(bak)) return false;

  /* Prefer a complete primary file. If it is absent, restore the previous
   * generation from .bak; an uncommitted .tmp is never promoted blindly. */
  if (!filesystem->exists(path) && filesystem->exists(bak)) {
    if (!filesystem->rename(bak, path)) return false;
  }
  if (filesystem->exists(tmp) && !filesystem->remove(tmp)) return false;
  if (filesystem->exists(bak) && !filesystem->remove(bak)) return false;
  return true;
}

extern "C" bool ins_ad_storage_bind_fs(fs::FS *filesystem,
                                        ins_ad_storage_ops_t *ops_out) {
  if (!filesystem || !ops_out) return false;
  g_fs = filesystem;
  *ops_out = ins_ad_storage_ops_t{
      file_size_impl, sha256_file_impl, make_dirs_impl, move_file_impl,
      remove_file_impl, write_atomic_impl, read_file_impl, nullptr};
  return true;
}

#endif /* ARDUINO */
