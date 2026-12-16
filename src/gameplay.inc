// Steam 1.04 PV task. Chain the original slots so New Classics retains its
// loader, chart state and all scoring, note and timing code.
namespace hud {
using Style=int (*)();
using Submit=Byte* (*)(void*,Byte*);
constexpr std::uint32_t setId=0x5D174510;
constexpr const char* names[]={
#define HUD(target,source,w,h) "SPR_GAM_CMN_" #target,
#define ALT(target,source,w,h) "SPR_GAM_EXTRA_" #target,
#define ART(target,source,w,h) nullptr,
#include "hud_map.inc"
#undef HUD
#undef ALT
#undef ART
};
enum Slot {
#define HUD(target,source,w,h) target,
#define ALT HUD
#define ART HUD
#include "hud_map.inc"
#undef HUD
#undef ALT
#undef ART
};
std::array<Art,std::size(names)> pieces{};
struct Pair { std::uint32_t from,to; };
std::array<Pair,std::size(names)> pairs{};
size_t count=0;
Style style{};
Submit submit{};
Control control{};
Destroy destroy{};
bool requested=false,held=false,ready=false;
std::atomic_bool active{false};
std::atomic_uint hits{0};
#include "frame.inc"

bool Applies(bool skin,int mode,int type) {
    return skin && mode==1 && type!=3 && type!=6;
}

// PS3 labels are 32 px tall at 720p. MM+ uses different transforms for
// standalone judgments, combos and the smaller 02 cells.
void FitJudgment(Byte* cmd,unsigned slot) {
    if(slot<VALU_COOL01 || slot>VALU_FINE03) return;
    constexpr float widths[]={204,138,204,204,194,132,194};
    constexpr float heights[]={54,36,54,54,54,38,54};
    const unsigned i=slot-VALU_COOL01;
    const float w=widths[i],h=heights[i];
    const float x=Read<float>(cmd,0x60),y=Read<float>(cmd,0x74);
    const float base=h==54 ? .68f : 1.02f;
    if(!(y>=base-.04f && y<=base*1.19f && x>=.50f && x<=1.26f)) return;
    if(std::abs(Read<float>(cmd,0x64))>.001f || std::abs(Read<float>(cmd,0x70))>.001f) return;
    // Leave room for the first digit at +84 even on the largest combo frame.
    const float peak=x<.65f ? 1.02f : 1.15f;
    const float scale=48.f/h*std::clamp(y/base,1.f,peak);
    // Retain the transformed center of the AET cell.
    const bool column=Read<float>(cmd,0x90)==0 && Read<float>(cmd,0x94)==0 &&
        (Read<float>(cmd,0x6c)!=0 || Read<float>(cmd,0x7c)!=0);
    const int tx=column?0x6c:0x90,ty=column?0x7c:0x94;
    Write(cmd,tx,Read<float>(cmd,tx)+(x-scale)*w*.5f);
    Write(cmd,ty,Read<float>(cmd,ty)+(y-scale)*h*.5f);
    Write(cmd,0x60,scale);
    Write(cmd,0x74,scale);
}

Byte* SubmitHud(void* manager,Byte* args) {
    if(active.load(std::memory_order_acquire) && args) {
        const auto id=Read<std::uint32_t>(args,4);
        const auto end=pairs.begin()+count;
        const auto it=std::lower_bound(pairs.begin(),end,id,
            [](Pair pair,std::uint32_t key){return pair.from<key;});
        if(it!=end && it->from==id) {
            // Use the original engine submission path for UVs and texture
            // ownership. Never mutate an AET's persistent sprite arguments.
            alignas(16) std::array<Byte,0x160> copy;
            std::memcpy(copy.data(),args,copy.size());
            Write(copy.data(),4,it->to);
            FitJudgment(copy.data(),it->to-setId-1);
            auto* out=submit(manager,copy.data());
            if(out) {
                hits.fetch_add(1,std::memory_order_relaxed);
                return out;
            }
        }
    }
    return submit(manager,args);
}

void Prepare() {
    if(!requested) {
        requested=true;
        constexpr char name[]="SPR_DFS_HUD";
        held=RequestSpriteSet({name,name+sizeof(name)-1},setId)==setId;
        if(!held) Log("Console HUD atlas unavailable. Keeping stock artwork.");
    }
    if(!held || ready || Native<bool (*)(std::uint32_t)>(0x5B4810)(setId)) return;
    for(size_t i=0;i<std::size(names);++i) {
        const auto target=setId+1+static_cast<std::uint32_t>(i);
        pieces[i]=ReadJacket(target);
        if(!names[i] || pieces[i].width<=0) continue;
        const StringRange key{names[i],names[i]+std::strlen(names[i])};
        const auto* record=Native<const Byte* (*)(void*,const StringRange&)>(0x5BC8F0)(nullptr,key);
        if(!record) continue;
        const auto id=Read<std::uint32_t>(record,0);
        if(id!=UINT32_MAX) pairs[count++]={id,target};
    }
    std::sort(pairs.begin(),pairs.begin()+count,[](Pair a,Pair b){return a.from<b.from;});
    PrepareFrame();
    ready=true;
    char msg[120]{};
    std::snprintf(msg,sizeof msg,"Console HUD: %zu/%d swaps, %zu frame bindings.",count,int(FRM_TOP01),bindingCount);
    Log(msg);
}

bool CtrlGame(Byte* task) {
    const bool done=control(task);
    const auto* info=Native<const Byte* (*)()>(0x27DD90)();
    const bool show=!done && info && Applies(enabled,style(),Read<int>(info,0));
    if(show) {
        Prepare();
        if(ready && framesEnabled) LoadFArt();
    }
    active.store(show && ready && count>0,std::memory_order_release);
    return done;
}

bool DestGame(Byte* task) {
    active=false;
    const bool done=destroy(task);
    if(done && requested) {
        if(held) Native<void (*)(std::uint32_t)>(0x5B48B0)(setId);
        char msg[96]{};
        std::snprintf(msg,sizeof msg,"Console HUD finished: %u sprite substitutions.",hits.exchange(0));
        Log(msg);
        count=0;
        ResetFrame();
        ReleaseFArt();
        playTitle={};
        requested=held=ready=false;
    }
    return done;
}

bool InstallHud(Byte* base) {
    const auto nc=GetModuleHandleW(L"NewClassics.dll");
    if(!nc) return false;
    auto proc=GetProcAddress(nc,"GetStateGameStyle");
    if(!proc) return false;
    std::memcpy(&style,&proc,sizeof style);
    auto* slots=base+0xCB9448;
    if(Read<Byte*>(slots-8,0)!=base+0x5DA040 || Read<Byte*>(slots,16)!=base+0x5DA090) return false;
    control=Read<Control>(slots,0);
    destroy=Read<Destroy>(slots,8);
    if(!IsExecutable(control) || !IsExecutable(destroy)) return false;
    constexpr Byte prologue[]{0x48,0x89,0x5C,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x48,0x89,0x4C,0x24,0x08};
    DWORD old{},ignored{};
    if(!VirtualProtect(slots,16,PAGE_READWRITE,&old)) return false;
    const bool installed=InstallCallback(base+0x5B8F80,prologue,&SubmitHud,submit);
    if(installed) {
        constexpr Byte printer[]{0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x10,0x48,0x89,0x78,0x18};
        if(!InstallCallback(base+0x27B160,printer,&PrintHudLine,originalLine))
            Log("Native PV text printer changed. Keeping default lyric positions.");
        Write(slots,0,&CtrlGame);
        Write(slots,8,&DestGame);
    }
    VirtualProtect(slots,16,old,&ignored);
    return installed;
}
}
