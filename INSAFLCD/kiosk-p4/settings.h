#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SETTINGS_MAX_PRODUCTS 6
#define SETTINGS_PIN_LEN 4

typedef struct {
    char sku[24];
    char label[40];
    int ml;
    int price;
    int volume_id;
} settings_product_t;

typedef struct {
    settings_product_t products[SETTINGS_MAX_PRODUCTS];
    int product_count;
    int rate_ml;     /* kelipatan custom, min 50 */
    int rate_price;  /* Rp per rate_ml */
    int tank_ml;
    char pin[SETTINGS_PIN_LEN + 1];
    char device_id[40];
    char server_base[80];
    int offline;     /* 1 = sembunyikan QRIS */
    char wifi_ssid[33];
    char wifi_pass[65];
} settings_t;

void settings_begin(void);
settings_t *settings_get(void);
void settings_save(void);
void settings_reset_defaults(void);

bool settings_set_product(int index, const char *label, int ml, int price);
bool settings_add_product(const char *label, int ml, int price);
bool settings_remove_product(int index);
int settings_price_for_custom_ml(int ml);

#ifdef __cplusplus
}
#endif
