# Advertising LVGL Player v1

## Runtime source

The standby screen first checks the active, already-verified playlist exposed by `ins_ad_current()`. Playlist asset paths are stored as `/ads/...`; the UI maps them to the LVGL drive path `A:/ads/...`.

The UI calls `lv_image_decoder_get_info()` before displaying an asset. This prevents an unavailable file/decoder from being treated as playable. The player advances through enabled playlist items and sets the timer from each item's `duration_seconds`.

## Playback interlock

The player requires all of the following:

- Current UI screen is `SCR_IDLE`.
- There is no active transaction (the idle screen is only entered after transaction flow has left it).
- `mesin_is_ready()` is true, which currently means a recent linked controller status in the `idle` state with no pending command or active dispense.
- The active playlist schedule permits playback. Scheduled campaigns require trusted time from the time service.

If machine readiness is lost, the image is hidden and the player polls again after five seconds. Touching the screen leaves standby and cancels the screen timer through the normal `ui_show()` path.

## Current limits

- `A:` is not registered in the board setup yet.
- Current `lv_conf.h` disables LodePNG, TJpgD, and libjpeg-turbo. No JPEG/PNG decoder is assumed.
- Local demo paths are examples; media files are not bundled.
- No video, network polling, downloading, or CMS administration is implemented here.

## Required next steps

1. Verify the exact board partition CSV and FATFS label from the installed board package.
2. Mount the verified filesystem without auto-format-on-failure and bind the storage adapter.
3. Register LVGL drive `A:` against that mount.
4. Select and enable a decoder compatible with the ESP32-P4 build; validate PSRAM/heap use and image dimensions.
5. Run image rotation and fault/readiness transition tests on the physical display.
6. Only then add the HTTPS synchronization client and CMS integration.
