// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string.h>
#define BOOT44_PATH "/S166.BOT"
static inline void boot_page44(void *dst,int on){
    char *p=(char*)dst;
    memset(p,' ',512);
    memcpy(p,on?"S166-BOOT1:10":"S166-BOOT1:01",13);
    p[511]=10;
}
static inline int boot_mode44(const void *src){
    const char *p=(const char*)src;
    if(p[511]!=10)return -1;
    for(int i=13;i<511;i++)if(p[i]!=' ')return -1;
    return !memcmp(p,"S166-BOOT1:10",13)?1:!memcmp(p,"S166-BOOT1:01",13)?0:-1;
}
