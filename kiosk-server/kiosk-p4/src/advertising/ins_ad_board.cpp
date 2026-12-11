#include "ins_ad_board.h"

#include "ins_ad_storage.h"
#include "ins_ad_storage_fs.h"

#include <FFat.h>
#include <Preferences.h>
#include <lvgl.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>

static bool g_mounted = false;
static bool g_drive = false;

static const char *kLabel = "ffat";

static void normalize_path(const char *path, char *out, size_t n)
{
    if (!path || !path[0]) {
        snprintf(out, n, "/");
        return;
    }
    if (path[0] == '/') {
        snprintf(out, n, "%s", path);
    } else {
        snprintf(out, n, "/%s", path);
    }
}

static void *fs_open(lv_fs_drv_t *drv, const char *path, lv_fs_mode_t mode)
{
    (void)drv;
    char full[96];
    normalize_path(path, full, sizeof full);
    const char *how = (mode & LV_FS_MODE_WR) ? FILE_WRITE : FILE_READ;
    File opened = FFat.open(full, how);
    if (!opened) {
        return nullptr;
    }
    return new File(opened);
}

static lv_fs_res_t fs_close(lv_fs_drv_t *drv, void *file_p)
{
    (void)drv;
    File *f = static_cast<File *>(file_p);
    if (f) {
        f->close();
        delete f;
    }
    return LV_FS_RES_OK;
}

static lv_fs_res_t fs_read(lv_fs_drv_t *drv, void *file_p, void *buf, uint32_t btr, uint32_t *br)
{
    (void)drv;
    File *f = static_cast<File *>(file_p);
    if (!f || !br) {
        return LV_FS_RES_INV_PARAM;
    }
    int n = f->read(static_cast<uint8_t *>(buf), btr);
    if (n < 0) {
        return LV_FS_RES_UNKNOWN;
    }
    *br = static_cast<uint32_t>(n);
    return LV_FS_RES_OK;
}

static lv_fs_res_t fs_seek(lv_fs_drv_t *drv, void *file_p, uint32_t pos, lv_fs_whence_t whence)
{
    (void)drv;
    File *f = static_cast<File *>(file_p);
    if (!f) {
        return LV_FS_RES_INV_PARAM;
    }
    SeekMode sm = SeekSet;
    if (whence == LV_FS_SEEK_CUR) {
        sm = SeekCur;
    } else if (whence == LV_FS_SEEK_END) {
        sm = SeekEnd;
    }
    return f->seek(pos, sm) ? LV_FS_RES_OK : LV_FS_RES_UNKNOWN;
}

static lv_fs_res_t fs_tell(lv_fs_drv_t *drv, void *file_p, uint32_t *pos_p)
{
    (void)drv;
    File *f = static_cast<File *>(file_p);
    if (!f || !pos_p) {
        return LV_FS_RES_INV_PARAM;
    }
    *pos_p = static_cast<uint32_t>(f->position());
    return LV_FS_RES_OK;
}

static void register_drive(void)
{
    static lv_fs_drv_t drv;
    lv_fs_drv_init(&drv);
    drv.letter = 'A';
    drv.open_cb = fs_open;
    drv.close_cb = fs_close;
    drv.read_cb = fs_read;
    drv.seek_cb = fs_seek;
    drv.tell_cb = fs_tell;
    lv_fs_drv_register(&drv);
    g_drive = true;
}

bool ins_ad_board_begin(void)
{
    Preferences prefs;
    prefs.begin("insaf", false);
    bool formatted_before = prefs.getBool("ffat_ok", false);

    bool ok = FFat.begin(false, "/ffat", 10, kLabel);
    if (!ok && !formatted_before) {
        Serial0.println("FAT iklan kosong, format sekali (partisi ffat)");
        ok = FFat.format(false, (char *)kLabel) && FFat.begin(false, "/ffat", 10, kLabel);
    }
    if (!ok) {
        Serial0.println("FAT iklan gagal mount, data tidak dihapus");
        prefs.end();
        return false;
    }
    prefs.putBool("ffat_ok", true);
    prefs.end();
    g_mounted = true;

    if (!FFat.exists("/ads")) {
        FFat.mkdir("/ads");
    }

    ins_ad_storage_ops_t ops;
    if (ins_ad_storage_bind_fs(&FFat, &ops)) {
        ins_ad_storage_recover_atomic_files(&FFat, "/ads/active.bin");
        ins_ad_sync_result_t restored = ins_ad_restore_active(&ops, 0);
        Serial0.printf("playlist iklan restore=%d rev=%lu berkas=%d\n",
                       (int)restored,
                       (unsigned long)ins_ad_active_revision(),
                       ins_ad_board_file_count());
    }

    register_drive();
    Serial0.printf("iklan siap: partisi ffat, drive A:, bebas %lu KB, JPEG %s\n",
                   (unsigned long)ins_ad_board_free_kb(),
#if LV_USE_TJPGD
                   "aktif"
#else
                   "mati"
#endif
    );
    return true;
}

bool ins_ad_board_ready(void)
{
    return g_mounted && g_drive;
}

int ins_ad_board_file_count(void)
{
    if (!g_mounted) {
        return 0;
    }
    File dir = FFat.open("/ads");
    if (!dir || !dir.isDirectory()) {
        return 0;
    }
    int n = 0;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        const char *name = f.name();
        if (!name) {
            continue;
        }
        size_t len = strlen(name);
        if (len >= 4 && (strcasecmp(name + len - 4, ".jpg") == 0 ||
                         strcasecmp(name + len - 4, ".png") == 0)) {
            n++;
        } else if (len >= 5 && strcasecmp(name + len - 5, ".jpeg") == 0) {
            n++;
        }
    }
    return n;
}

uint32_t ins_ad_board_free_kb(void)
{
    if (!g_mounted) {
        return 0;
    }
    return static_cast<uint32_t>(FFat.freeBytes() / 1024UL);
}
