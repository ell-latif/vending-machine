#include "src/app/insaf_services.h"
#include <cassert>
#include <cstdio>
int main(){
 assert(ins_services_begin());
 ins_transaction_t t{};
 std::snprintf(t.order_id,sizeof(t.order_id),"P4-TEST-0001");
 t.amount=9500; t.target_ml=19000; t.package_id=0; t.state=INS_TX_PENDING;
 assert(ins_tx_upsert(&t));
 t.state=INS_TX_PAID; assert(ins_tx_upsert(&t));
 t.state=INS_TX_DISPENSING; t.delivered_ml=1000; assert(ins_tx_upsert(&t));
 t.delivered_ml=2000; assert(ins_tx_upsert(&t));
 t.state=INS_TX_DONE; t.delivered_ml=19000; assert(ins_tx_upsert(&t));
 t.state=INS_TX_DISPENSING; assert(!ins_tx_upsert(&t));
 t.state=INS_TX_DONE; t.delivered_ml=18000; assert(!ins_tx_upsert(&t));
 ins_transaction_t out{}; assert(ins_tx_read_latest(0,&out));
 assert(out.state==INS_TX_DONE && out.delivered_ml==19000);
 uint8_t good=0,bad=0; assert(ins_tx_journal_health(&good,&bad)); assert(good==1 && bad==0);
 std::puts("v9 transaction transition/journal test PASS");
}
