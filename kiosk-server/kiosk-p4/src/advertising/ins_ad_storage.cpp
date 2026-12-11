#include "ins_ad_storage.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static bool ops_valid(const ins_ad_storage_ops_t *o) {
  return o && o->file_size && o->sha256_file && o->make_dirs &&
         o->move_file && o->remove_file && o->write_file_atomic && o->read_file;
}

static uint32_t crc32_bytes(const uint8_t *data, size_t size) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ (0xEDB88320UL & (uint32_t)-(int32_t)(crc & 1U));
  }
  return ~crc;
}

static const uint32_t kManifestMagic = 0x494E5341UL; /* INSA */
static const uint16_t kManifestVersion = 1;
struct PersistedManifest {
  uint32_t magic;
  uint16_t version;
  uint16_t payload_size;
  uint32_t crc32;
  ins_ad_playlist_t playlist;
};
static bool hash_equal(const char *a, const char *b) {
  if (!a || !b) return false;
  for (size_t i=0;i<64;++i) {
    char x=a[i], y=b[i];
    if (x>='A' && x<='F') x=(char)(x-'A'+'a');
    if (y>='A' && y<='F') y=(char)(y-'A'+'a');
    if (x!=y) return false;
  }
  return a[64]=='\0' && b[64]=='\0';
}
static bool build_stage(const ins_ad_item_t *it, char *out, size_t n) {
  const int r=snprintf(out,n,"/ads/.staging/%s.part",it->id);
  return r>0 && (size_t)r<n;
}
static bool build_final(const ins_ad_item_t *it, uint32_t revision, char *out, size_t n) {
  const char *ext=it->media_type==INS_AD_IMAGE_PNG ? ".png" : ".jpg";
  const int r=snprintf(out,n,"/ads/r%lu/%s%s",(unsigned long)revision,it->id,ext);
  return r>0 && (size_t)r<n;
}

extern "C" ins_ad_sync_result_t ins_ad_cache_commit(const ins_ad_playlist_t *incoming,
                                                       const ins_ad_storage_ops_t *ops,
                                                       uint32_t current_revision) {
  if (!incoming || !ops) return INS_AD_SYNC_ERR_ARGUMENT;
  if (!ops_valid(ops)) return INS_AD_SYNC_ERR_STORAGE;
  if (ins_ad_validate_playlist(incoming)!=INS_AD_OK) return INS_AD_SYNC_ERR_MANIFEST;
  if (incoming->revision<=current_revision) return INS_AD_SYNC_ERR_REVISION;

  char final_paths[INS_AD_MAX_ITEMS][INS_AD_PATH_MAX]{};
  char stage_paths[INS_AD_MAX_ITEMS][INS_AD_PATH_MAX]{};
  uint8_t moved[INS_AD_MAX_ITEMS]{};
  PersistedManifest manifest{};
  ins_ad_playlist_t committed=*incoming;
  char dir[32];
  const int dn=snprintf(dir,sizeof(dir),"/ads/r%lu",(unsigned long)incoming->revision);
  if (dn<=0 || (size_t)dn>=sizeof(dir) || !ops->make_dirs(dir,ops->ctx))
    return INS_AD_SYNC_ERR_STORAGE;

  for (uint8_t i=0;i<incoming->item_count;++i) {
    const ins_ad_item_t *it=&incoming->items[i];
    if (!it->enabled) continue;
    if (!build_stage(it,stage_paths[i],sizeof(stage_paths[i])) ||
        !build_final(it,incoming->revision,final_paths[i],sizeof(final_paths[i])))
      goto rollback_storage;
    uint32_t size=0;
    if (!ops->file_size(stage_paths[i],&size,ops->ctx)) goto rollback_missing;
    if (size!=it->size_bytes) goto rollback_size;
    char actual[65]{};
    if (!ops->sha256_file(stage_paths[i],actual,ops->ctx)) goto rollback_storage;
    if (!hash_equal(actual,it->sha256)) goto rollback_hash;
    if (!ops->move_file(stage_paths[i],final_paths[i],ops->ctx)) goto rollback_move;
    moved[i]=1;
  }

  /* Prepare a private copy with immutable cache paths. Disabled items remain untouched. */
  for (uint8_t i=0;i<committed.item_count;++i) {
    if (committed.items[i].enabled)
      snprintf(committed.items[i].path,sizeof(committed.items[i].path),"%s",final_paths[i]);
  }
  manifest.magic = kManifestMagic;
  manifest.version = kManifestVersion;
  manifest.payload_size = (uint16_t)sizeof(ins_ad_playlist_t);
  manifest.playlist = committed;
  manifest.crc32 = crc32_bytes(reinterpret_cast<const uint8_t *>(&manifest.playlist),
                               sizeof(manifest.playlist));
  if (!ops->write_file_atomic("/ads/active.bin", &manifest, sizeof(manifest), ops->ctx))
    goto rollback_activate;
  if (ins_ad_activate_playlist(&committed,true,current_revision)!=INS_AD_OK)
    goto rollback_activate;
  return INS_AD_SYNC_OK;

rollback_missing:
  for (uint8_t j=0;j<incoming->item_count;++j) if (moved[j]) ops->remove_file(final_paths[j],ops->ctx);
  return INS_AD_SYNC_ERR_MISSING;
rollback_size:
  for (uint8_t j=0;j<incoming->item_count;++j) if (moved[j]) ops->remove_file(final_paths[j],ops->ctx);
  return INS_AD_SYNC_ERR_SIZE;
rollback_hash:
  for (uint8_t j=0;j<incoming->item_count;++j) if (moved[j]) ops->remove_file(final_paths[j],ops->ctx);
  return INS_AD_SYNC_ERR_HASH;
rollback_move:
  for (uint8_t j=0;j<incoming->item_count;++j) if (moved[j]) ops->remove_file(final_paths[j],ops->ctx);
  return INS_AD_SYNC_ERR_MOVE;
rollback_activate:
  for (uint8_t j=0;j<incoming->item_count;++j) if (moved[j]) ops->remove_file(final_paths[j],ops->ctx);
  return INS_AD_SYNC_ERR_ACTIVATE;
rollback_storage:
  for (uint8_t j=0;j<incoming->item_count;++j) if (moved[j]) ops->remove_file(final_paths[j],ops->ctx);
  return INS_AD_SYNC_ERR_STORAGE;
}


extern "C" ins_ad_sync_result_t ins_ad_restore_active(const ins_ad_storage_ops_t *ops,
                                                        uint32_t minimum_revision) {
  if (!ops) return INS_AD_SYNC_ERR_ARGUMENT;
  if (!ops_valid(ops)) return INS_AD_SYNC_ERR_STORAGE;
  PersistedManifest manifest{};
  size_t actual_size = 0;
  if (!ops->read_file("/ads/active.bin", &manifest, sizeof(manifest), &actual_size, ops->ctx))
    return INS_AD_SYNC_ERR_MISSING;
  if (actual_size != sizeof(manifest) || manifest.magic != kManifestMagic ||
      manifest.version != kManifestVersion ||
      manifest.payload_size != sizeof(ins_ad_playlist_t))
    return INS_AD_SYNC_ERR_MANIFEST;
  const uint32_t crc = crc32_bytes(reinterpret_cast<const uint8_t *>(&manifest.playlist),
                                   sizeof(manifest.playlist));
  if (crc != manifest.crc32 || ins_ad_validate_playlist(&manifest.playlist) != INS_AD_OK)
    return INS_AD_SYNC_ERR_MANIFEST;
  if (manifest.playlist.revision < minimum_revision)
    return INS_AD_SYNC_ERR_REVISION;

  for (uint8_t i = 0; i < manifest.playlist.item_count; ++i) {
    const ins_ad_item_t &it = manifest.playlist.items[i];
    if (!it.enabled) continue;
    uint32_t size = 0;
    if (!ops->file_size(it.path, &size, ops->ctx)) return INS_AD_SYNC_ERR_MISSING;
    if (size != it.size_bytes) return INS_AD_SYNC_ERR_SIZE;
    char actual_hash[65]{};
    if (!ops->sha256_file(it.path, actual_hash, ops->ctx)) return INS_AD_SYNC_ERR_STORAGE;
    if (!hash_equal(actual_hash, it.sha256)) return INS_AD_SYNC_ERR_HASH;
  }
  const uint32_t current = ins_ad_active_revision();
  if (ins_ad_activate_playlist(&manifest.playlist, true, current) != INS_AD_OK)
    return INS_AD_SYNC_ERR_ACTIVATE;
  return INS_AD_SYNC_OK;
}
