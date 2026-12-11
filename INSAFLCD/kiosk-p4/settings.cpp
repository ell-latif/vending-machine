#include "settings.h"

#include <Preferences.h>
#include <stdio.h>
#include <string.h>

static Preferences prefs;
static settings_t S;

static void set_defaults(void)
{
    memset(&S, 0, sizeof S);
    S.product_count = 3;
    snprintf(S.products[0].sku, sizeof S.products[0].sku, "19L");
    snprintf(S.products[0].label, sizeof S.products[0].label, "Galon penuh");
    S.products[0].ml = 19000;
    S.products[0].price = 9500;
    snprintf(S.products[1].sku, sizeof S.products[1].sku, "10L");
    snprintf(S.products[1].label, sizeof S.products[1].label, "Setengah galon");
    S.products[1].ml = 10000;
    S.products[1].price = 5000;
    snprintf(S.products[2].sku, sizeof S.products[2].sku, "5L");
    snprintf(S.products[2].label, sizeof S.products[2].label, "Jeriken kecil");
    S.products[2].ml = 5000;
    S.products[2].price = 2500;
    S.rate_ml = 50;
    S.rate_price = 100;
    S.tank_ml = 100000;
    snprintf(S.pin, sizeof S.pin, "2580");
    snprintf(S.device_id, sizeof S.device_id, "device002");
    snprintf(S.server_base, sizeof S.server_base, "https://app.insaf.id/api");
    S.offline = 0;
    S.wifi_ssid[0] = '\0';
    S.wifi_pass[0] = '\0';
}

void settings_reset_defaults(void)
{
    set_defaults();
    settings_save();
}

void settings_begin(void)
{
    set_defaults();
    if (!prefs.begin("insaf", false)) {
        return;
    }
    S.product_count = prefs.getInt("nprod", S.product_count);
    if (S.product_count < 0 || S.product_count > SETTINGS_MAX_PRODUCTS) {
        S.product_count = 3;
    }
    for (int i = 0; i < S.product_count; i++) {
        char k[16];
        snprintf(k, sizeof k, "p%d_sku", i);
        String sku = prefs.getString(k, S.products[i].sku);
        snprintf(S.products[i].sku, sizeof S.products[i].sku, "%s", sku.c_str());
        snprintf(k, sizeof k, "p%d_lab", i);
        String lab = prefs.getString(k, S.products[i].label);
        snprintf(S.products[i].label, sizeof S.products[i].label, "%s", lab.c_str());
        snprintf(k, sizeof k, "p%d_ml", i);
        S.products[i].ml = prefs.getInt(k, S.products[i].ml);
        snprintf(k, sizeof k, "p%d_rp", i);
        S.products[i].price = prefs.getInt(k, S.products[i].price);
        snprintf(k, sizeof k, "p%d_vid", i);
        S.products[i].volume_id = prefs.getInt(k, 0);
    }
    S.rate_ml = prefs.getInt("rate_ml", S.rate_ml);
    S.rate_price = prefs.getInt("rate_rp", S.rate_price);
    S.tank_ml = prefs.getInt("tank_ml", S.tank_ml);
    S.offline = prefs.getInt("offline", S.offline);
    String pin = prefs.getString("pin", S.pin);
    snprintf(S.pin, sizeof S.pin, "%s", pin.c_str());
    String did = prefs.getString("device_id", S.device_id);
    snprintf(S.device_id, sizeof S.device_id, "%s", did.c_str());
    String srv = prefs.getString("server", S.server_base);
    snprintf(S.server_base, sizeof S.server_base, "%s", srv.c_str());
    String wssid = prefs.getString("wifi_ssid", S.wifi_ssid);
    snprintf(S.wifi_ssid, sizeof S.wifi_ssid, "%s", wssid.c_str());
    String wpass = prefs.getString("wifi_pass", S.wifi_pass);
    snprintf(S.wifi_pass, sizeof S.wifi_pass, "%s", wpass.c_str());

    if (S.rate_ml < 50 || S.rate_ml % 50) {
        S.rate_ml = 50;
    }
    if (strlen(S.pin) != SETTINGS_PIN_LEN) {
        snprintf(S.pin, sizeof S.pin, "2580");
    }
    prefs.end();
}

void settings_save(void)
{
    if (!prefs.begin("insaf", false)) {
        return;
    }
    prefs.putInt("nprod", S.product_count);
    for (int i = 0; i < S.product_count; i++) {
        char k[16];
        snprintf(k, sizeof k, "p%d_sku", i);
        prefs.putString(k, S.products[i].sku);
        snprintf(k, sizeof k, "p%d_lab", i);
        prefs.putString(k, S.products[i].label);
        snprintf(k, sizeof k, "p%d_ml", i);
        prefs.putInt(k, S.products[i].ml);
        snprintf(k, sizeof k, "p%d_rp", i);
        prefs.putInt(k, S.products[i].price);
        snprintf(k, sizeof k, "p%d_vid", i);
        prefs.putInt(k, S.products[i].volume_id);
    }
    prefs.putInt("rate_ml", S.rate_ml);
    prefs.putInt("rate_rp", S.rate_price);
    prefs.putInt("tank_ml", S.tank_ml);
    prefs.putInt("offline", S.offline);
    prefs.putString("pin", S.pin);
    prefs.putString("device_id", S.device_id);
    prefs.putString("server", S.server_base);
    prefs.putString("wifi_ssid", S.wifi_ssid);
    prefs.putString("wifi_pass", S.wifi_pass);
    prefs.end();
}

settings_t *settings_get(void)
{
    return &S;
}

bool settings_set_product(int index, const char *label, int ml, int price)
{
    if (index < 0 || index >= S.product_count) {
        return false;
    }
    if (!label || ml < 1 || ml > 20000 || price < 0) {
        return false;
    }
    snprintf(S.products[index].label, sizeof S.products[index].label, "%s", label);
    S.products[index].ml = ml;
    S.products[index].price = price;
    return true;
}

bool settings_add_product(const char *label, int ml, int price)
{
    if (S.product_count >= SETTINGS_MAX_PRODUCTS) {
        return false;
    }
    if (!label || ml < 1 || ml > 20000 || price < 0) {
        return false;
    }
    int i = S.product_count++;
    snprintf(S.products[i].sku, sizeof S.products[i].sku, "local-%d", (int)(millis() & 0xffff));
    snprintf(S.products[i].label, sizeof S.products[i].label, "%s", label);
    S.products[i].ml = ml;
    S.products[i].price = price;
    S.products[i].volume_id = 0;
    return true;
}

bool settings_remove_product(int index)
{
    if (index < 0 || index >= S.product_count || S.product_count < 1) {
        return false;
    }
    for (int i = index; i < S.product_count - 1; i++) {
        S.products[i] = S.products[i + 1];
    }
    S.product_count--;
    return true;
}

int settings_price_for_custom_ml(int ml)
{
    if (ml < S.rate_ml) {
        ml = S.rate_ml;
    }
    int steps = (ml + S.rate_ml - 1) / S.rate_ml;
    return steps * S.rate_price;
}
