// SPDX-License-Identifier: GPL-2.0-only
#pragma once
// Last 25 rows of a v3 frame, requested by the 1.1 SleepTrace PC client only.
#include <stdbool.h>
#include "control.h"
#include "desk.h"
#define SL_MAGIC 0x32504c53u
#define SL_INFO 0x53540002u
typedef struct { uint32_t magic,rc,head,count,hz,reserved[3],rows[36][8]; } SleepWire;
_Static_assert(sizeof(SleepWire)<=25*sizeof(Row),"SleepWire bounds");
static uint32_t kernel_head(uint32_t *head){
    uint64_t v=0;
    uint32_t rc=svcGetInfo(&v,SL_INFO,0,0);
    *head=0;
    if(rc)return rc;
    if((v>>32)!=SL_MAGIC)return 0xBAD10001;
    *head=(uint32_t)v;
    return 0;
}
static void sleep_packet(Frame *f,const Poll *p){
    if(p->pad[0]!=SL_MAGIC)return;
    SleepWire w={.magic=SL_MAGIC};
    f->version=3;
    if(f->count>54)f->count=54;
    // No changes to hist or the driver's cursor. Do not accept an address from USB.
    uint64_t hz=0;
    w.rc=kernel_head(&w.head);
    if(!w.rc)w.rc=svcGetInfo(&hz,SL_INFO,0,1);
    if(!w.rc && (!hz || hz>UINT32_MAX))w.rc=0xBAD10002;
    w.hz=(uint32_t)hz;
    uint32_t ack=p->pad[1];
    if(ack>w.head)ack=0;
    if(w.head-ack>512)ack=w.head-512;
    // Reserve the last two desktop rows for phase timings and CPU data.
    // Cursor-based paging returns the remaining events on the next poll.
    unsigned limit=p->pad[2]==DESK_MAGIC && p->pad[9]==0x33325043u?28u:
        (p->pad[2]==CT_MAGIC||p->pad[2]==DESK_MAGIC)?32u:36u;
    unsigned group43=p->pad[8]>>24;
    bool core43=group43>=0x43 && group43<=0x46;
    bool slow42=(p->pad[8]>>24)==0x42;
    if(limit==28 && !w.rc && !p->pad[5] && (core43 || slow42 || (p->pad[8]>>24)==0x41)){
        unsigned root=slow42?8192:4096,cap=slow42?256:512;
        if(core43){root=12288+(group43-0x43)*1024;cap=128;}
        limit=23;
        uint32_t *h=w.rows[23];
        uint64_t v=0;
        h[0]=core43?0x43434350u+group43-0x43:slow42?0x42324353u:0x41314353u;
        h[3]=svcGetInfo(&v,SL_INFO,0,root);
        if(!h[3] && (v>>32)!=h[0])h[3]=0xBAD14101;
        if(!h[3]){
            h[1]=(uint32_t)v;
            unsigned left=(h[1]-p->pad[8])&0xffffffu;
            if(left>h[1])left=h[1];
            if(left>cap)left=cap;
            while(left && h[2]<4){
                unsigned n=h[1]-left+1,base=root+1+4*(n&(cap-1));
                uint64_t data[4]={0},end=0;
                for(unsigned j=0;j<4;j++)
                    if((h[3]=svcGetInfo(&data[j],SL_INFO,0,base+j)))break;
                if(h[3] || (h[3]=svcGetInfo(&end,SL_INFO,0,base)))break;
                if((uint32_t)data[0]!=n || data[0]!=end)break;
                memcpy(w.rows[24+h[2]],data,sizeof(data));
                h[2]++;left--;
            }
        }
    }
    while(!w.rc && ack<w.head && w.count<limit){
        const uint32_t n=ack+1;
        const uint32_t base=2+4*(n&511);
        uint64_t data[4]={0},end=0;
        for(unsigned j=0;j<4;j++){
            w.rc=svcGetInfo(&data[j],SL_INFO,0,base+j);
            if(w.rc)break;
        }
        if(w.rc)break;
        w.rc=svcGetInfo(&end,SL_INFO,0,base);
        if(w.rc || (uint32_t)data[0]!=n || data[0]!=end)break;
        memcpy(w.rows[w.count++],data,sizeof(data));
        ack=n;
    }
    memset((unsigned char*)f+offsetof(Frame,rows)+54*sizeof(Row),0,25*sizeof(Row));
    memcpy((unsigned char*)f+offsetof(Frame,rows)+54*sizeof(Row),&w,sizeof(w));
}
