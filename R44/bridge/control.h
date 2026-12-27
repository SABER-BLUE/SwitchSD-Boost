// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>
#define CT_MAGIC 0x32435453u
#define CT_BUSY 0xfffffff0u
#define CT_NONE 0xffffffffu
enum { C_SLEEP=1,C_TIMER,C_DIM,C_RESTORE,C_RUMBLE,C_READ,C_DISARM };
typedef struct {
    uint32_t h0,h1,magic,token,level,ack,result,focus;     // 0..7
    uint32_t wake,battery,charger,skin,brightness,cpu,gpu,emc; // 8..15
    uint32_t sdclk,mmcclk,opmode,alarm,delay,cleanup,app,pad; // 16..23
    uint32_t serial,command,param,mode,health,alarmrc,clockrc,probe; // 24..31
} Control;
_Static_assert(sizeof(Control)==128,"control layout");
static inline int permitted(unsigned level,unsigned op,unsigned arg){
    if(!level || level>2 || op<1 || op>C_DISARM)return 0;
    if(op==C_TIMER)return level==2 && arg>=1 && arg<=30;
    if(op==C_DIM)return arg>=20 && arg<=90;
    return arg==0;
}
