#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INS_AD_MAX_ITEMS 8
#define INS_AD_PATH_MAX 64
#define INS_AD_ID_MAX 24
#define INS_AD_MAX_ASSET_BYTES (1024UL * 1024UL)

typedef enum { INS_AD_IMAGE_JPEG=1, INS_AD_IMAGE_PNG=2 } ins_ad_media_type_t;
typedef enum {
  INS_AD_OK=0, INS_AD_ERR_ARGUMENT, INS_AD_ERR_SCHEMA, INS_AD_ERR_REVISION,
  INS_AD_ERR_COUNT, INS_AD_ERR_ITEM, INS_AD_ERR_PATH, INS_AD_ERR_HASH,
  INS_AD_ERR_SIZE, INS_AD_ERR_DURATION, INS_AD_ERR_WINDOW, INS_AD_ERR_NOT_VERIFIED
} ins_ad_result_t;

typedef struct {
  char id[INS_AD_ID_MAX];
  char path[INS_AD_PATH_MAX]; /* relative path, e.g. /ads/campaign-01.jpg */
  char sha256[65];
  uint32_t size_bytes;
  uint16_t duration_seconds;
  uint8_t media_type;
  uint8_t enabled;
} ins_ad_item_t;

typedef struct {
  uint16_t schema_version;
  uint32_t revision;
  uint32_t valid_from_epoch;  /* zero = no lower time bound */
  uint32_t valid_until_epoch; /* zero = no upper time bound */
  uint8_t item_count;
  ins_ad_item_t items[INS_AD_MAX_ITEMS];
} ins_ad_playlist_t;

/* Validate metadata only. File existence/hash verification belongs to the storage adapter. */
ins_ad_result_t ins_ad_validate_playlist(const ins_ad_playlist_t *playlist);
/* Activate only after every enabled asset has been downloaded and SHA-256 verified. */
ins_ad_result_t ins_ad_activate_playlist(const ins_ad_playlist_t *playlist,
                                         bool all_assets_verified,
                                         uint32_t current_revision);
void ins_ad_clear_playlist(void);
uint32_t ins_ad_active_revision(void);
uint8_t ins_ad_active_item_count(void);
/* Ads may run only in true idle standby, with no transaction or machine fault. */
bool ins_ad_playback_allowed(bool standby_screen, bool transaction_active,
                             bool machine_ready, uint32_t now_epoch);
/* Returns current item; NULL when no valid item or outside schedule. */
const ins_ad_item_t *ins_ad_current(uint32_t now_epoch);
/* Advance sequentially after current item's duration. */
const ins_ad_item_t *ins_ad_advance(uint32_t now_epoch);

#ifdef __cplusplus
}
#endif
