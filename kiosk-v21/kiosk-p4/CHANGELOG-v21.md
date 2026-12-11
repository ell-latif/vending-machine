# INSAF AIR Kiosk v21

## Advertising runtime integration

- Connected the standby LVGL player to the active advertising playlist API (`ins_ad_current` / `ins_ad_advance`).
- CMS playlist paths `/ads/...` are translated to LVGL drive paths `A:/ads/...`.
- Per-item `duration_seconds` now controls the LVGL rotation timer (5–60 seconds; 10 seconds remains the local demo fallback).
- Scheduled campaigns use the trusted time service; without trusted time, scheduled playlists remain unavailable according to the advertising policy.
- Added decoder/header checks before an image is displayed. Unsupported, missing, or undecodable media is not activated by the UI.
- Added readiness polling while standby: the player waits for a healthy/ready machine, hides the ad while the machine is not ready, and retries when readiness returns.
- Retained the local demo asset list as a fallback only; no network request is made from the LVGL task.
- Existing transaction screens, machine protocol, LCD/touch drivers, and GPIO assignments are unchanged.

## Important integration gates

- The FATFS partition is not mounted by this version. Drive `A:` must be registered by a verified board adapter.
- `LV_USE_LODEPNG`, `LV_USE_TJPGD`, and `LV_USE_LIBJPEG_TURBO` remain disabled in the current `lv_conf.h`; JPEG/PNG playback therefore remains unavailable until a decoder is deliberately selected, enabled, and target-tested.
- No HTTPS downloader or CMS client is enabled.
