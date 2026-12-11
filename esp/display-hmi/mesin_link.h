#pragma once
#include <Arduino.h>

struct MesinStatus {
  char state[12];
  char msg[64];
  char fw[24];
  uint32_t ml;
  uint32_t updatedMs;
  bool linked;
};

void mesinBegin();
void mesinPoll();
bool mesinSendDispense(uint32_t ml, const char *orderId);
bool mesinSendStop();
bool mesinRequestStatus();
const MesinStatus &mesinGet();
