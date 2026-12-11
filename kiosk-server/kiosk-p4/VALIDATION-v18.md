# Validation v18

Host command: `tests/host/run.sh`

Results:
- transaction state/journal: PASS
- multi-user authentication/roles: PASS
- transaction reports/storage health: PASS
- time service: PASS
- advertising manifest/playback policy: PASS
- advertising cache commit/rollback: PASS
- ZIP integrity: checked after packaging

Advertising cache tests cover:
- successful staged asset size/hash verification and revision-path move;
- SHA-256 mismatch without changing the active revision;
- move failure rollback without changing the active revision.

Not performed:
- Arduino/ESP32-P4 target compilation;
- physical LCD/touch testing;
- FATFS partition label discovery or mount/read/write/rename testing;
- LVGL `A:` filesystem registration;
- ESP32 hardware SHA-256 adapter validation;
- CMS/HTTPS download integration;
- persistent active-playlist recovery after reboot;
- media garbage collection;
- JPEG/PNG decoder validation and physical standby rotation.

Important: the FQBN uses partition scheme `app3M_fat9M_16MB`, but the exact partition CSV and runtime FATFS label are not present in this archive. v18 therefore introduces an injectable adapter and does not guess a partition label or mount a filesystem.
