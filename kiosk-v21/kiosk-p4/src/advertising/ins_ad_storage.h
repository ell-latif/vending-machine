#pragma once
#include "ins_advertising.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Filesystem-independent contract. Board adapter must implement these operations
 * against the verified FATFS/LittleFS mount; no partition label is assumed here.
 */
typedef struct {
  bool (*file_size)(const char *path, uint32_t *size_out, void *ctx);
  bool (*sha256_file)(const char *path, char hex_out[65], void *ctx);
  bool (*make_dirs)(const char *path, void *ctx);
  bool (*move_file)(const char *from, const char *to, void *ctx);
  bool (*remove_file)(const char *path, void *ctx);
  /* Atomically replace one small metadata file (write temp + rename internally). */
  bool (*write_file_atomic)(const char *path, const void *data, size_t size, void *ctx);
  bool (*read_file)(const char *path, void *data, size_t capacity, size_t *size_out, void *ctx);
  void *ctx;
} ins_ad_storage_ops_t;

typedef enum {
  INS_AD_SYNC_OK=0,
  INS_AD_SYNC_ERR_ARGUMENT,
  INS_AD_SYNC_ERR_MANIFEST,
  INS_AD_SYNC_ERR_REVISION,
  INS_AD_SYNC_ERR_STORAGE,
  INS_AD_SYNC_ERR_MISSING,
  INS_AD_SYNC_ERR_SIZE,
  INS_AD_SYNC_ERR_HASH,
  INS_AD_SYNC_ERR_MOVE,
  INS_AD_SYNC_ERR_ACTIVATE
} ins_ad_sync_result_t;

/* Files must already be downloaded to /ads/.staging/<item-id>.part.
 * On success they are moved to immutable /ads/r<revision>/ paths and the
 * playlist is activated. The currently active playlist is not changed on error.
 */
ins_ad_sync_result_t ins_ad_cache_commit(const ins_ad_playlist_t *incoming,
                                          const ins_ad_storage_ops_t *ops,
                                          uint32_t current_revision);
/* Restore the last atomically persisted playlist and re-verify every enabled asset. */
ins_ad_sync_result_t ins_ad_restore_active(const ins_ad_storage_ops_t *ops,
                                            uint32_t minimum_revision);

#ifdef __cplusplus
}
#endif
