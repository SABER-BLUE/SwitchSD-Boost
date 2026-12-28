// SPDX-License-Identifier: GPL-2.0-only
static uint64_t boot_retry44,auto_due44,auto_until44;
static unsigned boot_epoch44;
static int auto_valid44(int check_mode){
    return auto_running44 && pm.epoch==boot_epoch44 && !pm.cycles &&
        pm.phase==PM_READY && pm.registered && pm.armed && pm_same() && !pm_busy() &&
        (!check_mode || (!auto_cancel44 && ms()<auto_until44 && pm_gate27()==G_READY));
}
static bool initial44(void){
    return pm.phase==PM_OBSERVE && !pm.cycles && pm.registered && !pm.armed &&
        !pm_busy() && healthy_locked(104) && (hist.boot || hist.hi);
}
static int preference44(void){
    FsFileSystem sd;
    if(fsInitialize())return -1;
    int on=-1;
    if(!fsOpenSdCardFileSystem(&sd)){
        if(!file_io(&sd,boot_path44,0,512,0))on=boot_mode44(block);
        fsFsClose(&sd);
    }
    fsExit();
    return on;
}
// Single FS worker. Enter and leave with the IPC mutex held.
static bool boot_work44(void){
    if(desk.worker_rc || desk.state==RUNNING || desk.state==ACKED)return false;
    if(initial44() && ms()>=boot_retry44){
        unsigned head=0,boot=hist.boot,hi=hist.hi,epoch=pm.epoch;
        boot_retry44=ms()+1000;
        if(kernel_head(&head))return false;
        mutexUnlock(&lock);
        int on=preference44();
        mutexLock(&lock);
        if(!initial44() || pm.epoch!=epoch || hist.boot!=boot || hist.hi!=hi)return true;
        pm.boot=boot;pm.hi=hi;pm.floor39=head;
        pm.armed=true;pm.phase=PM_READY;
        boot_epoch44=epoch;
        if(on==1)auto_due44=ms()+5000;
        return true;
    }
    if(!auto_due44 || ms()<auto_due44)return false;
    uint64_t due=auto_due44;
    auto_due44=0;
    auto_until44=due+2000;
    auto_running44=true;
    if(!auto_valid44(1)){auto_running44=false;return false;}
    auto44=(Desk){.op=RAISE,.from=104};
    mutexUnlock(&lock);
    auto44.rc=action(&auto44);
    mutexLock(&lock);
    auto_running44=false;
    return true;
}
