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
#include "crt45.hpp"
#include "ascii47.hpp"
extern "C" const char menu47[113*120];
asm(".pushsection .rodata\n.balign 8\n.global menu47\nmenu47:\n.incbin \"menu47.txt\"\n.popsection");
static bool photo45;
static ui45::Clicks clicks45;
static ui45::Fade fade45;
static ui45::CRT crt45;
class MenuRow48 final : public ListItem {
public:
    using ListItem::ListItem;
    void drawFocusBackground(tsl::gfx::Renderer *r) override {
        if(!photo45){ListItem::drawFocusBackground(r);return;}
        // Keep the standard focus outline, without hiding the portrait.
        if(m_clickAnimationProgress){
            r->drawRect(getX(),getY(),getWidth(),getHeight(),
                        tsl::gfx::Renderer::a(tsl::Color(0,12,9,2)));
            --m_clickAnimationProgress;
        }
    }
};
class BrandFrame final : public OverlayFrame {
public:
    explicit BrandFrame(const char* subtitle):OverlayFrame("SD Boost",subtitle){}
    void draw(tsl::gfx::Renderer *r) override {
        using R=tsl::gfx::Renderer;
        auto now=nowMs();
        int mix=fade45.value(now);
        if(!photo45 && !mix){OverlayFrame::draw(r);return;}
        if(photo45 && tsl::cfg::FramebufferWidth==448 && tsl::cfg::FramebufferHeight==720){
            r->fillScreen(R::a(0xe000));
            ui45::ascii47(menu47,now, [&](int x,int y,int green){
                r->setPixel(x,y,R::a(tsl::Color(0,green,green/4,14)));
            });
        }else r->fillScreen(R::a(tsl::style::color::ColorFrameBackground));
        r->drawRect(447,0,1,720,R::a(0xf222));
        if(mix<255)r->drawString("SD Boost",false,20,50,30,R::a(tsl::Color(15,15,15,15-mix/17)));
        if(mix)crt45.render(now,[&](int x,int y,int red,int green,int blue){
            int alpha=(mix*15+127)/255;
            if(photo45 && green<9)alpha=alpha*green/9;
            r->setPixelBlendSrc(x,y,R::a(tsl::Color(red,green,blue,alpha)));
        });
        r->drawString(m_subtitle.c_str(),false,20,70,15,R::a(photo45?tsl::style::color::ColorText:tsl::style::color::ColorDescription));
        r->drawRect(15,647,418,1,R::a(tsl::style::color::ColorText));
        r->drawString(SD_TEXT("\uE0E1  返回     \uE0E0  确定","\uE0E1  Back     \uE0E0  OK"),false,30,693,23,R::a(tsl::style::color::ColorText));
        if(m_contentElement)m_contentElement->frame(r);
    }
};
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
        auto *frame=new BrandFrame(SD_TEXT("CMD19 · 每轮 128 点 · 低档需复测","CMD19 · 128 taps/pass · retest low counts"));
        auto *list=new List();
        for(unsigned n=1536;n;n-=256){
            std::string label=std::to_string(n)+SD_TEXT(" 次  ·  ","   /   ")+std::to_string(n/128)+SD_TEXT(" 轮"," passes");
            auto *item=new MenuRow48(label,n==owner->s.target?SD_TEXT("当前","Selected"):n==1536?SD_TEXT("默认","Default"):"");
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
    ListItem *toggle,*protocol,*result,*window,*tap,*groups,*check,*samples,*target;
    void paint(){
        const bool active=online && s.mode==166 && s.checks==4 && s.width>=8;
        if(online && !s.busy)fade45.set(s.mode==166,nowMs());
        else if(!online)fade45.set(false,nowMs());
        bool busy=working();
        unsigned e=error();
        protocol->setValue(!online?"--":s.mode==104?"SDR104":s.mode==166?"DDR166":s.mode==200?"DDR200":SD_TEXT("未知", "Unknown"));
        toggle->setValue(!online?"--":busy?SD_TEXT("切换中", "Switching"):s.mode==166?SD_TEXT("开启", "On"):s.mode==104?SD_TEXT("关闭", "Off"):"--");
        target->setValue(!online?"--":!s.target?SD_TEXT("检查 CFG","Check CFG"):
            std::to_string(s.target)+(s.mode==104 && !busy && !s.err?"  >":SD_TEXT(" · 已锁"," · locked")));
        const bool training=e==106 && tune.reason;
        if(online && !busy && s.mode==104 && (!e || e==30)){
            if(s.guard=='2' && !e){
                result->setText(SD_TEXT("待机保护","Sleep guard"));
                result->setValue("READY",false);
            }else{
                toggle->setValue(SD_TEXT("已锁","Locked"),true);
                result->setText(e==30?"E30":SD_TEXT("待机保护","Sleep guard"));
                result->setValue(s.guard=='1'?SD_TEXT("检查内核和服务","Kernel / service"):
                    s.guard=='4'?SD_TEXT("STOP · 重启","STOP · Reboot"):
                    !s.guard?SD_TEXT("检查 R44 / CFG","Check R44 / CFG"):
                    s.guard=='3'?SD_TEXT("自动恢复中","Restoring"):
                    SD_TEXT("等待就绪","Waiting"),true);
            }
        }else if(e>=26 && e<=29){
            result->setText(e==26?SD_TEXT("先降至 SDR104","Use SDR104 first"):
                e==27?SD_TEXT("检查驱动和 CFG","Check KIP / CFG"):
                e==28?SD_TEXT("设置未确认","Not confirmed"):SD_TEXT("采样数不符","Count mismatch"));
            result->setValue("E"+std::to_string(e),true);
        } else if(e==106) {
            result->setText(tune.reason==1?SD_TEXT("时钟省电","Power save"):
                tune.reason==2?SD_TEXT("总线忙","Bus busy"):
                tune.reason==3?SD_TEXT("采样超时","Timeout"):
                tune.reason==4?SD_TEXT("时钟未关闭","Clock gate"):SD_TEXT("调谐漏采","Sample lost"));
            result->setValue(training?(tune.retry?"E106 #2":"E106 #1"):"E106",true);
        } else if(e==16301) {
            const char *label=detail.outcome==1?SD_TEXT("首错读失败","Read failed"):
                detail.outcome==2?SD_TEXT("首错重试成功","Retry OK"):
                detail.outcome==3?SD_TEXT("重初始化成功","Reinit OK"):SD_TEXT("运行读错","Read error");
            char text[36]="E16301";
            if(detail.outcome) std::snprintf(text,sizeof(text),"E16301 %u/%04X",detail.stage,detail.irq);
            result->setText(label);
            result->setValue(text,true);
        } else {
            result->setText(e>=16001 && e<=16614 ? SD_TEXT("首次异常","First fault"):SD_TEXT("状态","Status"));
            result->setValue(e?"E"+std::to_string(e):busy?SD_TEXT("等待回执", "Pending"):s.op?SD_TEXT("成功", "Success"):SD_TEXT("就绪", "Ready"),e!=0);
        }
        auto pair=[](unsigned x,unsigned y){return std::to_string(x)+" / "+std::to_string(y);};
        window->setValue(active?std::to_string(s.width):"--");
        tap->setValue(active?pair(s.tap,s.trim):"--");
        groups->setText(training?SD_TEXT("失败轮次 / Tap","Pass / Tap"):SD_TEXT("各组窗口","Window widths"));
        groups->setValue(training?pair(tune.pass,tune.tap):active && !s.cached?pair(s.a,s.b)+(s.c?" / "+std::to_string(s.c):""):"--");
        window->setText(training?SD_TEXT("错误中断","Error IRQ"):SD_TEXT("有效窗口","Valid window"));
        if(training) {
            char mask[12];std::snprintf(mask,sizeof(mask),"%05X",tune.irq);
            window->setValue(mask);
        }
        check->setValue(active?pair(s.checks,4):"--");
        samples->setText(active && s.native?SD_TEXT("恢复重训","Recovery samples"):SD_TEXT("实测采样","Actual samples"));
        samples->setValue(active?(s.cached?SD_TEXT("缓存 · 19","Cache · 19"):std::to_string(s.scans)):"--");
    }
public:
    Element* createUI()override{
        auto *frame=new BrandFrame("R44.10  /  DDR166  ·  @SABER-BLUE");
        auto *list=new List();
        auto row=[&](const char* label){auto* p=new MenuRow48(label,"--");list->addItem(p);return p;};
        toggle=row(SD_TEXT("切换协议", "Switch protocol"));
        toggle->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            if(clicks45.tap(nowMs(),online && !working()?s.mode:0))photo45=!photo45;
            return true;
        });
        protocol=row(SD_TEXT("当前协议", "SD mode"));result=row(SD_TEXT("状态", "Status"));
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
            clicks45={};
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
        target=row(SD_TEXT("CMD19 采样数", "CMD19 samples"));
        target->setClickListener([this](u64 keys){
            if(!(keys&HidNpadButton_A))return false;
            clicks45={};
            readStatus();
            if(online && !working()){
                if(s.mode!=104)local=26;
                else if(!s.target)local=27;
                else if(!s.err){next=0;tsl::changeTo<CountMenu>(static_cast<Controller*>(this));return true;}
            }
            paint();return true;
        });
        samples=row(SD_TEXT("实测采样", "Actual samples"));check=row(SD_TEXT("参考读校验", "Read checks"));
        groups=row(SD_TEXT("各组窗口", "Window widths"));window=row(SD_TEXT("有效窗口", "Valid window"));tap=row("Tap / Trim");
        frame->setContent(list);return frame;
    }
    void update()override{
        if(clicks45.single(nowMs(),online && !working()?s.mode:0)){
            flip(clicks45.mode);
            const u64 start38=flushed42;
            prime34([start38](){
                const u64 spent=armTicksToNs(armGetSystemTick()-start38);
                if(spent<2000000ULL)svcSleepThread(2000000ULL-spent);
            });
            paint();
        }else if(nowMs()>=next){readStatus();paint();}
    }
    bool handleInput(u64 down,u64,const HidTouchState&,HidAnalogStickState,HidAnalogStickState)override{
        if(down & ~HidNpadButton_A)clicks45={};
        return false;
    }
};
class App final:public tsl::Overlay{
public:
    void onHide()override{clicks45={};}
    void initServices()override{mounted=R_SUCCEEDED(fsOpenSdCardFileSystem(&sd));}
    void exitServices()override{if(mounted)fsFsClose(&sd);}
    std::unique_ptr<tsl::Gui> loadInitialGui()override{return initially<Screen>();}
};
int main(int argc,char** argv){return tsl::loop<App>(argc,argv);}
