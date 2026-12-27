// SPDX-License-Identifier: GPL-2.0-only
#include "../emummc/source/emuMMC/wake14.h"
static unsigned probe_status,probe_error,dia_seq,dia_mode;
static bool probe_pending;
static DriverProbe probe_data;
static const char *const stages[]={"NONE","FS","NO REPLY","STALE","OLD KIP","INIT","CREATE",
    "START","WORKER","CONNECT","HELLO","SEND","ACK","REJECT","INVALID"};
static char dia_path[4096] __attribute__((aligned(4096)))="/S166.DIA";
static unsigned char dia_buf[4096] __attribute__((aligned(4096)));
_Static_assert(FS_MAX_PATH<=sizeof(dia_path),"path size");
static unsigned read_probe(FsFileSystem *sd){
    unsigned previous=0;
    for(int n=0;n<2;n++){
        FsFile f;
        probe_error=fsFsOpenFile(sd,dia_path,FsOpenMode_Read,&f);
        if(probe_error)return DIA_FS;
        FsRangeInfo range={0};
        fsFileOperateRange(&f,FsOperationId_InvalidateCache,0,512,&range);
        u64 got=0;
        probe_error=fsFileRead(&f,0,dia_buf,512,FsReadOption_None,&got);
        fsFileClose(&f);
        if(probe_error)return DIA_FS;
        if(got!=512)return DIA_BAD;
        wake14_packet w;
        memcpy(&w,dia_buf+W14_OFFSET,sizeof(w));
        if(w.tag!=W14_TAG || w.end!=~w.seq)return DIA_NO_REPLY;
        if(n && w.seq==previous)return DIA_STALE;
        previous=w.seq;
        dia_seq=w.seq;dia_mode=w.mode;
    }
    DriverProbe p;
    memcpy(&p,dia_buf+PROBE_OFFSET,sizeof(p));
    if(p.tag!=PROBE_TAG)return DIA_LEGACY;
    if(p.seq!=dia_seq || p.end!=~p.seq)return DIA_BAD;
    probe_data=p;
    return probe_state(&probe_data,&probe_error);
}
static void sample_probe(void){
    memset(&probe_data,0,sizeof(probe_data));
    dia_seq=dia_mode=0;
    FsFileSystem fs;
    probe_error=fsOpenSdCardFileSystem(&fs);
    if(probe_error)probe_status=DIA_FS;
    else {probe_status=read_probe(&fs);fsFsClose(&fs);}
    probe_pending=true;
}
static void show_probe(void){
    const DriverProbe *p=&probe_data;
    printf("DIA     %-9s rc %08X   seq %u mode %u   X refresh\n",stages[probe_status],probe_error,dia_seq,dia_mode);
    if(p->tag==PROBE_TAG){
        printf("KIP 1.7 create %08X/%08X  start %08X  worker %u\n",p->first_create,p->create,p->start,p->worker);
        printf("Try %u  conn %08X  send %08X  reply %08X\n",p->tries,p->connect,p->send,p->reply);
        printf("Events %u   sent #%u   batches %u   drop %u\n",p->total,p->ack,p->good,p->lost);
    }
}
