#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { INS_AUTH_OK=0, INS_AUTH_NOT_CONFIGURED, INS_AUTH_BAD_PIN, INS_AUTH_LOCKED, INS_AUTH_STORAGE_ERROR } ins_auth_result_t;
typedef enum { INS_ROLE_NONE=0, INS_ROLE_ADMIN=1, INS_ROLE_OPERATOR=2, INS_ROLE_TECHNICIAN=3 } ins_role_t;
typedef struct { char username[16]; char display_name[24]; uint8_t role; uint8_t enabled; } ins_user_t;
typedef enum { INS_TX_PENDING=0, INS_TX_PAID, INS_TX_DISPENSING, INS_TX_DONE, INS_TX_FAILED, INS_TX_REFUND_REVIEW } ins_tx_state_t;

#define INS_PACKAGE_MAX 6
typedef struct {
  char label[24];
  uint32_t price;
  uint32_t ml;
} ins_package_t;
typedef struct {
  char depot_name[40];
  uint8_t package_count;
  ins_package_t package[INS_PACKAGE_MAX];
  uint16_t rinse_seconds;
  uint8_t brightness;
} ins_settings_t;

typedef struct {
  uint32_t uptime_ms;
  char username[16];
  char action[24];
  char detail[40];
} ins_audit_entry_t;

typedef struct {
  uint8_t total_records;
  uint8_t done_count;
  uint8_t failed_count;
  uint8_t review_count;
  uint8_t active_count;
  uint32_t completed_revenue;
  uint32_t review_amount;
  uint32_t delivered_ml;
  uint8_t unreadable_records;
} ins_tx_report_t;

typedef struct {
  uint8_t transaction_valid;
  uint8_t transaction_corrupt;
  uint8_t audit_valid;
  uint8_t audit_corrupt;
  bool transaction_ok;
  bool audit_ok;
} ins_storage_health_t;

typedef struct {
  char order_id[32];
  uint32_t epoch;
  uint32_t amount;
  uint32_t target_ml;
  uint32_t delivered_ml;
  uint8_t package_id;
  uint8_t state;
} ins_transaction_t;

bool ins_services_begin(void);
/* Wall-clock is valid only after trusted RTC/NTP sync. Until then epoch is zero. */
bool ins_time_set_epoch(uint32_t unix_epoch);
uint32_t ins_time_now_epoch(void);
bool ins_time_is_valid(void);
bool ins_settings_load(ins_settings_t *out);
bool ins_settings_save(const ins_settings_t *settings);
bool ins_auth_is_configured(void);
bool ins_auth_set_pin(const char *pin);
ins_auth_result_t ins_auth_verify_pin(const char *pin);
void ins_auth_logout(void);
bool ins_auth_is_unlocked(void);
void ins_auth_touch(void);
ins_role_t ins_auth_role(void);
const char *ins_auth_username(void);
const char *ins_auth_display_name(void);
bool ins_auth_can_manage_users(void);
bool ins_auth_can_manage_settings(void);
bool ins_auth_can_confirm_cash(void);
bool ins_auth_can_maintenance(void);
/* Multi-user accounts are stored in NVS. Only an authenticated admin can manage them. */
bool ins_user_create(const char *username, const char *display_name, ins_role_t role, const char *pin);
ins_auth_result_t ins_user_verify(const char *username, const char *pin);
bool ins_user_disable(const char *username);
bool ins_user_change_pin(const char *username, const char *new_pin);
uint8_t ins_user_count(void);
bool ins_user_read(uint8_t index, ins_user_t *out);
void ins_tx_recover_on_boot(void);
bool ins_tx_append(const ins_transaction_t *tx);
bool ins_tx_upsert(const ins_transaction_t *tx);
bool ins_tx_read_latest(uint8_t newest_index, ins_transaction_t *out);
uint8_t ins_tx_count(void);
/* Local audit trail, newest entry at index 0. Timestamp is uptime, not wall-clock time. */
bool ins_audit_append(const char *action, const char *detail);
bool ins_audit_clear(void);
uint8_t ins_audit_count(void);
bool ins_audit_read_latest(uint8_t newest_index, ins_audit_entry_t *out);
/* Same-device configuration checkpoint. Does not include PINs, users, or transactions. */
bool ins_backup_create(void);
bool ins_backup_restore(void);
/* Checks ring-buffer records; reports valid and corrupt/missing slots in active range. */
bool ins_tx_journal_health(uint8_t *valid_records, uint8_t *corrupt_records);
/* Aggregates only the locally retained transaction window (maximum 20 records). */
bool ins_tx_report_read(ins_tx_report_t *out);
bool ins_storage_health_read(ins_storage_health_t *out);

#ifdef __cplusplus
}
#endif
