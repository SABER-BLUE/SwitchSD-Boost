// SPDX-License-Identifier: GPL-2.0-only
#include "../language.h"
#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include "status.hpp"
#include "../boot44.h"
using namespace tsl::elm;
static FsFileSystem sd;
static bool mounted;
static u64 flushed42;
static unsigned long long nowMs(){return armTicksToNs(armGetSystemTick())/1000000;}
static bool file166(const char* path,char* data,bool write){
    FsFile f;
    if(!mounted || R_FAILED(fsFsOpenFile(&sd,path,write?FsOpenMode_Write:FsOpenMode_Read,&f)))return false;
    s64 size=0;
    bool ok=R_SUCCEEDED(fsFileGetSize(&f,&size)) && size==512;
    if(ok && write)ok=R_SUCCEEDED(fsFileWrite(&f,0,data,512,FsWriteOption_Flush));
    else if(ok){
        FsRangeInfo info={};u64 got=0;
        fsFileOperateRange(&f,FsOperationId_InvalidateCache,0,512,&info);
        ok=R_SUCCEEDED(fsFileRead(&f,0,data,512,0,&got)) && got==512;
        data[512]=0;
    }
    if(ok && write)flushed42=armGetSystemTick();
    fsFileClose(&f);return ok;
}
#include "controller.hpp"
#include "aurora.hpp"
struct Canvas44 {
    tsl::gfx::Renderer* r;
    static tsl::Color rgb(int v){
        return tsl::gfx::Renderer::a(tsl::Color((v>>8)&15,(v>>4)&15,v&15,15));
    }
    void rect(int x,int y,int w,int h,int col){r->drawRect(x,y,w,h,rgb(col));}
    void text(int x,int y,int size,int col,const char* v){r->drawString(v,false,x,y,size,rgb(col));}
};
class Panel44 final : public HeaderOverlayFrame {
public:
    explicit Panel44(u16 h):HeaderOverlayFrame(h){}
    void draw(tsl::gfx::Renderer *r) override {
        r->fillScreen(tsl::gfx::Renderer::a(tsl::Color(1,1,2,15)));
        Canvas44 c{r};
        if(m_header)m_header->frame(r);
        if(m_contentElement)m_contentElement->frame(r);
        unsigned t=nowMs()/32;
        for(int x=22;x<425;x+=2)c.rect(x,647,2,2,aurora::spectrum(x/2-t));
        c.text(30,693,22,aurora::white,SD_TEXT("\uE0E1  返回     \uE0E0  确定","\uE0E1  Back     \uE0E0  OK"));
        c.text(299,690,16,aurora::muted,"OVL  1.1.17");
    }
};
static HeaderOverlayFrame* makeFrame44(const aurora::Board* b=nullptr){
    auto *frame=new Panel44(b?414:192);
    frame->setHeader(new CustomDrawer([b](tsl::gfx::Renderer* r,s32,s32,s32,s32){
        Canvas44 c{r};
        unsigned tick=nowMs()/32;
        if(b)aurora::dashboard(c,tick,*b);
        else aurora::selection(c,tick);
    }));
    return frame;
}
class CountMenu final:public tsl::Gui{
    Controller *owner;
    unsigned pending=0;
public:
    void update()override{
        if(!pending)return;
        owner->selectCount(pending);
        owner->next=0;
        tsl::goBack();
    }
    explicit CountMenu(Controller *c):owner(c){}
    Element* createUI()override{
        auto *frame=makeFrame44();
        auto *list=new List();
        for(unsigned n=1536;n;n-=256){
            std::string label=std::to_string(n)+SD_TEXT(" 次  ·  ","   /   ")+std::to_string(n/128)+SD_TEXT(" 轮"," passes");
            auto *item=new ListItem(label,n==owner->s.target?SD_TEXT("当前","Selected"):n==1536?SD_TEXT("默认","Default"):"");
            item->setClickListener([this,n](u64 keys){
                if(!(keys&HidNpadButton_A))return false;
                pending=n; // Do not destroy a list during its touch callback.
                return true;
            });
            list->addItem(item);
        }
        frame->setContent(list);return frame;
    }
};
class Screen final:public tsl::Gui,private Controller{
    ListItem *toggle,*target;
    aurora::Board board;
    void paint(){
        const bool active=online && s.mode==166 && s.checks==4 && s.width>=8;
        bool busy=working();
        unsigned e=error();
        board.online=online;board.busy=busy;board.fault=e!=0;board.active=active;
        board.request=online?std::to_string(s.id):"--";
        std::string label32=SD_TEXT("当前协议","SD mode");
        if(online && s.fast32){
            if(s.fast32=='Y')label32+=SD_TEXT(" · 快降已启用"," · Fast drop");
            else if(s.fast32=='N')label32+=SD_TEXT(" · 无快降标记"," · No marker");
            else if(s.fast32=='X')label32+=SD_TEXT(" · 快降已锁"," · Fast locked");
            else {label32+=SD_TEXT(" · 检查 F"," · Check F");label32+=s.fast32;}
        }
        board.protocol.setText(label32);
        board.protocol.setValue(!online?"--":s.mode==104?"SDR104":s.mode==166?"DDR166":s.mode==200?"DDR200":SD_TEXT("未知", "Unknown"));
        toggle->setValue(!online?"--":busy?SD_TEXT("切换中", "Switching"):s.mode==166?SD_TEXT("开启", "On"):s.mode==104?SD_TEXT("关闭", "Off"):"--");
        target->setValue(!online?"--":!s.target?SD_TEXT("检查 CFG","Check CFG"):
            std::to_string(s.target)+(s.mode==104 && !busy && !s.err?"  >":SD_TEXT(" · 已锁"," · locked")));
        const bool training=e==106 && tune.reason;
        if(online && !busy && s.mode==104 && (!e || e==30)){
            if(s.guard=='2' && !e){
                board.result.setText(SD_TEXT("待机保护","Sleep guard"));
                board.result.setValue("R44.2 READY",false);
            }else{
                toggle->setValue(SD_TEXT("已锁","Locked"),true);
                board.result.setText(e==30?"E30":SD_TEXT("待机保护","Sleep guard"));
                board.result.setValue(s.guard=='1'?SD_TEXT("检查内核和服务","Kernel / service"):
                    s.guard=='4'?SD_TEXT("STOP · 重启","STOP · Reboot"):
                    !s.guard?SD_TEXT("检查 R44 / CFG","Check R44 / CFG"):
                    s.guard=='3'?SD_TEXT("自动恢复中","Restoring"):
                    SD_TEXT("等待就绪","Waiting"),true);
            }
        }else if(e>=26 && e<=29){
            board.result.setText(e==26?SD_TEXT("先降至 SDR104","Use SDR104 first"):
                e==27?SD_TEXT("检查驱动和 CFG","Check KIP / CFG"):
                e==28?SD_TEXT("设置未确认","Not confirmed"):SD_TEXT("采样数不符","Count mismatch"));
            board.result.setValue("E"+std::to_string(e),true);
        } else if(e==106) {
            board.result.setText(tune.reason==1?SD_TEXT("时钟省电","Power save"):
                tune.reason==2?SD_TEXT("总线忙","Bus busy"):
                tune.reason==3?SD_TEXT("采样超时","Timeout"):
                tune.reason==4?SD_TEXT("时钟未关闭","Clock gate"):SD_TEXT("调谐漏采","Sample lost"));
            board.result.setValue(training?(tune.retry?"E106 #2":"E106 #1"):"E106",true);
        } else if(e==16301) {
            const char *label=detail.outcome==1?SD_TEXT("首错读失败","Read failed"):
                detail.outcome==2?SD_TEXT("首错重试成功","Retry OK"):
                detail.outcome==3?SD_TEXT("重初始化成功","Reinit OK"):SD_TEXT("运行读错","Read error");
            char text[36]="E16301";
            if(detail.outcome) std::snprintf(text,sizeof(text),"E16301 %u/%04X",detail.stage,detail.irq);
            board.result.setText(label);
            board.result.setValue(text,true);
        } else {
            board.result.setText(e>=16001 && e<=16614 ? SD_TEXT("首次异常","First fault"):SD_TEXT("状态","Status"));
            board.result.setValue(e?"E"+std::to_string(e):busy?SD_TEXT("等待回执", "Pending"):s.op?SD_TEXT("成功", "Success"):SD_TEXT("就绪", "Ready"),e!=0);
        }
        auto pair=[](unsigned x,unsigned y){return std::to_string(x)+" / "+std::to_string(y);};
        board.window.setValue(active?std::to_string(s.width):"--");
        board.tap.setValue(active?pair(s.tap,s.trim):"--");
        board.groups.setText(training?SD_TEXT("失败轮次 / Tap","Pass / Tap"):SD_TEXT("各组窗口","Window widths"));
        board.groups.setValue(training?pair(tune.pass,tune.tap):active?pair(s.a,s.b)+(s.c?" / "+std::to_string(s.c):""):"--");
        board.window.setText(training?SD_TEXT("错误中断","Error IRQ"):SD_TEXT("有效窗口","Valid window"));
        if(training) {
            char mask[12];std::snprintf(mask,sizeof(mask),"%05X",tune.irq);
            board.window.setValue(mask);
        }
        board.check.setValue(active?pair(s.checks,4):"--");
        board.samples.setText(active && s.native?SD_TEXT("恢复重训","Retrain count"):SD_TEXT("实测采样","Actual samples"));
        board.samples.setValue(active?(s.cached?SD_TEXT("缓存 · 19","Cache · 19"):std::to_string(s.scans)):"--");
    }
public:
    Element* createUI()override{
        auto *frame=makeFrame44(&board);
        auto *list=new List();
        auto row=[&](const char* label){auto* p=new ListItem(label,"--");list->addItem(p);return p;};
        toggle=row(SD_TEXT("使用 DDR166", "Enable DDR166"));
        toggle->setClickListener([this](u64 keys){if(keys&HidNpadButton_A){if(!waitId){flip();
            const u64 start38=flushed42;
            prime34([start38](){
                const u64 spent=armTicksToNs(armGetSystemTick()-start38);
                if(spent<2000000ULL)svcSleepThread(2000000ULL-spent);
            });}paint();return true;}return false;});
        board.protocol.setText(SD_TEXT("当前协议", "SD mode"));board.result.setText(SD_TEXT("状态", "Status"));
        auto *boot=row(SD_TEXT("开机自动 DDR166","DDR166 at boot"));
        auto showBoot=[boot](int value){
            boot->setValue(value<0?"S166.BOT !":value?SD_TEXT("开启","On"):SD_TEXT("关闭","Off"),value<0);
        };
        auto readBoot=[](){
            char page[513];
            return file166(BOOT44_PATH,page,false)?boot_mode44(page):-1;
        };
        showBoot(readBoot());
        boot->setClickListener([this,boot,showBoot,readBoot](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            int old=readBoot();
            if(old<0){showBoot(-1);return true;}
            if(!old){
                readStatus();
                if(!online || working() || s.err || (s.mode!=166 && (s.mode!=104 || s.guard!='2'))){
                    boot->setValue(SD_TEXT("关闭 · 未就绪","Off · Not ready"),true);
                    return true;
                }
            }
            char page[513];
            boot_page44(page,!old);
            bool saved=file166(BOOT44_PATH,page,true) && readBoot()==!old;
            showBoot(saved?!old:-1);
            return true;
        });
        target=row(SD_TEXT("下次采样", "Next samples"));
        target->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            readStatus();
            if(online && !working()){
                if(s.mode!=104)local=26;
                else if(!s.target)local=27;
                else if(!s.err){next=0;tsl::changeTo<CountMenu>(static_cast<Controller*>(this));return true;}
            }
            paint();return true;
        });
        board.samples.setText(SD_TEXT("实测采样", "Actual samples"));board.check.setText(SD_TEXT("参考读校验", "Read checks"));
        board.groups.setText(SD_TEXT("各组窗口", "Window widths"));board.window.setText(SD_TEXT("有效窗口", "Valid window"));board.tap.setText("Tap / Trim");
        board.protocol.setValue("--");
        frame->setContent(list);return frame;
    }
    void update()override{if(nowMs()>=next){readStatus();paint();}}
};
class App final:public tsl::Overlay{
public:
    void initServices()override{mounted=R_SUCCEEDED(fsOpenSdCardFileSystem(&sd));}
    void exitServices()override{if(mounted)fsFsClose(&sd);}
    std::unique_ptr<tsl::Gui> loadInitialGui()override{return initially<Screen>();}
};
int main(int argc,char** argv){return tsl::loop<App>(argc,argv);}
