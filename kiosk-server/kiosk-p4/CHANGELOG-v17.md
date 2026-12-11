# INSAF AIR Kiosk v17

## Standby advertising player foundation
- Standby screen now probes a prioritized set of local JPEG/PNG assets under `A:assets/ads/`.
- If one or more supported assets exist, the first available asset is displayed and the screen rotates to the next available asset every 10 seconds.
- Missing or unsupported assets are skipped. If none are available, the branded idle fallback remains visible.
- The LVGL timer is owned by the existing per-screen timer lifecycle and is stopped when navigating away from standby.
- The existing touch-to-start behavior remains; advertising does not intercept the customer flow.

## Boundaries / not yet enabled
- The firmware does not mount or register the `A:` filesystem label in this change.
- No sample ad image files are bundled; deploy assets to the paths documented in `advertising/README-v17.md` after a compatible storage adapter is configured.
- This is a local asset rotation prototype, not CMS/API synchronization, not playlist manifest activation, and not proof of JPEG/PNG decoder support on the target board.
- Rotation uses a 10-second local default for all assets. Per-item manifest durations are not yet wired to the LVGL player.
- HTTPS, download, SHA-256 file verification, atomic cache swap, and campaign telemetry remain pending.

## Preserved
- P4 LCD/touch drivers and GPIO assignments.
- P4-C3 UART wiring and protocol contract.
- Payment safety gates and QRIS disabled-by-default configuration.
