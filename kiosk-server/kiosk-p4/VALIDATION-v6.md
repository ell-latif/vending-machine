# Insaf Air v6 — validation report

## Checks completed in this workspace

- C/C++ brace and preprocessor balance checks: passed.
- `screens.c` C syntax check using local LVGL type/macro stubs: passed with QRIS provider disabled.
- `screens.c` C syntax check using local LVGL type/macro stubs: passed with QRIS provider enabled.
- `src/app/insaf_services.cpp` C++ syntax check using Arduino/Preferences/mbedTLS declaration stubs: passed.
- `qris.c` native C syntax check: passed.
- Builder array order matches `ui_screen_t` enum order: 14 screens.
- QR image tap no longer marks payment as paid.
- `payment_verified` is set by the authenticated cash confirmation path only.
- Dispense entry checks `payment_verified` and C3 link status.

## Not verified

- Arduino CLI / ESP32-P4 board compilation (Arduino CLI and target libraries are not installed in this workspace).
- LVGL runtime behavior, layout fit, touch coordinates, memory use, PSRAM, LCD timing, or backlight thermal behavior on the JC8012P4A1 unit.
- ESP32-C3 firmware, pump/valve interlocks, flow sensor calibration, emergency stop, and loss-of-link behavior on physical hardware. The C3 source was not included in the v5 ZIP supplied as the base.
- Real QRIS payment creation, provider callbacks/webhooks, signature validation, TLS, idempotency, and settlement reconciliation. No provider/backend details or credentials were supplied; QRIS remains disabled.
- NVS power-loss atomicity, flash endurance under field load, and transaction journal recovery under repeated power interruption.

## Before field deployment

1. Compile with the exact ESP32 Arduino core, LVGL 9 package, and board options in `sketch.yaml`.
2. Test first boot and PIN setup on a non-production device.
3. Test settings save/reboot persistence and transaction upsert behavior.
4. Test cash acceptance only with an authenticated operator.
5. Test C3 disconnect during idle, dispensing, pause, and resume with water supply physically isolated first.
6. Validate all pump/valve safety interlocks on the C3 firmware and hardware.
7. Integrate and verify the payment provider before enabling QRIS.
8. Run controlled water tests and calibrate flow meter before customer use.
