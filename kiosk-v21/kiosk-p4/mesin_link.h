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
    char order[32];
    uint32_t ml;             /* volume segmen dispense terakhir */
    uint32_t updated_ms;     /* millis() saat frame valid diterima */
    bool linked;
    bool command_pending;    /* dispense dikirim, menunggu state running */
    bool active;             /* siklus pengisian aktif */
} mesin_status_t;

void mesin_begin(void);
void mesin_poll(void);
bool mesin_send_dispense(uint32_t ml, const char *order_id);
bool mesin_send_stop(void);
bool mesin_request_status(void);
bool mesin_is_ready(void);
const mesin_status_t *mesin_get(void);

#ifdef __cplusplus
}
#endif
