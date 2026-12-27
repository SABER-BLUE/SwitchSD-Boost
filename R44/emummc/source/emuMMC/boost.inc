// SPDX-License-Identifier: GPL-2.0-only
// Manual commands require a fresh write. An IPC wake consumes the existing
// verified DOWN marker without altering its on-disk sequence number.
#if (defined(SDREC) && !defined(DEEP_TEST)) || defined(TEST_IPC43)
extern unsigned take43(u64);
static bool virtual43;
#endif
static u32 config_sector, up_requests, last_id, last_op, result166;
static u64 lower_started;
#ifdef SDREC
static Stamp30 arm30;
#endif
static u32 cfg_sector26;
// This file never requests a mode change. Only a complete validated sector
// can change the next promotion. Both digits are bound to the same level.
static unsigned cfg26(const char *p){
    if(memcmp(p,"S166-N26:",9) || p[9]<'1' || p[9]>'6' ||
       p[9]+p[10]!='1'+'6' || p[511]!='\n')return 0;
    for(unsigned i=11;i<511;i++)if(p[i]!=' ')return 0;
    return p[9]-'0';
}


static int can_request(void);
static int cmd166(const char *p,u32 *id){
    if(memcmp(p,"S166-v1:",8) || (p[8]!='0' && p[8]!='1') || p[511]!='\n')return 0;
    u32 v=0,inv=0;
    for(int i=0;i<16;i++){
        unsigned c=(unsigned char)p[9+i];
        if(c>='0' && c<='9')c-='0';
        else if(c>='a' && c<='f')c=c-'a'+10;
        else return 0;
        if(i<8)v=(v<<4)|c;else inv=(inv<<4)|c;
    }
    for(int i=25;i<511;i++)if(p[i]!=' ')return 0;
    *id=v;
    return inv==~v;
}
static void boost_load(FIL *fp,char *b){
    if(config_sector)return;
    deep.cap=104;deep.minimum=8;deep.keep=1;
    if(f_open(fp,"/S166.REQ",FA_READ)!=FR_OK)return;
    UINT n=0;u32 id=0;
    int ok=f_size(fp)==512 && f_read(fp,b,1,&n)==FR_OK && n==1 &&
        f_read(fp,b+1,511,&n)==FR_OK && n==511 && cmd166(b,&id);
    u32 sector=fp->sect;
    if(f_close(fp)==FR_OK && ok){config_sector=sector;last_id=id;}
}
void boost_io(void *buf,u64 length,u32 sector,u32 count,bool write,u64 start,int ok){
    bool ipc=false;
#if (defined(SDREC) && !defined(DEEP_TEST)) || defined(TEST_IPC43)
    if(!write && ok && config_sector && sector<=config_sector && config_sector-sector<count &&
       last_id && last_op==104 && sd_storage.csd.busspeed==104 &&
       rec_gate27()==G_WAKE && take43(get_tmr_us())==last_id)ipc=true;
#endif
    if((!write && !ipc) || !ok || !custom_driver || !buf || length<(u64)count*512 ||
       !config_sector)return;
    if(write && cfg_sector26 && cfg_sector26>=sector && cfg_sector26-sector<count){
        unsigned level=cfg26((const char*)buf+(u64)(cfg_sector26-sector)*512);
        if(level && sd_storage.csd.busspeed==104 && can_request()){
#ifdef SDREC
            if(level!=deep.level26)invalidate29();
#endif
            deep.level26=level;
        }
    }
    if(config_sector<sector || config_sector-sector>=count)return;
    const char *p=(char*)buf+(u64)(config_sector-sector)*512;
    u32 id=0;
    if(!cmd166(p,&id) || !id)return;
    if(ipc){
        if(id!=last_id || p[8]!='0' || !can_request() || rec_gate27()!=G_WAKE)return;
    }else if(id!=(last_id==0xffffffffU ? 1U : last_id+1))return;
#if (defined(SDREC) && !defined(DEEP_TEST)) || defined(TEST_IPC43)
    virtual43=ipc;
#endif
    if(!can_request() && !(p[8]=='0' && !deep.lower && !deep.idle_error && !deep.resume_reason && sd_storage.initialized)) {result166=12;last_id=id;last_op=0;return;}
    last_id=id;last_op=(ipc || p[8]=='1')?166:104;
    up_requests++;
    unsigned speed=sd_storage.csd.busspeed;
    if(speed!=104 && speed!=166){result166=13;return;}
    result166=0;
    if(speed==last_op){
        if(last_op==104)deep.cap=104;
        return;
    }
    if(last_op==166){
        unsigned gate=rec_gate27();
        if(ipc && gate!=G_WAKE)gate=G_LOCK;
#if defined(SDREC) || defined(TEST_CACHE29)
        // Bind the ticket to the grant at submission. Never accept a
        // transition from manual READY to a sleep grant or vice versa.
        deep.wake29=gate==G_WAKE?1u:gate==G_READY?2u:0u;
        if(!deep.wake29)invalidate29();
#endif
        if(gate!=G_READY && gate!=G_WAKE){last_op=0;result166=30;return;}
    }
    deep.train_retry=deep.train_reason=0;
    deep.phase166=last_op==166?PH_ARM104:PH_LOWER;
    lower_started=get_tmr_us();
#ifdef SDREC
    stamp30(&arm30);
#endif
    deep.lower=last_op==166?ARM_ON166:LOWER_OFF166;
}
void boost_read_slice(void){}
