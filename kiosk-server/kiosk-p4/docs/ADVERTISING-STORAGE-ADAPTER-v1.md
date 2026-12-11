# Advertising Storage Adapter Contract v1

## Purpose

This contract separates the portable advertising/cache transaction from the board-specific filesystem. The adapter can later target the confirmed FATFS partition without changing playlist validation or rollback logic.

## Required operations

- `file_size(path)`: return exact byte size.
- `sha256_file(path)`: calculate SHA-256 over the complete file and return 64 hexadecimal characters.
- `make_dirs(path)`: create the revision directory if absent.
- `move_file(from,to)`: move a staged file to its immutable revision path. The implementation should use a same-filesystem rename where possible.
- `remove_file(path)`: remove files created by a failed attempted revision.
- `write_file_atomic(path,data,size)`: atomically replace a small metadata file. The implementation must write a temporary file, flush/close it, then atomically rename/replace it.
- `read_file(path,buffer,capacity,size_out)`: read a complete metadata file and return its exact size.

## Download staging convention

The future downloader writes each item to:

`/ads/.staging/<item-id>.part`

It must close/flush the file before calling `ins_ad_cache_commit`. The cache manager then checks exact size and SHA-256 against the playlist metadata.

## Commit behavior

For revision N, verified files are moved to `/ads/rN/<item-id>.<ext>`. Only after all enabled items are verified and moved does the portable runtime atomically persist `/ads/active.bin` and activate the copied playlist with immutable paths. The manifest contains a magic value, format version, payload size, playlist payload, and CRC32. Any error removes files already moved for that attempted revision and does not change the previous active in-memory playlist, provided the adapter honors atomic replacement semantics.

## Board integration gate

The current board target selects `app3M_fat9M_16MB`, but the exact partition CSV and FATFS partition label are not checked into this source tree. Do not assume a label such as `storage` or mount an arbitrary partition. Before implementing the ESP-IDF/Arduino adapter:

1. inspect the exact CSV used by the installed ESP32 Arduino core/toolchain;
2. confirm partition type, subtype, label, offset, and size;
3. mount and test read/write/rename/remove on that partition;
4. confirm that the filesystem is not shared with firmware update or another subsystem;
5. register LVGL drive `A:` only after mount succeeds;
6. test power-loss behavior and free-space handling.

## Boot recovery

Call `ins_ad_restore_active()` after the filesystem is mounted. It validates manifest length, magic, format version, CRC32, playlist schema/revision, and each enabled asset's exact size and SHA-256 before activating the playlist. The serialized playlist payload is firmware-local; if its C structure layout changes, increment the manifest format version and implement migration or a deliberate reset policy.

## Remaining work

The v18 adapter is injectable and host-tested. It does not mount storage, download media, persist the active playlist across reboot, or reclaim old revision folders. Those are separate board/network integration steps.

## v20 Arduino FS adapter note

`src/advertising/ins_ad_storage_fs.*` provides an Arduino `fs::FS` implementation of these callbacks for an already-mounted filesystem. Its metadata replacement uses `.tmp` and `.bak` recovery because FAT-style rename may not replace an existing destination. This should be treated as recoverable replacement, not guaranteed atomicity until power-cut tested on the actual board. See `docs/ADVERTISING-FILESYSTEM-ADAPTER-v1.md`.
