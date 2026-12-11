# Validation v19

## Host tests

Run:

```bash
bash tests/host/run.sh
```

Expected results:

- Transaction state/journal: PASS
- Multi-user authentication and audit/backup: PASS
- Transaction report/storage health: PASS
- Time service: PASS
- Advertising manifest/playback policy: PASS
- Advertising cache commit, SHA-256 rejection, rollback, persistent manifest and restore: PASS

Host build flags: `g++ -std=c++17 -Wall -Wextra -Werror`.

## Not performed

- Arduino/ESP32-P4 target compilation
- FATFS partition discovery or mount on the physical board
- Power-loss testing during manifest replacement
- LVGL image decoding/playback from FATFS
- HTTPS/CMS synchronization
- Physical kiosk, pump, valve, and C3 integration tests

Do not interpret host tests as proof of target-board compatibility.
