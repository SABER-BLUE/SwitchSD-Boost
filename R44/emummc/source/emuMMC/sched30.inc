// SPDX-License-Identifier: GPL-2.0-only
// No FS, new handles, allocation or sleep. Counters are in 19.2 MHz ticks.
// Enclose the whole sample in a wall-clock bracket. A large bracket
// makes the CPU attribution uncertain, even if GetInfo succeeded.
extern unsigned schedThread30(uint64_t*,unsigned);
extern unsigned schedTicks30(uint64_t*,unsigned,unsigned,uint64_t);
extern unsigned schedCore30(void);
static unsigned workerBeat30;
static unsigned us30(uint64_t n){
    return n>82463372064ULL ? UINT32_MAX : (unsigned)(n*5/96);
}
// Kernel GetInfo 10 is local to the calling core. Keep both counter
// reads outside command loops and discard failed or migrated samples.
uint64_t idle38(void){
    uint64_t idle=0;
    if(schedCore30()!=3 || schedTicks30(&idle,10,0,UINT64_MAX) ||
       schedCore30()!=3)return UINT64_MAX;
    return idle;
}
void reportIdle38(uint64_t start){
    uint64_t end=idle38();
    unsigned dt=(start==UINT64_MAX || end==UINT64_MAX || end<start)?0xffffffu:us30(end-start);
    uint64_t now=armTicksToNs(armGetSystemTick())/1000;
    Row r={.lo=(unsigned)now,.hi=(unsigned)(now>>32),.kind=EV_INIT,
           .arg=0x39000000u|(dt>0xffffffu?0xffffffu:dt)};
    put_record(&r);
}
// One producer on core 3. Observe existing loops without extra wakeups.
// A sample is usable only if the writer did not lap the reader.
static uint64_t beatTicks37[128];
static void beat37(uint64_t tick){
    unsigned seq=__atomic_load_n(&workerBeat30,__ATOMIC_RELAXED);
    __atomic_store_n(&beatTicks37[seq&127],tick,__ATOMIC_RELAXED);
    __atomic_store_n(&workerBeat30,seq+1,__ATOMIC_RELEASE);
}
static unsigned gap37(const Stamp30 *a,const Stamp30 *b){
    unsigned n=b->beats-a->beats;
    if(n>=128 || b->tick<a->tick)return 65535;
    uint64_t last=a->tick,peak=0;
    for(unsigned j=0;j<n;j++){
        uint64_t v=__atomic_load_n(&beatTicks37[(a->beats+j)&127],__ATOMIC_ACQUIRE);
        if(v<=last || v>b->tick)continue;
        if(v-last>peak)peak=v-last;
        last=v;
    }
    if(__atomic_load_n(&workerBeat30,__ATOMIC_ACQUIRE)-a->beats>=128)return 65535;
    if(b->tick-last>peak)peak=b->tick-last;
    unsigned units=us30(peak)/10;
    return units<65534?units:65534;
}
// Only active inside v4_probe under the existing serialized SD lock.
// No GetInfo, thread ID or core query per sector. Parent spans retain CPU time.
static struct {
    uint64_t start,last,peak;
    unsigned stage,part,slow,beats;
} io32;
void begin32(unsigned stage){
    io32.stage=stage;
    io32.peak=io32.part=io32.slow=0;
    io32.beats=__atomic_load_n(&workerBeat30,__ATOMIC_RELAXED);
    io32.start=io32.last=armGetSystemTick();
}
void point32(unsigned next){
    if(!io32.stage)return;
    uint64_t now=armGetSystemTick();
    if(now>=io32.last && now-io32.last>io32.peak){
        io32.peak=now-io32.last;io32.slow=io32.part;
    }
    io32.last=now;io32.part=next;
}
void finish32(void){
    point32(0);
    unsigned k=io32.stage;
    io32.stage=0;
    if(!k || io32.last<io32.start || io32.last-io32.start<28800)return;
    uint64_t t=armTicksToNs(io32.last)/1000;
    unsigned loops=__atomic_load_n(&workerBeat30,__ATOMIC_RELAXED)-io32.beats;
    Row r={.lo=(unsigned)t,.hi=(unsigned)(t>>32),.kind=EV_SPAN30,
        .arg=k|(loops<<8),.flags=us30(io32.last-io32.start),.src=us30(io32.peak),
        .lines=0xffff0032u,.power_irq=io32.slow};
    put_record(&r);
}
// Serialize with existing SD I/O. Never touch the controller or wait for
// the receiver. Reserve slots 80..83 for ordinary commands after transitions.
static uint64_t until40,initial_idle40;
static unsigned left40;
unsigned dmaPoll40;
static Stamp30 io_start40;
unsigned begin40(unsigned k){
    if(!left40 || io32.stage || armGetSystemTick()>=until40)return 0;
    left40--;dmaPoll40=0;
    initial_idle40=idle38();
    stamp30(&io_start40);
    begin32(k);
    return k;
}
void finish40(unsigned k){
    unsigned polls=dmaPoll40;
    finish32();
    if(io32.last-io32.start>=28800){
        span30(&io_start40,k,polls);
        if(io32.last-io32.start>=96000)reportIdle38(initial_idle40);
    }
}
void stamp30(Stamp30 *p){
    uint64_t a=armGetSystemTick();
    p->beats=__atomic_load_n(&workerBeat30,__ATOMIC_ACQUIRE);
    p->core=schedCore30();
    p->rc=schedThread30(&p->tid,0xffff8000u);
    if(!p->rc)p->rc=schedTicks30(&p->cpu,25,0xffff8000u,UINT64_MAX);
    if(p->rc)p->cpu=p->tid=0;
    p->tick=armGetSystemTick();
    p->edge=us30(p->tick-a);
}
void span30(Stamp30 *a,unsigned stage,unsigned aux){
    Stamp30 b;
    stamp30(&b);
    if(stage==20 || stage==29 || stage==30){
        until40=b.tick+19200000;left40=64;
    }
    uint64_t t=armTicksToNs(b.tick)/1000;
    unsigned rc=a->rc?a->rc:b.rc;
    if(!rc && a->tid!=b.tid)rc=0xffff0001;
    if(!rc && (b.cpu<a->cpu || b.tick<a->tick))rc=0xffff0002;
    unsigned wall=us30(b.tick-a->tick);
    unsigned cpu=rc?0:us30(b.cpu-a->cpu);
    unsigned edge=a->edge>b.edge?a->edge:b.edge;
    // Stage IDs 64..119 are individual sectors/bursts. Suppress short
    // samples to protect ring capacity, keep all parent intervals.
    if(stage<64 || wall>=1500 || edge>=500){
        Row r={.lo=(unsigned)t,.hi=(unsigned)(t>>32),.kind=EV_SPAN30,.arg=stage|((b.beats-a->beats)<<8),
            .flags=wall,.src=cpu,.hc_clk=(a->core&15)|((b.core&15)<<4)|
               ((edge>0xffffff?0xffffff:edge)<<8),.ven=(unsigned)a->tid,.lines=rc,.power_irq=aux};
        put_record(&r);
        if(wall>=50000 && b.tick>=a->tick){
            Row observer={.lo=r.lo,.hi=r.hi,.kind=EV_INIT,
                .arg=0x38000000u|((stage&255)<<16)|gap37(a,&b)};
            put_record(&observer);
        }
    }
    *a=b;
}
