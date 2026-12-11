# INSAF AIR Advertising Device Contract v1

## Scope

This contract defines the boundary between the future network/storage adapter and the portable advertising runtime. It does not claim that Wi-Fi, HTTPS, a media filesystem, or an LVGL image decoder is currently configured on the board.

## Playlist constraints

- `schema_version`: exactly `1`.
- `revision`: strictly greater than the currently active revision.
- `item_count`: 1–8.
- Asset type: JPEG or PNG only. Video is out of scope until decoder/performance testing.
- Asset path: `/ads/<filename>.jpg` or `/ads/<filename>.png`; traversal, backslash and drive prefixes are rejected.
- Asset size: 1 byte–1 MiB per item.
- SHA-256: exactly 64 hexadecimal characters.
- Duration: 5–60 seconds.
- At least one item must be enabled; item IDs must be unique.
- `valid_from_epoch` and `valid_until_epoch` are optional. If either is set, trusted wall-clock time is required to play the campaign. If time is unknown, scheduled campaigns are held back; unscheduled campaigns can play.

## Update transaction

1. Fetch manifest over HTTPS with certificate validation and per-device authentication.
2. Validate manifest fields and revision.
3. Download each enabled asset to a temporary filename.
4. Verify HTTP status, exact file size, media signature, and SHA-256.
5. Ensure available storage and retain the current active playlist as rollback.
6. Promote the complete new asset set and manifest atomically (or via a recoverable generation pointer).
7. Only then call the runtime activation API with `all_assets_verified=true`.
8. Report active revision and sync result to CMS.

Never delete or overwrite the active generation while a replacement is incomplete. On any error, retain and continue using the prior active generation.

## Playback interlock

The adapter/UI must call the playback gate with true values only when the actual screen is standby, there is no pending/paid/dispensing transaction or payment dialog, and the machine is healthy/ready. Touch input must immediately leave ad playback and enter the customer flow. The advertising module must never command pumps, valves, or other machine actuators.

## Suggested CMS endpoints

- `GET /api/v1/kiosks/{device_id}/ad-manifest`
- `GET /api/v1/ad-assets/{asset_id}`
- `POST /api/v1/kiosks/{device_id}/ad-sync-status`

Use device-specific revocable credentials, TLS validation, rate limits, manifest signing or authenticated integrity, audit logs, and bounded download sizes. Do not embed one shared secret in all kiosks.

## Synchronization policy proposal

- Poll every 6 hours while online, with randomized jitter; check again after network reconnect.
- Download only when revision differs.
- Retry failures with exponential backoff and a cap (for example 6 hours).
- Do not sync during an active transaction or machine fault.
- Keep last-known-good playlist and a built-in branded standby fallback.

Polling cadence is a proposed default for the future adapter, not currently running firmware behavior.
