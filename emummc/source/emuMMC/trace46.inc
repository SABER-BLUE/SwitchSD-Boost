// SPDX-License-Identifier: GPL-2.0-or-later
// Build the pair in RAM only after SDR restoration. No FatFS access here.
static void trace_finish(void) {
    trace46 *t=&deep.trace;
    if(!t->active) return;
    t->active=0;
    v2_regs r=v2_read_regs();
    if(v2.blocked || sd_storage.csd.busspeed!=104 || v2_mode(r)!=104) return;
    trace_regs(t->after,r);
    u32 elapsed=(u32)get_tmr_us()-t->start;
    for(unsigned f=0;f<2;f++) {
        char *out=image[f];
        used=0;
        line(out,"[SSB46]\npart=%c\nrun=%s-%u-%u\nresult=%s\nelapsed_us=%u\n",
            'A'+f,ticket,t->request,t->start,up_result,elapsed);
        if(!f) {
            line(out,"wake_build=1\nidle_build=3\nwake=%u,%u,%u\npark=%u,%u,%u\n",deep.resume_seen,deep.resume_ok,deep.resume_reason,deep.parks,deep.returns,deep.idle_error);
            line(out,"card=%02x,%04x,%x.%x,%u\nwindow_min=%u\nstop=%u\nprobe=%u\ncmp=%u,%u\ncmd6_flags=%x\n",
                sd_storage.cid.manfid,sd_storage.cid.oemid,sd_storage.cid.hwrev,sd_storage.cid.fwrev,
                sd_storage.sec_cnt,deep.minimum,deep.tune_stop,deep.probe,deep.compare_ok,deep.compare_err,t->diag);
            line(out,"io_err=%u,%u,%u,%x\nidle=%u,%u,%x,%x,%u\nref166=%u\npin=%x\ntrim=%u\nhits=%u,%u,%u\nwindows=%u,%u,%u\npick=%u,%u\n",
                deep.read_errors,deep.write_errors,deep.irq,deep.irq_last,v3.checks,v3.idle,v3.failed_mask,v3.post_mask,v3.end,
                deep.ref166,deep.pin19,deep.scan_trim,deep.hits[0],deep.hits[1],deep.hits[2],
                deep.scan_w[0],deep.scan_w[1],deep.scan_w[2],trial_width,trial_tap);
            line(out,"fault=%u,%u,%u,%08x,%08x,%08x,%08x\n",t->why,t->failed,t->pass,t->irq,t->present,t->ctl,t->vendor);
            for(unsigned i=0;i<2;i++) {
                u32 *a=i?t->after:t->before;
                line(out,"sdr%u=%08x,%08x,%04x,%04x,%u\n",i,a[0],a[1],a[2],a[3],a[4]);
            }
            line(out,"baseline=%u,%08x\nrecheck=%u,%08x\n",t->base_us,t->base_hash,t->back_us,t->back_hash);
            for(unsigned i=0;i<4;i++) line(out,"read%u=%u,%08x\n",i,t->read_us[i],t->read_hash[i]);
        }
        for(unsigned i=0;i<4;i++) {
            trace_profile *p=&t->profile[i];
            if(!p->phy[0]) continue;
            if(!f) {
                line(out,"phy%u=",i);
                for(unsigned k=0;k<12;k++) line(out,"%08x%c",p->phy[k],k==11?'\n':',');
            }
            for(unsigned j=0;j<3;j++) {
                if(!f) line(out,"status%u%u=%08x,%08x,%04x\n",i,j,p->irq[j],p->vendor[j],p->ctl[j]);
                if(!f) line(out,"group%u%u=%u,%u,%u,%u,%u\n",i,j,p->us[j],p->done[j],p->samples[j],p->bad[j],p->widths[j]);
                else for(unsigned k=0;k<4;k++) {
                    const u32 *m=p->bits[j*4+k];
                    line(out,"map%u_%u=%08x%08x%08x%08x\n",i,j*4+k,m[3],m[2],m[1],m[0]);
                }
            }
        }
        line(out,"plan57=%u,%u,%x,%x,%x,%x\n",suite.id57,when57(suite.id57),
             suite.edge57[0],suite.edge57[1],suite.edge57[2],suite.edge57[3]);
        line(out,"experiment=59\nsuite=%u,%u,%u\n",suite.count,suite.reason,suite.elapsed);
        if(!f){
            for(unsigned k=0;k<4;k++){
                line(out,"high%u=%08x\nproof%u=",k,suite.high56[k],k);
                for(unsigned j=0;j<17;j++)line(out,"%08x%c",suite.proof[k][j],j==16?'\n':',');
            }
            for(unsigned k=0;k<2;k++)for(unsigned j=0;j<3;j++){
                line(out,"phase%u_%u=",k,j);
                for(unsigned z=0;z<6;z++)line(out,"%08x%c",suite.transition[k][j][z],z==5?'\n':',');
            }
            for(unsigned k=0;k<2;k++){
                line(out,"pto591_%u=",k);
                for(unsigned n=0;n<18;n++)line(out,"%08x%c",suite.pto591[k][n],n==17?'\n':',');
            }
            line(out,"monitor58=");
            for(unsigned k=0;k<16;k++)line(out,"%08x%c",suite.monitor58[k],k==15?'\n':',');
            line(out,"window53=%u,%08x,%08x\n",suite.window53,suite.pin_before,suite.pin_after);
            line(out,"drive54=");
            for(unsigned k=0;k<11;k++)line(out,"%u%c",suite.drive54[k],k==10?'\n':',');
            line(out,"power=");
            for(unsigned k=0;k<8;k++)line(out,"%u%c",suite.power[k],k==7?'\n':',');
            line(out,"path=%u,%08x,%x\npto=%u,%u,%u\n",suite.second,suite.mid_hash,suite.diag2,suite.pto_skip,suite.pto_fault,suite.bad_khz);
            for(unsigned x=0;x<2;x++){
                line(out,"entry%u=",x);
                for(unsigned n=0;n<12;n++)line(out,"%08x%c",suite.entry[x][n],n==11?'\n':',');
                line(out,"pins%u=",x);
                for(unsigned n=0;n<6;n++)line(out,"%08x%c",suite.pins[x][n],n==5?'\n':',');
                for(unsigned m=0;m<2;m++){
                    line(out,"cmd6_%u_%u=",x,m);
                    for(unsigned n=0;n<5;n++)line(out,"%08x%c",suite.cmd6[x][m][n],n==4?'\n':',');
                }
                line(out,"native%u=",x);
                for(unsigned n=0;n<10;n++)line(out,"%08x%c",suite.native[x][n],n==9?'\n':',');
            }
        }
        if(suite.job59)line(out,"lab61=1\ncfg62=%08x\n",suite.cfg62);
        for(unsigned i=0;i<suite.count;i++){
            if(f && suite.job59)line(out,"state61_%u=%08x,%08x\n",i,suite.state61[i][0],suite.state61[i][1]);
            line(out,"obs%u=",i);
            for(unsigned n=0;n<8;n++)line(out,"%08x%c",suite.obs[i][8*f+n],n==7?'\n':',');
            u32 *r=suite.ab[i];
            if(!f){
                line(out,"pll%u=%08x\n",i,suite.afterpll[i]);
                line(out,"time%u=%u,%u,%u\n",i,r[21],r[22],r[23]);
                line(out,"ab%u=%x,%u,%u,%u,%u,%u,%08x,%04x,%u,%u,%u,",i,r[0],r[1],r[2],r[3],r[4],r[5],r[6],r[7],r[8],r[9],r[10]);
                line(out,"%u,%u,%u,%u,%u,%u,%u,%08x,%08x,%u\n",r[11],r[12],r[13],r[14],r[15],r[16],r[17],r[18],r[19],r[20]);
            }else for(unsigned k=0;k<4;k++){
                u32 *m=suite.eye[i][k];
                line(out,"eye%u_%u=%08x%08x%08x%08x\n",i,k,m[3],m[2],m[1],m[0]);
            }
        }
        if(suite.job59){
            line(out,"init63=%u,%u,%u,%u,%u,%08x,%08x\n",suite.cfg62>>17,
                suite.counts63[0],suite.counts63[1],suite.counts63[2],suite.counts63[3],
                suite.ocr63[0],suite.ocr63[1]);
            for(unsigned k=f;k<4;k+=2){
                line(out,"begin63_%u=%u\n",k,suite.when63[k]);
                for(unsigned j=0;j<suite.counts63[k] && j<6;j++){
                    line(out,"c63_%u_%u=",k,j);
                    for(unsigned m=0;m<8;m++)line(out,"%08x%c",suite.cmd63[k][j][m],m==7?'\n':',');
                }
            }
            // Two banks per half, four hardware snapshots per half.
            for(unsigned bank=2*f;bank<2*f+2;bank++){
                line(out,"compact64_%u=%u\n",bank,suite.compact64[bank]);
                for(unsigned edge=0;edge<2;edge++){
                    line(out,"phy64_%u_%u=",bank,edge);
                    for(unsigned m=0;m<8;m++)line(out,"%08x%c",suite.phy64[bank][edge][m],m==7?'\n':',');
                }
            }
            if(!f)for(unsigned k=0;k<3;k++){
                line(out,"raw63_%u=",k);
                for(unsigned j=0;j<64;j++)line(out,"%02x",suite.reply63[k][j]);
                line(out,"\n");
            }
        }
        if(used>=SIZE) {ready[0]=ready[1]=false;return;}
        u32 hash=2166136261u;
        for(unsigned j=0;j<used;j++) hash=(hash^(u8)out[j])*16777619u;
        line(out,"fnv=%08x\nend=46%c\n",hash,'A'+f);
        if(used>=SIZE) {ready[0]=ready[1]=false;return;}
        memset(out+used,' ',SIZE-used);
        out[SIZE-1]='\n';
    }
    ready[0]=ready[1]=true;
}
