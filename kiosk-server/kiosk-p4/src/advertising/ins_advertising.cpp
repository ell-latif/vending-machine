#include "ins_advertising.h"
#include <string.h>

static ins_ad_playlist_t active_playlist;
static bool active_valid = false;
static uint8_t active_index = 0;

static bool terminated(const char *s, size_t n) { return s && memchr(s, '\0', n) != nullptr; }
static bool safe_id(const char *s, size_t n) {
  if (!terminated(s, n) || s[0] == '\0') return false;
  for (size_t i=0; s[i]; ++i) {
    const char c=s[i];
    if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_')) return false;
  }
  return true;
}
static bool safe_path(const char *s) {
  if (!terminated(s, INS_AD_PATH_MAX) || strncmp(s, "/ads/", 5) != 0) return false;
  if (strstr(s, "..") || strchr(s, '\\') || strchr(s, ':')) return false;
  const size_t n=strlen(s);
  if (n < 10) return false;
  const char *ext=s+n-4;
  return strcmp(ext,".jpg")==0 || strcmp(ext,".png")==0;
}
static bool valid_hash(const char *s) {
  if (!terminated(s,65) || strlen(s)!=64) return false;
  for (size_t i=0;i<64;++i) {
    const char c=s[i];
    if (!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F'))) return false;
  }
  return true;
}
static bool in_window(const ins_ad_playlist_t *p, uint32_t now) {
  if (!p) return false;
  if (!now) return p->valid_from_epoch == 0 && p->valid_until_epoch == 0; /* scheduled campaigns require trusted time */
  if (p->valid_from_epoch && now < p->valid_from_epoch) return false;
  if (p->valid_until_epoch && now > p->valid_until_epoch) return false;
  return true;
}
static uint8_t first_enabled(void) {
  for (uint8_t i=0;i<active_playlist.item_count;++i) if (active_playlist.items[i].enabled) return i;
  return 0;
}

extern "C" ins_ad_result_t ins_ad_validate_playlist(const ins_ad_playlist_t *p) {
  if (!p) return INS_AD_ERR_ARGUMENT;
  if (p->schema_version != 1) return INS_AD_ERR_SCHEMA;
  if (p->item_count == 0 || p->item_count > INS_AD_MAX_ITEMS) return INS_AD_ERR_COUNT;
  if (p->valid_from_epoch && p->valid_until_epoch && p->valid_until_epoch <= p->valid_from_epoch) return INS_AD_ERR_WINDOW;
  uint8_t enabled=0;
  for (uint8_t i=0;i<p->item_count;++i) {
    const ins_ad_item_t &it=p->items[i];
    if (!safe_id(it.id,sizeof(it.id)) || !safe_path(it.path)) return INS_AD_ERR_PATH;
    if (!valid_hash(it.sha256)) return INS_AD_ERR_HASH;
    if (it.size_bytes==0 || it.size_bytes>INS_AD_MAX_ASSET_BYTES) return INS_AD_ERR_SIZE;
    if (it.duration_seconds<5 || it.duration_seconds>60) return INS_AD_ERR_DURATION;
    if (it.media_type==INS_AD_IMAGE_JPEG) {
      if (strcmp(it.path+strlen(it.path)-4,".jpg")!=0) return INS_AD_ERR_ITEM;
    } else if (it.media_type==INS_AD_IMAGE_PNG) {
      if (strcmp(it.path+strlen(it.path)-4,".png")!=0) return INS_AD_ERR_ITEM;
    } else return INS_AD_ERR_ITEM;
    if (it.enabled) ++enabled;
    for (uint8_t j=0;j<i;++j) if (strcmp(it.id,p->items[j].id)==0) return INS_AD_ERR_ITEM;
  }
  return enabled ? INS_AD_OK : INS_AD_ERR_COUNT;
}

extern "C" ins_ad_result_t ins_ad_activate_playlist(const ins_ad_playlist_t *p,
                                                        bool verified,
                                                        uint32_t current_revision) {
  const ins_ad_result_t valid=ins_ad_validate_playlist(p);
  if (valid!=INS_AD_OK) return valid;
  if (!verified) return INS_AD_ERR_NOT_VERIFIED;
  if (p->revision <= current_revision) return INS_AD_ERR_REVISION;
  active_playlist=*p;
  active_valid=true;
  active_index=first_enabled();
  return INS_AD_OK;
}
extern "C" void ins_ad_clear_playlist(void) { memset(&active_playlist,0,sizeof(active_playlist)); active_valid=false; active_index=0; }
extern "C" uint32_t ins_ad_active_revision(void) { return active_valid ? active_playlist.revision : 0; }
extern "C" uint8_t ins_ad_active_item_count(void) { return active_valid ? active_playlist.item_count : 0; }
extern "C" bool ins_ad_playback_allowed(bool standby, bool tx, bool machine_ready, uint32_t now) {
  return active_valid && standby && !tx && machine_ready && in_window(&active_playlist,now);
}
extern "C" const ins_ad_item_t *ins_ad_current(uint32_t now) {
  if (!active_valid || !in_window(&active_playlist,now)) return nullptr;
  if (active_index>=active_playlist.item_count || !active_playlist.items[active_index].enabled) active_index=first_enabled();
  return &active_playlist.items[active_index];
}
extern "C" const ins_ad_item_t *ins_ad_advance(uint32_t now) {
  if (!active_valid || !in_window(&active_playlist,now)) return nullptr;
  for (uint8_t n=0;n<active_playlist.item_count;++n) {
    active_index=(uint8_t)((active_index+1U)%active_playlist.item_count);
    if (active_playlist.items[active_index].enabled) return &active_playlist.items[active_index];
  }
  return nullptr;
}
