// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string.h>
#include "../emummc/source/emuMMC/rec.h"
#define HISTORY 4096u
typedef struct { RecWord tag,nonce,boot,hi,ack,pad[10],check; } Poll;
typedef struct {
    RecWord tag,nonce,boot,hi,live,count,last,lost,session,head,age,mode,rc,oldest,version,check;
    Row fault,rows[79];
    RecWord diag[48];
} Frame;
_Static_assert(sizeof(Poll)==64 && sizeof(Frame)==4096,"USB layout");
// Keep four independent windows even after the circular stream wraps.
enum { FIRST, DDR, FS, UNPLUG, NWIN };
typedef struct { unsigned at,n; Row rows[48]; } Window;
static struct {
    Window w[NWIN];
    unsigned last_reason,last_irq,rejects,failed,guards,checks,raw_irq,holes,highwater,aborts,lastblock;
    Row data[HISTORY],fault;
    unsigned begin,n,boot,hi,head,last,lost,mode;
} hist;
static unsigned digest(const void *data,unsigned size){
    const unsigned char *p=data;
    unsigned h=2166136261u;
    for(unsigned i=0;i<size;i++)if(i<60 || i>=64)h=(h^p[i])*16777619u;
    return h;
}
static void remember(unsigned slot){
    Window *w=hist.w+slot;
    w->at=hist.head;
    w->n=hist.n<32?hist.n:32;
    for(unsigned i=0;i<w->n;i++)w->rows[i]=hist.data[(hist.begin+hist.n-w->n+i)%HISTORY];
}
static void observe(const Row *r){
    for(unsigned i=0;i<NWIN;i++){
        Window *w=hist.w+i;
        if(w->at && w->n<48)w->rows[w->n++]=*r;
    }
    if(r->kind==EV_BLOCK){hist.rejects++;hist.lastblock=r->arg;}
    if(r->kind==EV_ABORT)hist.aborts++;
    if(r->kind==EV_FAIL)hist.failed++;
    if(r->kind==EV_GUARD)hist.guards++;
    if(r->kind==EV_CHECK)hist.checks++;
    if(r->kind==EV_RAW_IRQ){hist.raw_irq++;hist.last_irq=r->arg;}
    if(r->kind==EV_REASON)hist.last_reason=r->arg;
    if(fault_row(r)){
        if(!hist.fault.seq){hist.fault=*r;remember(FIRST);}
        if(r->mode==166 && !hist.w[DDR].at)remember(DDR);
        if((r->kind==EV_BLOCK || r->kind==EV_ABORT) &&
            (!hist.w[FS].at || r->kind==EV_ABORT || hist.head-hist.w[FS].at>=48))remember(FS);
    }
}
static int ingest(const Batch *b){
    if(b->h0 || b->h1!=54 || b->tag!=REC_TAG || b->count>4 || !(b->boot|b->boot_hi))return 0;
    for(unsigned i=0;i<b->count;i++){
        const Row *r=b->rows+i;
        if(!r->seq || r->seq>b->last || !r->kind || r->kind>=EV_LIMIT ||
           (i && r->seq!=b->rows[i-1].seq+1))return 0;
    }
    if(b->boot!=hist.boot || b->boot_hi!=hist.hi){
        memset(&hist,0,sizeof(hist));
        hist.boot=b->boot;hist.hi=b->boot_hi;
    }
    if(b->last<hist.head)return 0;
    hist.last=b->last;hist.lost=b->lost;
    for(unsigned i=0;i<b->count;i++){
        const Row *r=b->rows+i;
        if(r->seq<=hist.head)continue;
        if(hist.n==HISTORY){hist.begin=(hist.begin+1)%HISTORY;hist.n--;}
        hist.data[(hist.begin+hist.n++)%HISTORY]=*r;
        hist.holes+=r->seq-hist.head-1;
        hist.head=r->seq;
        if(r->mode)hist.mode=r->mode;
        observe(r);
    }
    unsigned lag=b->last-hist.head;
    if(lag>hist.highwater)hist.highwater=lag;
    return 1;
}
// Host cursor is read-only, never advances or erases module history.
static void snapshot(Frame *f,const Poll *q){
    f->tag=REC_WIRE;f->version=2;f->nonce=q->nonce;f->boot=hist.boot;f->hi=hist.hi;
    f->last=hist.last;f->lost=hist.lost;f->head=hist.head;f->mode=hist.mode;
    f->fault=hist.fault;
    unsigned *a=f->diag;
    a[0]=hist.holes;a[1]=hist.highwater;a[2]=hist.failed;a[3]=hist.rejects;
    a[4]=hist.guards;a[5]=hist.checks;a[6]=hist.raw_irq;a[7]=hist.aborts;a[8]=hist.lastblock;
    for(unsigned j=0;j<NWIN;j++){
        Window *w=hist.w+j;
        if(!w->n)continue;
        a[9+3*j]=w->at;a[10+3*j]=w->rows[0].seq;a[11+3*j]=w->rows[w->n-1].seq;
    }
    if(!hist.n)return;
    f->oldest=hist.data[hist.begin].seq;
    unsigned ack=(q->boot==hist.boot && q->hi==hist.hi)?q->ack:0;
    // Merge immutable prefixes by sequence, including overlapping windows.
    // Data at or above oldest is always present in the main ring.
    if(ack<f->oldest-1){
        unsigned pos[NWIN]={0};
        while(f->count<79){
            const Row *next=NULL;
            for(unsigned j=0;j<NWIN;j++){
                const Window *w=hist.w+j;
                while(pos[j]<w->n && w->rows[pos[j]].seq<=ack)pos[j]++;
                if(pos[j]==w->n)continue;
                const Row *r=w->rows+pos[j];
                if(r->seq<f->oldest && (!next || r->seq<next->seq))next=r;
            }
            if(!next)break;
            f->rows[f->count++]=*next;
            ack=next->seq;
        }
    }
    unsigned l=0,h=hist.n;
    while(l<h){
        unsigned m=(l+h)/2;
        if(hist.data[(hist.begin+m)%HISTORY].seq<=ack)l=m+1;else h=m;
    }
    while(l<hist.n && f->count<79)f->rows[f->count++]=hist.data[(hist.begin+l++)%HISTORY];
}
