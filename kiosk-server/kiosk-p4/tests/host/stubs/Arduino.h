#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <chrono>
using std::size_t;
inline uint32_t millis(){ static uint32_t t=1000; return t+=10; }
inline size_t strlcpy(char *dst,const char *src,size_t n){ size_t l=std::strlen(src); if(n){size_t c=l<n-1?l:n-1; std::memcpy(dst,src,c);dst[c]=0;} return l; }
