// SPDX-License-Identifier: GPL-2.0-only
// All accesses under lock. Never dispatch a hardware request from the bridge.
#include "control.h"
static Control agent;
static uint64_t seen,expires;
static unsigned ticket,op,value,delivered;
static uint64_t last_pc;
static int link_ok(uint64_t now){
    return heartbeat && now-heartbeat<1500 && !err && hist.mode==104 &&
        !hist.rejects && !hist.failed && !hist.guards && !hist.aborts && !hist.raw_irq;
}
static void poll_agent(Control *q){
    uint64_t now=ms();
    if(q->token!=agent.token || !q->level || !q->focus){
        ticket=0;delivered=0;
    }
    if(now>=expires || q->ack>=ticket)ticket=0;
    agent=*q;seen=now;
    q->mode=hist.mode;q->health=link_ok(now) && usb_phase==2 && last_pc && now-last_pc<1200;
    q->serial=q->command=q->param=0;
    if(ticket && ticket==q->ack+1 && permitted(q->level,op,value) &&
       (q->health || op==C_DISARM || op==C_RESTORE)){
        q->serial=ticket;q->command=op;q->param=value;
        delivered=ticket;ticket=0;
    }
}
static void usb_control(Frame *f,const Poll *p){
    if(p->pad[2]!=CT_MAGIC || f->version!=3)return;
    const uint64_t now=ms();
    last_pc=now;
    unsigned id=p->pad[4],cmd=p->pad[5],arg=p->pad[6];
    uint32_t age=seen && now-seen<UINT32_MAX?(uint32_t)(now-seen):UINT32_MAX;
    // Session, driver boot, agent token, request ID and expiry all have to match.
    if(id && id==agent.ack+1 && id!=delivered && !ticket && agent.token &&
       age<900 && agent.focus && p->pad[3]==agent.token && agent.result!=CT_BUSY &&
       p->pad[7]==session_id && p->boot==hist.boot && p->hi==hist.hi &&
       permitted(agent.level,cmd,arg) && (link_ok(now)||cmd==C_DISARM||cmd==C_RESTORE)){
        ticket=id;op=cmd;value=arg;expires=now+900;
    }
    uint32_t tail[36]={0};
    memcpy(tail,&agent,sizeof(agent));
    tail[32]=age;tail[33]=ticket;tail[34]=delivered;tail[35]=CT_MAGIC;
    memcpy((uint8_t*)f+940*4,tail,sizeof(tail));
}
