// SPDX-License-Identifier: GPL-2.0-only
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include "../boot44.h"
#include "../bridge/desk.h"
enum { PM_OBSERVE,PM_READY,PM_STOP,G_READY };
typedef struct {unsigned phase,epoch,cycles,boot,hi,floor39;bool registered,armed;} State;
static State pm,hist;
static Desk desk,auto44;
static int lock,attempts,bad_kernel,bad_fs,suspend,healthy;
static bool auto_running44,auto_cancel44;
static unsigned char block[512],page[512];
static char boot_path44[]=BOOT44_PATH;
static uint64_t clock44;
static uint64_t ms(void){return clock44;}
static bool pm_same(void){return hist.boot==pm.boot && hist.hi==pm.hi;}
static bool pm_busy(void){return false;}
static bool healthy_locked(int mode){return healthy && mode==104;}
static int pm_gate27(void){return healthy?G_READY:99;}
static int kernel_head(unsigned *v){*v=0;return bad_kernel;}
static void mutexUnlock(int *v){assert(*v==1);*v=0;}
static void mutexLock(int *v){assert(!*v);*v=1;}
typedef int FsFileSystem;
static int fsInitialize(void){assert(!lock);return bad_fs;}
static int fsOpenSdCardFileSystem(int *s){*s=1;return 0;}
static void fsFsClose(int *s){assert(*s);}
static void fsExit(void){}
static int file_io(int *s,char *p,int w,int n,int off){
    assert(*s && p==boot_path44 && !w && n==512 && !off && !lock);
    if(suspend)pm.cycles++;
    memcpy(block,page,512);return 0;
}
static int auto_valid44(int);
static int action(Desk *d){
    assert(!lock && d==&auto44 && d->op==RAISE && d->from==104);
    assert(auto_valid44(1));auto_cancel44=true;
    assert(!auto_valid44(1) && auto_valid44(0));
    attempts++;return 1;
}
#include "../bridge/boot44.inc"
static void reset(int on){
    pm=(State){.registered=true};hist.boot=9;healthy=lock=1;
    boot_retry44=auto_due44=clock44=attempts=suspend=bad_fs=bad_kernel=0;
    auto_cancel44=false;boot_page44(page,on);assert(boot_mode44(page)==on);
}
int main(void){
    reset(0);assert(boot_work44() && pm.armed && !auto_due44);
    boot_page44(page,1);clock44=7000;assert(!boot_work44());
    reset(1);page[100]=1;assert(boot_mode44(page)<0 && boot_work44() && !auto_due44);
    reset(1);bad_fs=1;assert(boot_work44() && pm.armed && !auto_due44);
    reset(1);bad_kernel=1;assert(!boot_work44() && !pm.armed);
    reset(1);pm.registered=false;assert(!boot_work44());
    reset(1);suspend=1;assert(boot_work44() && !pm.armed);
    for(int i=0;i<7;i++){
        reset(1);assert(boot_work44() && pm.armed && auto_due44==5000);
        clock44=4999;assert(!boot_work44());clock44++;
        if(i==1)pm.cycles++;
        if(i==2)pm.phase=PM_STOP;
        if(i==3)hist.boot++;
        if(i==4)healthy=0;
        if(i==5)clock44+=2000;
        if(i==6)pm.epoch++;
        boot_work44();assert(!boot_work44() && attempts==(i==0) && lock && !auto_running44);
    }
    puts("Boot preference, readiness, cancellation and one-shot tests passed");
}
