# Advertising module — v16 foundation implemented, device adapter pending

v16 adds a portable C++ playlist validator and playback-policy engine in `src/advertising/`.

Implemented:
- schema v1 metadata validation (maximum 8 items);
- JPEG/PNG image assets only, each maximum 1 MiB;
- safe `/ads/` relative paths, SHA-256 field format, unique IDs;
- duration range 5–60 seconds;
- scheduled campaigns require trusted wall-clock time;
- playlist activation requires caller-confirmed asset verification and a strictly newer revision;
- sequential item advancement;
- playback gate requires standby, no active transaction, machine ready, and campaign window valid.

Not yet implemented or enabled on hardware:
- JSON parser and HTTPS client;
- device credential provisioning / TLS certificate validation;
- filesystem mount, temporary downloads, SHA-256 file hashing and atomic playlist swap;
- LVGL image source registration and actual image rotation timer;
- CMS/dashboard and sync telemetry;
- USB/SD import.

The adapter must verify every downloaded file's exact byte count and SHA-256 against a trusted manifest before calling `ins_ad_activate_playlist(..., true, current_revision)`. The `true` argument is a trust boundary, not a shortcut: do not set it until all files have actually been verified. Keep the old playlist active until the new complete playlist is ready.
