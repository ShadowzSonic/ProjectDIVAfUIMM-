// Match commands after the engine resolves sprite IDs to packed set/index.
// Only suppress a bar when its replacement can be drawn in the same batch.
enum class Part { Top, Bottom, Bar, Life, Score, Level, Plate, Locked, Window, Label };
struct Mask { const char* name; Part part; };
constexpr Mask masks[]={
#define MASK(n,p) {"SPR_GAM_CMN_" #n, Part::p},
#include "hud_mask.inc"
#undef MASK
};
struct Binding { unsigned packed; Part part; int variant=0; };
std::array<Binding,std::size(masks)+48> bindings{};
size_t bindingCount{};
bool framesEnabled=false,loggedFrame=false;
#include "life.inc"

void ResetFrame(){
    bindingCount=0;
    framesEnabled=loggedFrame=false;
    gauge={};
}

void Bind(unsigned id,Part part,int variant=0){
    const auto* record=Native<const Byte* (*)(void*,unsigned)>(0x5BC870)(nullptr,id);
    if(!record) return;
    const unsigned packed=Read<unsigned>(record,0x18);
    if(packed!=UINT32_MAX && bindingCount<bindings.size()) bindings[bindingCount++]={packed,part,variant};
}

#include "pause.inc"

void PrepareFrame(){
    ResetFrame();
    if(!originalBuild || std::any_of(pieces.begin(),pieces.end(),[](Art a){return a.width<=0;})) return;
    for(auto mask:masks){
        const StringRange key{mask.name,mask.name+std::strlen(mask.name)};
        const auto* record=Native<const Byte* (*)(void*,const StringRange&)>(0x5BC8F0)(nullptr,key);
        if(record) Bind(Read<unsigned>(record,0),mask.part);
    }
    for(int i=SCORE_NUM_00;i<=SCORE_NUM_09;++i) Bind(pieces[i].id,Part::Score);
    for(int i=ICON_SONG_TIT;i<=LV_INFO_NML;++i) Bind(pieces[i].id,Part::Level);
    BindPause();
    std::sort(bindings.begin(),bindings.begin()+bindingCount,[](Binding a,Binding b){return a.packed<b.packed;});
    framesEnabled=true;
}

struct Meter {
    int life,score,difficulty;
    float rate,top,bottom;
    std::array<float,3> thresholds;
    bool perfect;
    bool paused;
};
// Steam 1.04 uses correct COOL + FINE against the chart total for Perfect.
// A final grade from the game takes precedence, including modded results.
bool IsPerfect(int grade,int total,int cool,int fine){
    return grade==5 || (grade==0 && total>0 && cool>=0 && fine>=0 && cool<=total && fine==total-cool);
}
int BarColor(const Meter& m){
    if(m.perfect) return RANK_BAR_P;
    if(m.rate>=m.thresholds[2]) return RANK_BAR_E;
    if(m.rate>=m.thresholds[1]) return RANK_BAR_G;
    if(m.rate>=m.thresholds[0]) return RANK_BAR_S;
    return RANK_BAR_C;
}
template<class Draw> void GradeDividers(const Meter& m,Draw draw){
    float last=0;
    for(float mark:m.thresholds){
        if(mark>last && mark<100){draw(mark*.01f);last=mark;}
    }
}
constexpr float lowerFrameY=942.f;
constexpr float trackStart=251.f,trackSpan=1332.f,trackEndInset=15.f;
// Steam 1.04 shares this printer between the title (16) and lyrics (17).
// Keep the game's font, outline, color and visibility decisions.
using PrintLine=void (*)(float,float,int,int,const char*,bool,unsigned,const Rect*);
PrintLine originalLine{};
bool UseFTitle(){
    return originalLine && playTitle[0] && active.load() && framesEnabled && fSpritesReady;
}
void PrintHudLine(float x,float y,int resolution,int priority,const char* text,bool centered,unsigned color,const Rect* clip){
    if(priority==16 && UseFTitle()) return;
    if(priority==17 && text && *text && !clip && active.load() && framesEnabled && fSpritesReady){
        x=trackStart;
        y=lowerFrameY-4.f;
        for(const char* c=text;*c && y>150.f;++c)
            if(*c=='\n' && c[1]) y-=54.f;
        resolution=fullHd;
        centered=false;
    }
    originalLine(x,y,resolution,priority,text,centered,color,clip);
}
void Paint(const Meter& m,bool top,bool bottom){
    gauge.Update(m.life,m.paused,GetTickCount64());
    const bool danger=gauge.level<3;
    auto put=[](int slot,float x,float y,float w,float h,int z,Byte opacity=255,Color tint=0xFFFFFFu){
        DrawTexture(pieces[slot],{x,y,w,h},z,false,false,opacity,false,0,false,tint);
    };
    if(top){
        const float y=-m.top;
        put(danger?FRM_TOP02_R:FRM_TOP02,0,y,759,84,12);
        put(danger?FRM_TOP01_R:FRM_TOP01,759,y,1161,84,12);
        put(ICON_SONG_TIT,18,y+12,40,42,13);
        if(UseFTitle()) FText(playTitle.data(),70,y+34,886,34,13);
        constexpr int levels[]{F_ESY,F_NML,F_HRD,F_EXT};
        if(m.difficulty==4) FText("EX EXTREME",1240,y+32,290,34,13,white,1);
        else {
            const int slot=levels[std::clamp(m.difficulty,0,3)];
            put(slot,1084,y+8,312,48,13);
        }
        int score=std::clamp(m.score,0,99999999);
        const bool wide=score>=10000000;
        for(int i=0;i<8;++i){
            if(wide) put(SCORE_NUM_00+score%10,1866.f-30*i,y+12,44,46,13);
            else put(SCORE_NUM_00+score%10,1858.f-34*i,y+8,52,54,13);
            score/=10;
            if(!score && i>=6) break;
        }
    }
    if(!bottom) return;
    const float y=lowerFrameY+m.bottom;
    put(danger?FRM_BTM01_R:FRM_BTM01,0,y,1920,138,12);
    put(danger?FRM_BTM03_R:FRM_BTM03,0,y-117,267,255,12);
    put(danger?FRM_BTM02_R:FRM_BTM02,6,y-67.5f,210,207,13);
    PaintLife(y+37.5f);
    // New Classics provides the actual chart percentage. Fill the F track
    // from it without changing score or imposing any grade on the result.
    const float amount=std::clamp(m.rate*.01f,0.f,1.f);
    constexpr float start=trackStart, span=trackSpan;
    put(GradeTrack,start-trackEndInset,y+44,span+2*trackEndInset,24,13);
    if(amount>0) put(BarColor(m),start,y+48,span*amount,16,14);
    GradeDividers(m,[&](float fraction){
        put(RANK_BORDER,std::round(start+span*fraction-1.5f),y+48,3,15,15);
    });
    char text[32]{};
    std::snprintf(text,sizeof text,"%.2f%%",double(m.rate));
    FText(text,1845,y+64,192,36,15,white,2);
}

template<class Renderer>
void ReplaceFrames(Byte* manager,const Meter& m,Renderer paint){
    if(!manager || !framesEnabled || !fSpritesReady) return;
    struct Match {Byte* command; Part part;};
    std::array<Match,256> matches{};
    size_t used=0;
    bool top=false,bottom=false;
    PauseMenu menu{};
    for(int q=0;q<64;++q){
        auto* chunk=Read<Byte*>(manager,0x10+q*24);
        for(int step=0;chunk && step<256;++step,chunk=Read<Byte*>(chunk,8)){
            const int size=Read<int>(chunk,0);
            if(size<0 || size>16) return;
            for(int i=0;i<size;++i){
                auto* cmd=chunk+16+i*0x160;
                const auto id=Read<unsigned>(cmd,4);
                if(id==UINT32_MAX || !Read<Byte>(cmd,11)) continue;
                auto end=bindings.begin()+bindingCount;
                const auto it=std::lower_bound(bindings.begin(),end,id,[](Binding a,unsigned b){return a.packed<b;});
                if(it==end || it->packed!=id) continue;
                if(it->part>=Part::Plate){
                    menu.Add(cmd,*it);
                    continue;
                }
                if(used==matches.size()) return;
                matches[used++]={cmd,it->part};
                top|=it->part==Part::Top;
                bottom|=it->part==Part::Bottom;
            }
        }
    }
    menu.Render(PaintPause);
    if(!top && !bottom) return;
    if(!paint(m,top,bottom)) return;
    for(size_t i=0;i<used;++i){
        const auto [cmd,part]=matches[i];
        const bool lower=part==Part::Bottom || part==Part::Bar;
        if(lower?bottom:top) Write(cmd,11,Byte{0});
    }
    if(!loggedFrame && top && bottom){Log("F top and bottom frames active.");loggedFrame=true;}
}
void Compose(Byte* manager){
    if(!active.load() || !framesEnabled || !manager || !fSpritesReady) return;
    const auto* pv=Native<const Byte* (*)()>(0x266720)();
    const auto* info=Native<const Byte* (*)()>(0x27DD90)();
    if(!pv || !info) return;
    const auto* ui=pv+0x2C900;
    const int difficulty=Read<int>(info,4);
    if(difficulty<0 || difficulty>4) return;
    // Same clear value and difficulty tables as the native gauge.
    Meter m{Read<int>(pv,0x2D234),Read<int>(pv,0x2D238),difficulty,
        Read<float>(pv,0x2D304),Read<float>(ui,0x1F0),Read<float>(ui,0x1E0),
        {Read<float>(pv,0x2D308),Read<float>(game,0xBE9E28+4*difficulty),
         Read<float>(game,0xBE9E10+4*difficulty)},
        IsPerfect(Read<int>(pv,0x2D190),Read<int>(pv,0x2D28C),
                  Read<int>(pv,0x2D274),Read<int>(pv,0x2D278)),Read<Byte>(pv,1)!=0};
    if(m.life<0 || m.life>255 || !std::isfinite(m.rate) || !std::isfinite(m.top) || !std::isfinite(m.bottom)) return;
    ReplaceFrames(manager,m,[](const Meter& data,bool top,bool bottom){
        composingHud=true;
        hudFailed=false;
        Paint(data,top,bottom);
        composingHud=false;
        return !hudFailed;
    });
}
