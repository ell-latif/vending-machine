#include "qris.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>

static uint16_t crc16_ccitt_false(const char *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint8_t)data[i] << 8);
        for (int b = 0; b < 8; b++) {
            if (crc & 0x8000) {
                crc = (uint16_t)((crc << 1) ^ 0x1021);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

static bool tlv_next(const char *s, size_t n, size_t *pos, char id[3], char *val, size_t val_max, size_t *val_len)
{
    if (*pos + 4 > n) {
        return false;
    }
    id[0] = s[*pos];
    id[1] = s[*pos + 1];
    id[2] = '\0';
    if (!isdigit((unsigned char)id[0]) || !isdigit((unsigned char)id[1])) {
        return false;
    }
    int len = (s[*pos + 2] - '0') * 10 + (s[*pos + 3] - '0');
    if (len < 0 || *pos + 4 + (size_t)len > n) {
        return false;
    }
    if ((size_t)len + 1 > val_max) {
        return false;
    }
    memcpy(val, s + *pos + 4, (size_t)len);
    val[len] = '\0';
    *val_len = (size_t)len;
    *pos += 4 + (size_t)len;
    return true;
}

static bool append_tlv(char *dst, size_t dst_len, size_t *used, const char *id, const char *val)
{
    size_t vlen = strlen(val);
    if (vlen > 99) {
        return false;
    }
    char chunk[8 + 100];
    int n = snprintf(chunk, sizeof chunk, "%s%02u%s", id, (unsigned)vlen, val);
    if (n < 0 || *used + (size_t)n + 1 > dst_len) {
        return false;
    }
    memcpy(dst + *used, chunk, (size_t)n);
    *used += (size_t)n;
    dst[*used] = '\0';
    return true;
}

bool qris_make_dynamic(const char *static_payload, int amount_idr, char *out, size_t out_len)
{
    if (!static_payload || !out || out_len < 32 || amount_idr <= 0) {
        return false;
    }

    /* Trim whitespace */
    while (*static_payload && isspace((unsigned char)*static_payload)) {
        static_payload++;
    }
    size_t slen = strlen(static_payload);
    while (slen > 0 && isspace((unsigned char)static_payload[slen - 1])) {
        slen--;
    }
    if (slen < 20 || strncmp(static_payload, "000201", 6) != 0) {
        return false;
    }

    /* Buang CRC lama (tag 63 di ujung) bila ada */
    if (slen >= 8 && static_payload[slen - 8] == '6' && static_payload[slen - 7] == '3' &&
        static_payload[slen - 6] == '0' && static_payload[slen - 5] == '4') {
        slen -= 8;
    }

    char amt[16];
    snprintf(amt, sizeof amt, "%d", amount_idr);

    char tmp[512];
    size_t used = 0;
    tmp[0] = '\0';

    size_t pos = 0;
    bool saw54 = false;
    while (pos < slen) {
        char id[3];
        char val[128];
        size_t vlen = 0;
        size_t before = pos;
        if (!tlv_next(static_payload, slen, &pos, id, val, sizeof val, &vlen)) {
            /* Salin sisa mentah jika parse gagal di tengah */
            if (before < slen && used + (slen - before) + 1 <= sizeof tmp) {
                memcpy(tmp + used, static_payload + before, slen - before);
                used += slen - before;
                tmp[used] = '\0';
            }
            break;
        }

        if (strcmp(id, "01") == 0) {
            if (!append_tlv(tmp, sizeof tmp, &used, "01", "12")) {
                return false;
            }
            continue;
        }
        if (strcmp(id, "54") == 0) {
            if (!append_tlv(tmp, sizeof tmp, &used, "54", amt)) {
                return false;
            }
            saw54 = true;
            continue;
        }
        if (strcmp(id, "63") == 0) {
            continue;
        }

        /* Sisipkan amount sebelum country (58) bila belum ada tag 54 */
        if (!saw54 && strcmp(id, "58") == 0) {
            if (!append_tlv(tmp, sizeof tmp, &used, "54", amt)) {
                return false;
            }
            saw54 = true;
        }

        if (!append_tlv(tmp, sizeof tmp, &used, id, val)) {
            return false;
        }
    }

    if (!saw54) {
        if (!append_tlv(tmp, sizeof tmp, &used, "54", amt)) {
            return false;
        }
    }

    /* CRC atas seluruh string + header 6304 */
    if (used + 8 + 1 > out_len || used + 4 + 1 > sizeof tmp) {
        return false;
    }
    memcpy(tmp + used, "6304", 4);
    uint16_t crc = crc16_ccitt_false(tmp, used + 4);
    char crc_hex[5];
    snprintf(crc_hex, sizeof crc_hex, "%04X", (unsigned)crc);

    if (used + 8 + 1 > out_len) {
        return false;
    }
    memcpy(out, tmp, used);
    memcpy(out + used, "6304", 4);
    memcpy(out + used + 4, crc_hex, 4);
    out[used + 8] = '\0';
    return true;
}
