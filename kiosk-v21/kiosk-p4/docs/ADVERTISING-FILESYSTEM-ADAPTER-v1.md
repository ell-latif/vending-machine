# Advertising Arduino Filesystem Adapter v1

## Binding

The adapter accepts an already-mounted Arduino `fs::FS` object:

```cpp
ins_ad_storage_ops_t ad_ops{};
if (ins_ad_storage_bind_fs(&mounted_fs, &ad_ops)) {
  ins_ad_storage_recover_atomic_files(&mounted_fs, "/ads/active.bin");
  ins_ad_restore_active(&ad_ops, 0);
}
```

`mounted_fs` is intentionally not hard-coded to `FFat`, `LittleFS`, or an assumed partition label. Board initialization must establish the correct filesystem first.

## Safety properties

- Logical paths must be absolute and cannot contain `..` or backslashes.
- SHA-256 is streamed in 1 KiB blocks using mbedTLS.
- Files are moved only when the destination does not already exist.
- Metadata writes use `<path>.tmp`; the old file is renamed to `<path>.bak`; then the completed temporary file is renamed into place.
- On boot, `ins_ad_storage_recover_atomic_files()` keeps an existing primary file. If primary is missing, it restores `.bak`. It never promotes `.tmp`, because a temporary file may be incomplete.
- This is a recoverable replacement protocol, not a claim of hardware-level atomicity under every power-loss scenario. It must be power-cut tested on the selected FATFS implementation.

## Required board integration sequence

1. Inspect the actual partition CSV selected by the installed Arduino ESP32 core.
2. Confirm the FAT partition label, subtype, offset and size.
3. Mount it without auto-format-on-failure.
4. Bind the mounted `fs::FS` instance.
5. Recover `/ads/active.bin` metadata, then call `ins_ad_restore_active()`.
6. Register LVGL filesystem access only after mount and media decoder availability are verified.
7. Test full-disk, rename failure, unplug/power-loss and reboot scenarios.

No mount label, partition, LVGL decoder or network client is assumed by this adapter.
