#pragma once

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ID mesin, email, dan sandi yang terakhir disimpan. Sandi tetap di NVS seperti WiFi. */
void insaf_session_load(char *device, size_t device_n, char *email, size_t email_n, char *pass, size_t pass_n);

/* Login ke https://app.insaf.id/api/login. Butuh WiFi. Hasilnya dibaca lewat insaf_status. */
bool insaf_login_start(const char *device, const char *email, const char *pass);
void insaf_logout(void);
bool insaf_busy(void);
const char *insaf_status(void);
bool insaf_logged_in(void);
const char *insaf_user_name(void);
int insaf_user_id(void);
const char *insaf_device_id(void);
const char *insaf_token(void);

#ifdef __cplusplus
}
#endif
