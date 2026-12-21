// SPDX-License-Identifier: GPL-2.0-only
// Only a complete, freshly written S166.REQ can request a mode change.
static u32 config_sector, up_requests, last_id, last_op, result166;
static u64 lower_started;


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
    if(!write || !ok || !custom_driver || !buf || length<(u64)count*512 ||
       !config_sector || config_sector<sector || config_sector-sector>=count)return;
    const char *p=(char*)buf+(u64)(config_sector-sector)*512;
    u32 id=0;
    if(!cmd166(p,&id) || !id || id!=(last_id==0xffffffffU ? 1U : last_id+1))return;
    if(!can_request() && !(p[8]=='0' && !deep.lower && !deep.idle_error && !deep.resume_reason && sd_storage.initialized)) {result166=12;last_id=id;last_op=0;return;}
    last_id=id;last_op=p[8]=='1'?166:104;
    up_requests++;
    unsigned speed=sd_storage.csd.busspeed;
    if(speed!=104 && speed!=166){result166=13;return;}
    result166=0;
    if(speed==last_op){
        if(last_op==104)deep.cap=104;
        return;
    }
    deep.train_retry=deep.train_reason=0;
    deep.phase166=last_op==166?PH_ARM104:PH_LOWER;
    lower_started=get_tmr_us();
    deep.lower=last_op==166?ARM_ON166:LOWER_OFF166;
}
void boost_read_slice(void){}
