#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char state[12];
    char msg[64];
    char fw[24];
    uint32_t ml;
    uint32_t updated_ms;
    bool linked;
} mesin_status_t;

void mesin_begin(void);
void mesin_poll(void);
bool mesin_send_dispense(uint32_t ml, const char *order_id);
bool mesin_send_stop(void);
bool mesin_request_status(void);
const mesin_status_t *mesin_get(void);

#ifdef __cplusplus
}
#endif
