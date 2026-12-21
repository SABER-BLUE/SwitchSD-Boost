// SPDX-License-Identifier: GPL-2.0-only
#define REPEAT_TEST
#include "check.c"
static void boot104(void){
    opened();config_sector=10;last_id=last_op=result166=0;
    deep.cap=104;deep.minimum=8;
}
static void up(unsigned id){
    probes=0;req(id,1);assert(step()&&v2.armed);
    finish_read();assert(step()&&v2.state==4);
}
#ifndef TEST_WAKE
int main(void){
    boot104();
    for(unsigned id=1;id<=2000;id+=2){
        up(id);status(166,0);
        req(id+1,0);assert(step());status(104,0);
    }
    fprintf(stderr,"PASS 1000 repeated 104-166-104 mock cycles\n");
    boot104();
    req(1,1);assert(step()&&v2.armed);
    // An I/O attempt fails, the next attempt succeeds before the next callback.
    deep.read_errors++;finish_read();assert(step());
#ifdef R2_REFERENCE
    assert(cycles==1&&v2.state==4);status(166,16);
    fprintf(stderr,"R2 reproduced promotion after failed read + successful retry\n");
#else
    assert(!cycles&&!v2.armed&&deep.cap==104);
    status(104,16101);req(2,1);assert(!deep.lower);status(104,16101);
    for(unsigned i=0;i<6;i++){
        boot104();req(1,1);assert(step()&&v2.armed);
        switch(i){
            case 0:deep.read_errors=1;break;
            case 1:deep.write_errors=1;break;
            case 2:deep.drift=1;break;
            case 3:deep.idle_error=2;break;
            case 4:deep.resume_reason=4;break;
            case 5:deep.trip=1;break;
        }
        finish_read();assert(step()&&!v2.armed&&!cycles);
        unsigned causes[]={1,2,4,6,14,7};
        status(104,16100+causes[i]);
    }
    for(unsigned k=0;k<4;k++){
        boot104();up(1);
        if(k==0)deep.read_errors=1;
        else if(k==1)deep.write_errors=1;
        else if(k==2){deep.drift=1;latch166(3);}
        else deep.drift=1;
        status(166,16301+k);
        deep.read_errors++; req(2,0);assert(deep.lower==1&&step());
        status(104,16301+k);req(3,1);assert(!deep.lower);status(104,16301+k);
    }
    boot104();up(1);req(2,0);deep.write_errors=1;(void)fault166();assert(step());status(104,16402);
    boot104();up(1);req(2,0);assert(step());deep.read_errors=1;status(104,16501);
    boot104();up(1);req(2,0);assert(step());req(3,1);deep.write_errors++;assert(step());status(104,16102);
    boot104();up(1);deep.idle_error=1;status(166,16305);req(2,0);assert(!deep.lower);
    boot104();deep.read_errors=1;status(104,16001);
    boot104();scenario=2;req(1,1);assert(step());finish_read();assert(step());deep.write_errors=1;status(104,16602);
    boot104();status(104,0);
    fprintf(stderr,"PASS recheck, first fault, sticky across downshift, 6 guards, reboot, independent stages\n");
#endif
}
#endif
