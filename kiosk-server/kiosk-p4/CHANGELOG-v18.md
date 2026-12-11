# INSAF AIR Kiosk v18

## Advertising media-cache transaction foundation

- Added `src/advertising/ins_ad_storage.h/.cpp` as a filesystem-independent storage adapter contract.
- Added staged-media verification: exact file size and SHA-256 must match playlist metadata before a media file is accepted.
- Accepted assets are moved into immutable revision folders (`/ads/r<revision>/...`) and the active in-memory playlist is switched only after all enabled assets pass verification and moves.
- Failed validation/move/activation removes files already moved by the attempted revision; the prior active in-memory playlist remains active.
- Added host tests for successful commit, hash mismatch rollback, and move failure rollback.

## Deliberate non-changes

- No FATFS partition label is assumed. The FQBN names the partition scheme `app3M_fat9M_16MB`, but this source archive does not include the matching partition CSV or a confirmed runtime partition label.
- No filesystem mount, LVGL `A:` registration, network client, HTTPS download, CMS, or media decoder configuration was enabled.
- The adapter expects a downloader to place assets at `/ads/.staging/<id>.part`; the board/network layer is not implemented here.
- Active playlist persistence across reboot and revision-folder garbage collection remain future work.
- LCD/touch drivers, board pins, and P4-C3 UART contract are unchanged.
