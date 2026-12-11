# INSAF AIR Kiosk v19

## Advertising persistence and boot recovery

- Added an atomically persisted active-playlist manifest at `/ads/active.bin` through the storage adapter contract.
- Manifest includes magic, format version, payload length, playlist payload, and CRC32.
- Cache commit now persists the manifest only after all enabled media files have passed size/SHA-256 checks and have been moved to immutable revision paths.
- Added `ins_ad_restore_active()` to load the manifest after restart, validate its structure/CRC/schema/revision, and re-check every enabled media file's exact size and SHA-256 before activation.
- Failed manifest writes do not replace the in-memory active playlist; newly moved assets from the failed revision are removed.
- Storage adapter now requires `write_file_atomic` and `read_file` callbacks in addition to the v18 file operations.

## Compatibility and limitations

- The persisted payload is a versioned firmware-local C structure. If `ins_ad_playlist_t` changes layout, increment the manifest format version and provide a migration or discard policy.
- This version does not implement or mount the ESP32 FATFS partition, because the exact generated partition table and runtime partition label have not been verified from the installed board package.
- No HTTPS downloader, CMS, LVGL media decoder integration, or on-device filesystem test is enabled in v19.
- The storage adapter must implement `write_file_atomic` using a temporary file, flush/close, and same-filesystem atomic rename/replace semantics.
