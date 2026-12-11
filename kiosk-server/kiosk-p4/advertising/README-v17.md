# Standby Advertising Player — v17

## Local asset layout

The standby UI probes these paths in order:

- `A:assets/ads/iklan-01.jpg`
- `A:assets/ads/iklan-02.jpg`
- `A:assets/ads/iklan-03.jpg`
- `A:assets/ads/iklan-01.png`

`A:` is an LVGL filesystem drive label, not a physical partition name. A board-specific storage adapter must mount the chosen filesystem and register the LVGL FS driver with this label before these files can be read. The current board setup does not yet establish that adapter, so the built-in branded idle screen remains the safe fallback when assets are unavailable.

## Playback behavior

- The player displays the first decodable asset found.
- It probes and rotates to the next decodable asset every 10 seconds.
- Missing files and unsupported formats are skipped.
- Rotation timer is stopped by the common UI screen transition lifecycle.
- Touching the standby image still enters the normal customer flow.
- Ads remain confined to `SCR_IDLE`; no player runs during payment, dispensing, or other transaction screens.

## Content recommendations

- Portrait canvas: 800 × 1280 px.
- JPEG is preferred for photographic creatives; PNG for graphics requiring transparency.
- Keep files at or below 1 MiB (the playlist metadata policy limit).
- Use legible typography and avoid placing critical text close to screen edges because the image is rendered with cover alignment.

## Not yet implemented

This local rotation does not yet consume the v16 playlist object, per-item duration, schedule, revision, or hash fields. It does not download media or communicate with a CMS. Do not treat a file's presence as cryptographic verification. A future storage adapter must validate exact size and SHA-256 and only then activate a signed/trusted playlist. Keep the old cache intact until the replacement playlist and every referenced asset have passed validation.
