#pragma once
#include <string.h>
#include <unistd.h>
#define PROP_VALUE_MAX 92
static int __system_property_get(const char *name,char *value){
 (void)name;
 strcpy(value,!access("/ready",F_OK)?"ready":"init_done");
 return (int)strlen(value);
}
