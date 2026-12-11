# Validation v20

## Host tests

- Transaction state/journal: PASS
- User authentication/roles: PASS
- Transaction reports: PASS
- Time service: PASS
- Advertising playlist policy: PASS
- Advertising cache commit, SHA-256 metadata validation, rollback and persistent-manifest recovery: PASS
- ZIP integrity: PASS

The Arduino `fs::FS` adapter is board-conditional (`ARDUINO`) and is not compiled by the host test runner. It has not yet been compiled against the installed ESP32-P4 Arduino core.

## Hardware validation not performed

- ESP32-P4 target compile
- FATFS partition table/label discovery
- Filesystem mount/read/write/rename/remove on the actual board
- Power-loss tests during `.tmp`/`.bak` metadata replacement
- LVGL drive registration and JPEG/PNG decode/playback
- HTTPS/CMS synchronization

Do not call `ins_ad_storage_bind_fs()` until a filesystem has been mounted successfully by board code. Do not enable formatting-on-failure in production.
