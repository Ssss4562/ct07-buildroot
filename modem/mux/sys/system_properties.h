#pragma once
#define PROP_VALUE_MAX 92
static inline int __system_property_get(const char *k,char *v){(void)k;*v=0;return 0;}
static inline int __system_property_set(const char *k,const char *v){(void)k;(void)v;return 0;}
