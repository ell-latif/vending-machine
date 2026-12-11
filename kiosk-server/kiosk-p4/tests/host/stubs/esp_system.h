#pragma once
#include <stdint.h>
inline uint32_t esp_random(){static uint32_t x=1;return ++x;}
