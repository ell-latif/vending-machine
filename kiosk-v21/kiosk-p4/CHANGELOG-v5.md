# Insaf Air UI / Firmware — v5

## Implemented
- Protected entry to the existing staff panel (`SCR_STAFF`).
- First-run administrator PIN setup with confirmation.
- Numeric on-screen PIN pad (6–8 digits).
- PIN login for subsequent staff-panel access.
- Five failed attempts trigger a 30-second lockout.
- Logout when leaving the staff panel for the customer idle screen.
- PIN hashing now uses the full 128-bit per-device random salt rather than only four sampled salt bytes.

## Not implemented yet
- Multiple staff accounts and role permissions.
- Authorized PIN reset/change flow.
- Session inactivity timeout.
- Settings editor bound to NVS.
- Transaction journal bound to verified payment and dispensing lifecycle.
- QRIS provider/backend verification.
- Wi-Fi provisioning.

## Validation
- Static source review and delimiter-balance check completed.
- Arduino compile and physical hardware test not performed in this environment.
