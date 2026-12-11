#include "src/app/insaf_services.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static ins_transaction_t make_tx(const char *id, uint32_t amount, uint32_t target, uint8_t state, uint32_t delivered) {
  ins_transaction_t tx{};
  std::strncpy(tx.order_id, id, sizeof(tx.order_id) - 1);
  tx.amount = amount; tx.target_ml = target; tx.package_id = 0;
  tx.state = INS_TX_PENDING;
  assert(ins_tx_upsert(&tx));
  if (state == INS_TX_FAILED) {
    tx.state = INS_TX_FAILED;
  } else {
    tx.state = INS_TX_PAID; assert(ins_tx_upsert(&tx));
    if (state == INS_TX_REFUND_REVIEW) tx.state = INS_TX_REFUND_REVIEW;
    else { tx.state = INS_TX_DISPENSING; tx.delivered_ml = delivered; assert(ins_tx_upsert(&tx)); tx.state = INS_TX_DONE; }
  }
  tx.delivered_ml = delivered;
  assert(ins_tx_upsert(&tx));
  return tx;
}

int main() {
  assert(ins_services_begin());
  assert(ins_auth_set_pin("123456"));
  assert(ins_auth_verify_pin("123456") == INS_AUTH_OK);
  make_tx("RPT-DONE-01", 9500, 19000, INS_TX_DONE, 18500);
  make_tx("RPT-FAIL-01", 5000, 10000, INS_TX_FAILED, 0);
  make_tx("RPT-REVIEW-01", 2500, 5000, INS_TX_REFUND_REVIEW, 1200);

  ins_tx_report_t report{};
  assert(ins_tx_report_read(&report));
  assert(report.total_records == 3);
  assert(report.done_count == 1);
  assert(report.failed_count == 1);
  assert(report.review_count == 1);
  assert(report.completed_revenue == 9500);
  assert(report.review_amount == 2500);
  assert(report.delivered_ml == 19700);
  assert(report.unreadable_records == 0);

  ins_storage_health_t health{};
  assert(ins_storage_health_read(&health));
  assert(health.transaction_ok && health.audit_ok);
  assert(health.transaction_valid == 3 && health.transaction_corrupt == 0);
  assert(health.audit_valid > 0 && health.audit_corrupt == 0);
  std::puts("v14 transaction report/storage health test PASS");
}
