#pragma once

#include "ins_ad_storage.h"

#ifdef ARDUINO
#include <FS.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bind the cache manager to an already-mounted Arduino FS instance (for example
 * FFat). This function does not mount or format a partition. The caller must
 * verify the partition table/label and mount it explicitly first.
 */
bool ins_ad_storage_bind_fs(fs::FS *filesystem,
                            ins_ad_storage_ops_t *ops_out);
/* Recover an interrupted metadata replacement before ins_ad_restore_active(). */
bool ins_ad_storage_recover_atomic_files(fs::FS *filesystem, const char *path);

#ifdef __cplusplus
}
#endif
#endif
