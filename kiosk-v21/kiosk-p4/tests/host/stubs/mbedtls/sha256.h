#pragma once
#include <stddef.h>
#include <stdint.h>
static inline int mbedtls_sha256(const unsigned char*,size_t,unsigned char out[32],int){for(int i=0;i<32;i++)out[i]=(unsigned char)i;return 0;}
