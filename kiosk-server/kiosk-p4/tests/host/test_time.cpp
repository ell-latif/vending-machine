#include "src/app/insaf_services.h"
#include <cassert>
#include <cstdio>
int main() {
  assert(ins_services_begin());
  assert(!ins_time_is_valid());
  assert(ins_time_now_epoch() == 0);
  assert(!ins_time_set_epoch(100));
  assert(ins_time_set_epoch(1790000000UL));
  assert(ins_time_is_valid());
  uint32_t now = ins_time_now_epoch();
  assert(now >= 1790000000UL && now <= 1790000002UL);
  std::puts("v15 time service test PASS");
}
