#pragma once
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif
#define INS_COL_PRIMARY 0x2563EB
#define INS_COL_NAVY 0x0F172A
#define INS_COL_BG 0xF8FAFC
#define INS_COL_CARD 0xFFFFFF
#define INS_COL_TEXT 0x1E293B
#define INS_COL_MUTED 0x64748B
#define INS_COL_LINE 0xE2E8F0
#define INS_COL_SUCCESS 0x10B981
#define INS_COL_WARNING 0xF59E0B
#define INS_COL_DANGER 0xF43F5E
void ins_ui_theme_init(void);
#ifdef __cplusplus
}
#endif
