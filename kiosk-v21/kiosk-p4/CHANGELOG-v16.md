# Changelog v16

- Added portable advertising playlist runtime (`src/advertising/`).
- Added schema-v1 validation for up to 8 JPEG/PNG items, safe local paths, SHA-256 metadata, size/duration bounds, unique IDs, and campaign windows.
- Added guarded playlist activation: all assets must be verified by the future storage adapter and revision must increase.
- Added sequential playlist advancement and standby/transaction/machine-health/time-window playback gate.
- Added host tests for valid/invalid manifests, failed verification, revision rollback prevention, scheduling, and playback interlocks.
- Added advertising device adapter contract and documented the future CMS/API sync transaction.
- No board pin, LCD/touch driver, filesystem mount, network client, or P4-C3 UART contract changes.
- Actual LVGL image rotation, file cache, HTTPS sync, CMS, and USB/SD import remain pending hardware/filesystem verification.
