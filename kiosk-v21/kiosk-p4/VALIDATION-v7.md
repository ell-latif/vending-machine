# Insaf Air v7 — validation notes

## Static checks performed

- Reviewed the v6 source tree and applied v7 changes directly to that source.
- Verified the new service declarations are present in the shared header.
- Verified boot recovery is called only after `ins_services_begin()` succeeds and before `ui_init()`.
- Verified in-flight transactions are changed in-place by order ID and are not replayed.
- Verified the P4 dispense command validates volume and restricts Order ID characters before JSON serialization.
- Verified the 10-minute idle timeout uses unsigned elapsed-time arithmetic, which is safe across `millis()` rollover for this interval.

## Not verified on target hardware

- Arduino CLI / ESP32-P4 compilation with the exact installed board package and LVGL configuration.
- LVGL runtime behavior, display/touch performance, heap/PSRAM, UART timing, or C3 command behavior.
- NVS atomicity under power loss and flash endurance in production.
- Actual C3 pump/valve interlocks, emergency stop, flowmeter calibration, or water delivery accuracy.
- QRIS provider, backend, TLS, signature verification, webhook authenticity, and settlement.

## Required test sequence

1. Boot with no PIN configured; create PIN and login.
2. Leave admin session idle for more than 10 minutes; confirm the next protected action requests login.
3. Interact with admin UI before 10 minutes; confirm the session remains active.
4. Create a `pending` journal row, reboot, and confirm it becomes `failed`.
5. Create a `paid` row, reboot, and confirm it becomes `refund_review`.
6. Create a `dispensing` row with nonzero delivered volume, reboot, and confirm it becomes `refund_review` without an automatic dispense command.
7. Confirm malformed Order IDs and out-of-range volumes are rejected before UART output.
8. Run all C3 tests with water supply isolated before any wet test.
