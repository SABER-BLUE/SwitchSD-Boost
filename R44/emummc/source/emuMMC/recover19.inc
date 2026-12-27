// SPDX-License-Identifier: GPL-2.0-or-later
// Called only from v2_before_read under the FS lock. Never run on a write:
// initialization and v4_probe use accessor DMA scratch. A native SDR image
// does not establish the card's mode. Reuse the manual OFF boundary.
static bool native19(v2_regs r)
{
    return v2_mode(r)==104 && (r.ctl&0x7f)==11 && (r.clk&0xffc3)==3;
}

static bool needs19(void)
{
    return deep.phase166==PH_DDR166 && sd_storage.csd.busspeed==166 &&
       !deep.lower && !deep.trip && !v2.armed && native19(v2_read_regs());
}

static bool reject19(unsigned step)
{
    v2.armed=false;
    v2.blocked=1;
    v2.state=3;
    rec_push(EV_INIT,step);
    latch166(step);
    return false;
}

static bool recover19(u8 *a,u8 *b)
{
    rec_push(EV_INIT,19);
    if(!sd_storage.initialized || !sd_storage.sec_cnt || deep.fast ||
       deep.inplace!=2 || deep.probe!=3 || deep.compare_ok!=4 || deep.compare_err ||
       deep.confirmed<8 || deep.tune_stop || deep.reject166 || fault166() ||
       !wake166_sdr_boundary(&sd_storage)) return reject19(30);
    u8 id[sizeof(sd_storage.raw_cid)];
    memcpy(id,sd_storage.raw_cid,sizeof(id));
    u32 size=sd_storage.sec_cnt;
    deep.cap=104;
    v2.armed=false;
    rec_push(EV_INIT,20);
    if(!nx_sd_initialize(true) || !sd_storage.initialized || sd_storage.csd.busspeed!=104 ||
       !sd_storage.is_low_voltage || !sd_storage.rca || !native19(v2_read_regs())) return reject19(31);
    if(size!=sd_storage.sec_cnt || memcmp(id,sd_storage.raw_cid,sizeof(id))) return reject19(32);
    // A pre-promotion snapshot may be stale after normal filesystem writes.
    // Compare two fresh reads, and poison the destination before the second.
    rec_push(EV_INIT,21);
    u32 irq=deep.irq;
    if(!v4_probe(&sd_storage,a) || deep.irq!=irq || !native19(v2_read_regs())) return reject19(33);
    for(unsigned i=0;i<8192;i++) b[i]=(u8)~a[i];
    if(!v4_probe(&sd_storage,b) || deep.irq!=irq || !native19(v2_read_regs())) return reject19(34);
    if(memcmp(a,b,8192) || fault166()) return reject19(35);
    deep.parked=deep.inplace=deep.check_pending166=deep.reopen14=0;
    deep.last_access166=0;
    deep.phase166=PH_BACK104;
    deep.reduced=1;
    v2.state=2;
    last_op=0; // keep the request id, retire the old ON target
    result166=0;
    rec_push(EV_INIT,22);
    return true;
}