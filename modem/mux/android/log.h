#pragma once
// Never send the modem stream (phone numbers or SMS) to the system log.
#define LOG_ID_RADIO 1
#define ANDROID_LOG_DEBUG 3
static inline int __android_log_buf_print(int b,int l,const char *tag,const char *fmt,...){(void)b;(void)l;(void)tag;(void)fmt;return 0;}
