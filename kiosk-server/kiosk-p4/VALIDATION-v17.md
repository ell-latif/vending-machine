# Validation v17

Host test command: `tests/host/run.sh`

Results:
- transaction state/journal: PASS
- multi-user authentication/roles: PASS
- transaction reports/storage health: PASS
- time service: PASS
- advertising manifest/playback policy: PASS
- ZIP integrity: checked after packaging

Not performed:
- Arduino/ESP32-P4 target compilation
- physical LCD/touch testing
- LVGL filesystem `A:` registration or media reads
- JPEG/PNG decoder validation on target
- timed image rotation on physical display
- HTTPS/CMS sync, cache download, SHA-256 asset verification, or atomic swap
- P4-C3 hardware integration

The standby player is guarded by runtime image-decoder/file probes and falls back to the branded idle screen if no compatible asset is available. Its paths require a filesystem adapter not yet present in the board initialization.
