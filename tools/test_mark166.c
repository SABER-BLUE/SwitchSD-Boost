// SPDX-License-Identifier: GPL-2.0-only
// Optional integration test. Compile with -I/path/to/SwitchSD-Mark131/mark.
#include <assert.h>
#include "../language.h"
#include "protocol.h"
int main(int argc, char **argv){
    assert(argc==2);
    FILE *fp=fopen(argv[1],"rb");assert(fp);
    char page[513]={0};
    unsigned pending=0,protected=0,valid=0;
    while(fread(page,512,1,fp)==1){
        unsigned mode,busy,err;
        assert(sscanf(page,"S166/1 %*u %*u %u %u %u",&mode,&busy,&err)==3);
        Protocol a=parsePage(page);
        assert(a.error==err && a.seq);
        if(busy){assert(a.reason==SWITCHING && !a.mode);pending++;}
        else if(err>=16000){assert(a.reason==UNVERIFIED && !a.mode);protected++;}
        else {assert(a.reason==VALID && a.mode==mode);valid++;}
    }
    assert(feof(fp) && ftell(fp)==512L*(pending+protected+valid));
    fclose(fp);
    // R7 wake never queues a protocol change.
    assert(pending==0 && protected>=30 && valid>=8000);
    printf("PASS Mark %s: %u switching, %u protected, %u mode confirmed\n",
           SD_TEXT("zh-CN","en"),pending,protected,valid);
}
