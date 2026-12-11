# Validation v15

Host tests: `tests/host/run.sh` (C++17, `-Wall -Wextra -Werror`).

Expected tests:
- transaction state/journal
- multi-user authentication/roles
- transaction reports
- time service

Not performed in this environment:
- Arduino/ESP32-P4 target compilation
- physical LCD/touch tests
- P4-C3 hardware integration
- RTC/NTP integration
- advertising filesystem, image playback, or network synchronization
