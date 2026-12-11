# INSAF AIR Kiosk v20

## Advertising filesystem adapter foundation

- Added `ins_ad_storage_fs.*`, an Arduino `fs::FS` adapter for the existing portable advertising cache manager.
- Supports exact file-size checks, streaming SHA-256 using mbedTLS, recursive directory creation, same-filesystem moves, file removal, and metadata reads.
- Added a recoverable metadata replacement sequence (`.tmp` / `.bak`) for FAT-style filesystems that do not replace an existing destination on rename.
- Added boot-time recovery helper. It never promotes an incomplete `.tmp`; it restores `.bak` only when the primary metadata file is absent.
- Added path validation to reject relative paths, traversal (`..`), and backslash paths.
- The adapter binds to an already-mounted `fs::FS` instance. It deliberately does not mount or format flash, and no partition label is assumed.
- No LCD/touch driver, GPIO, board pin, P4-C3 UART contract, or transaction flow was changed.

## Not yet enabled

- Actual FATFS mount/partition discovery remains blocked until the exact partition CSV and runtime label from the installed board package are confirmed.
- LVGL `A:` registration and JPEG/PNG decoder configuration remain disabled.
- CMS/API HTTPS download and on-device media playback are not enabled.
