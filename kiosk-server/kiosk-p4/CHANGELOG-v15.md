# Changelog v15

- Added a minimal wall-clock service API: set epoch, read epoch, and validity check.
- New transactions capture the current epoch when available; unsynchronized devices keep epoch=0.
- Added host test for time service.
- Added advertising architecture, manifest concept, CMS model, API outline, playback rules, and update strategy.
- Advertising playback/network sync is intentionally not enabled; network interface and FAT/cache mount are not yet verified.
- No LCD/touch driver, board pin, or P4-C3 UART contract changes.
