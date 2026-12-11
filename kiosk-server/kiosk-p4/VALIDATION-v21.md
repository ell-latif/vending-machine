# Validation v21

## Host tests

Executed `bash tests/host/run.sh` with C++17, `-Wall -Wextra -Werror`:

- Transaction transition/journal: PASS
- Multi-user roles/authentication + audit/backup: PASS
- Transaction reporting/storage health: PASS
- Time service: PASS
- Advertising manifest/playback policy: PASS
- Advertising persistence/recovery: PASS
- ZIP integrity: see release packaging result

## Target/device validation not performed

- Arduino ESP32-P4 target compile
- LVGL UI compile/link for the new standby player integration
- FATFS partition label discovery and mount
- LVGL filesystem drive `A:` registration
- JPEG/PNG decoder enablement and target memory/performance tests
- Image rendering and timed rotation on the 800x1280 LCD
- Machine-ready/fault transitions during standby playback
- Power-loss tests for FATFS metadata replacement
- HTTPS/CMS synchronization

## Known blockers

- `lv_conf.h` currently disables LodePNG, TJpgD, and libjpeg-turbo. The UI checks `lv_image_decoder_get_info()` and skips files without an available decoder.
- The `A:` drive is a contract only; it is not registered in `kiosk-p4.ino` until the actual partition table and filesystem mount are verified.
- The local demo image paths are examples and no ad media files are included in this source archive.

Do not claim physical advertising playback is operational until all target/device checks above pass.
