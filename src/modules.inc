// Mega Mix v1.04 start settings live at selector + 0x78 during state 8.
constexpr size_t settings = 0x78;
constexpr std::array singers{"Hatsune Miku", "Kagamine Rin", "Kagamine Len", "Megurine Luka",
    "Akita Neru", "Yowane Haku", "KAITO", "MEIKO", "Sakine Meiko", "Kasane Teto"};
struct Costume {
    int id = -1, singer = -1, order = 0;
    unsigned set = UINT32_MAX, sprite = UINT32_MAX;
    std::array<char,192> name{};
    int resolved = -1, costume = -1;
};
#include "flow.h"
struct ModuleMenu {
    std::vector<Costume> rows;
    int pv = -1, cursor = 0, slot = 0;
    std::array<int,6> choices{};
    std::array<char,192> song{};
    bool ready = true;
    Cycle cycle;
    bool videoHint=false;
    bool modelLogged=false;
    Costume lead;
    int leave = 0, submenu = 0, line = 0;
    std::array<int,2> sounds{-1,-1}, defaults{-1,-1};
    bool pageKey = false;
    ULONGLONG nextMove = 0;
} picker;
struct Cast {
    int pv = -1;
    std::array<int,6> ids{-1,-1,-1,-1,-1,-1};
    std::array<int,2> sounds{-1,-1};
} pendingCast;

std::string_view EffectName(int channel, int id) {
    if (id < 0) return {};
    auto* entry=Native<const Byte* (*)(int)>(channel ? 0x40F3B0 : 0x3F7540)(id);
    return entry ? GameString(entry+0x28) : std::string_view{};
}

using Launch = bool (*)(Byte*);
Launch launchGame;

bool LaunchWithCast(Byte* args) {
    const Cast play = pendingCast;
    pendingCast = {};
    if (args && play.pv >= 0 && Read<int>(args,0) == play.pv) {
        for (size_t i = 0; i < play.ids.size(); ++i) {
            if (play.ids[i] >= 0) Write(args,0x20 + i*4,play.ids[i]);
        }
        for (int i=0;i<2;++i) {
            auto name=EffectName(i,play.sounds[i]);
            if (!name.empty()) Native<void (*)(Byte*,const char*,size_t)>(0x14BA50)(
                args+0xD0+i*0x20,name.data(),name.size());
        }
        Log("Passed the selected modules to the rhythm game.");
    }
    return launchGame(args);
}

// Only the normal rhythm game task receives this per-play copy. The profile is never written.
bool InstallCast(Byte* base) {
    auto* entry = base + 0x5DA0D0;
    constexpr Byte prologue[]{0x48,0x89,0x5C,0x24,0x10,0x57,0x48,0x83,0xEC,0x20,
                            0x48,0x8B,0xD9,0xB9,0x10,0,0,0};
    return InstallCallback(entry,prologue,&LaunchWithCast,launchGame);
}

std::array<char,192> playTitle{};
void ClosePicker() {
    picker = {};
}

int SavedModule() {
    const auto* profile = Native<const Byte* (*)()>(0x1D6510)();
    if (!profile || picker.pv < 0) return -1;
    const Byte* outfit = nullptr;
    if (Read<int>(profile,0x169410)<3) {
        auto* common = Native<const Byte* (*)(const Byte*)>(0x1D5C80)(profile);
        if (common) {
            unsigned index=Read<unsigned>(common,0x6A8);
            if(index<3) outfit=common+index*0x238;
        }
        if (picker.slot!=0) return -1;
    } else {
        auto* song = Native<const Byte* (*)(const Byte*,int)>(0x1D5D50)(profile,picker.pv);
        if(song) outfit=Native<const Byte* (*)(const Byte*,int)>(0x1D9E20)(song,picker.slot);
    }
    return outfit ? Native<int (*)(const Byte*)>(0x1D94F0)(outfit) : -1;
}

struct SongCast { int pv,slot,singer,costume; };
constexpr SongCast defaultsBySong[]{
#include "../build/FCast.inc"
};
void RefreshOutfit() {
    auto& current=picker.rows.front();
    current={};
    current.name=FitTitle("Song default",240,14);
    int saved=SavedModule(), singer=-1, suit=-1, origin=0;
    for(const auto& c:defaultsBySong) if(c.pv==picker.pv && c.slot==picker.slot){
        singer=c.singer; suit=c.costume; break;
    }
    for(const auto& r:picker.rows) if(r.id==0 && r.singer==0) origin=r.costume;
    int best=0;
    for(const auto& r:picker.rows) {
        if(r.id<0) continue;
        int score=r.id==saved ? 5 : r.singer==singer ?
            (r.costume==suit-1+origin ? 4 : r.costume==origin ? 3 : 2) : 0;
        if(score<=best) continue;
        current=r;
        current.resolved=r.id;
        current.id=-1; // keep the game's launch choice unless the player explicitly changes it
        best=score;
    }
    if(picker.slot==0) picker.lead=current;
    char msg[384]{};
    std::snprintf(msg,sizeof msg,"PV %d slot %d: %zu modules, saved %d, preview %d (%s), singer %d",
        picker.pv,picker.slot,picker.rows.size()-1,saved,current.resolved,current.name.data(),current.singer);
    Log(msg);
}

void OpenPicker(const Byte* selector) {
    ClosePicker();
    pendingCast = {};
    if(auto* input=Native<const void* (*)(int)>(0x2AC970)(0))
        picker.cycle.pressed=Native<bool (*)(const void*,int)>(0x2AAF80)(input,10);
    picker.pv = Read<int>(selector,settings+0x50);
    auto list = ActiveList(selector);
    if(list.count) {
        auto* selected=list.songs[list.selected];
        if(selected && !Read<Byte>(selected,0x41)) {
            if(auto* db=SongDb(selected)) picker.pv=Read<int>(db,0);
        }
    }
    auto* profile=Native<const Byte* (*)()>(0x1D6510)();
    if (profile && picker.pv>=0) {
        auto* se=Native<const Byte* (*)(const Byte*,int,bool)>(0x1D5F40)(profile,picker.pv,false);
        if (se) picker.sounds=picker.defaults={Read<int>(se,0),Read<int>(se,12)};
    }
    if (list.count) {
        auto* song = list.songs[list.selected];
        picker.song = FitTitle(GameString(selector+settings+0x58),4096,19);
        if (!picker.song[0]) picker.song=FitTitle(Title(song,SongDb(song)),4096,19);
    }
    Costume current;
    current.name = FitTitle("Song default",200,14);
    picker.rows.push_back(current);
    auto* db = Native<const Byte* (*)()>(0x441B60)();
    if (!db) {Log("Module database unavailable.");return;}
    // The first vector contains the regular modules. The second holds special choices.
    auto first = Read<uintptr_t>(db,0), last = Read<uintptr_t>(db,8);
    if (!first || last < first || (last-first)%0xC0 || last-first > 100000*0xC0) {
        Log("No readable module records."); return;
    }
    for (auto p = first; p < last; p += 0xC0) {
        auto* row = reinterpret_cast<const Byte*>(p);
        int id = Read<int>(row,0), singer = Read<int>(row,8);
        if (id < 0 || singer < 0 || singer >= int(singers.size()) || Read<Byte>(row,0xBC)) continue;
        Costume c{id,singer,Read<int>(row,4),Read<unsigned>(row,0x68),Read<unsigned>(row,0x70)};
        c.costume=Read<int>(row,12);
        auto name = GameString(row+0x80);
        c.name = FitTitle(name.empty() ? singers[singer] : name,480,16);
        picker.rows.push_back(c);
    }
    std::stable_sort(picker.rows.begin()+1,picker.rows.end(),[](const Costume& a,const Costume& b) {
        return a.singer == b.singer ? a.order < b.order : a.singer < b.singer;
    });
    RefreshOutfit();
    Log("1/4 Song details opened.");
}

bool InSettings(const Byte* selector) {
    const int state = Read<int>(selector,stateOffset);
    return state >= 7 && state <= 8 && !Read<Byte>(selector,rankingOffset) && !Native<bool (*)()>(0x6D8D50)();
}

#include "choice.inc"
#include "setup.inc"

bool PickerInput(Byte* selector) {
    auto* s = selector+settings;
    if (Read<int>(selector,stateOffset)!=8 || Read<Byte>(s,0x31) || Read<Byte>(s,0x30)) return false;
    if (picker.rows.empty()) OpenPicker(selector);
    if (picker.leave) {
        if (performer.manager) return true;
        const bool start=picker.leave==10;
        picker.leave=0;
        if (start) {
            Write(s,0,3);
            Native<void (*)(Byte*)>(0x6FAF80)(s);
            Write(s,0x33,Byte{1});
            Write(s,0x31,Byte{1});
        } else {
            Native<void (*)()>(0x1A7F20)();
            Write(s,0x31,std::uint16_t{0x101});
        }
        Native<void (*)(Byte*,bool)>(0x6FC130)(s,start);
        return true;
    }
    const auto* input = Native<const void* (*)(int)>(0x2AC970)(0);
    if (!input) return false;
    const bool next = (GetAsyncKeyState(VK_NEXT)&0x8000)!=0;
    const bool prev = (GetAsyncKeyState(VK_PRIOR)&0x8000)!=0;
    const bool changePage = !picker.pageKey && (next || prev);
    picker.pageKey = next || prev;
    const auto tap = [input](int key){ return Native<bool (*)(const void*,int)>(0x2AB260)(input,key); };
    const auto now = GetTickCount64();
    bool fresh = false;
    const auto move = [&](int key,int alt,int pad){
        if (tap(key) || tap(alt) || tap(pad)) { fresh=true; return true; }
        return now>=picker.nextMove && Native<bool (*)(const void*,int)>(0x2AB270)(input,key);
    };
    const bool up=move(3,152,156), down=move(4,153,157);
    const bool left=move(5,154,158), right=move(6,155,159);
    if (up || down || left || right) picker.nextMove=now+(fresh ? 330 : 105);
    const bool ok=picker.cycle.edge(Native<bool (*)(const void*,int)>(0x2AAF80)(input,10));
    if(picker.cycle.step!=Step::Setup) {
        auto before=picker.cycle.step;
        if(left || right || ok || tap(9)) picker.videoHint=false;
        auto act=picker.cycle.advance(ok,tap(9),right?1:left?-1:0);
        if ((before==Step::Details && picker.cycle.step==Step::Question) ||
            (before==Step::Question && picker.cycle.step==Step::Setup)) ConfirmCue();
        if(act==Action::Back) {pendingCast={};picker.leave=9;}
        if(act==Action::Customize) {
            picker.cycle.step=Step::Setup;
            picker.cycle.focus=2;
            picker.ready=false;
        }
        if(act==Action::Video) picker.videoHint=true;
        if(before!=picker.cycle.step) Log(picker.cycle.step==Step::Question?"2/4 Play this song?":
            picker.cycle.step==Step::Setup?"3/4 Setup opened.":"Returned to song details.");
        return true;
    }
    const int count=int(picker.rows.size());
    if (tap(9)) {
        if (picker.submenu) picker.submenu=0;
        else if (!picker.ready) {
            picker.cursor=picker.choices[picker.slot];
            picker.ready=true;
        } else { pendingCast={}; picker.cycle.advance(false,true,0); }
        return true;
    }
    if (picker.ready) {
        if (picker.submenu) {
            if (ok) picker.submenu=0;
            else if (picker.submenu==1 && (left || right || up || down)) {
                Write(s,0x34,(Read<int>(s,0x34)+((right||down)?1:3))&3);
            } else if (up || down) picker.line^=1;
            else if (left || right) {
                int& sound=picker.sounds[picker.line];
                int candidate=std::clamp(sound,0,99)+(right?1:-1);
                sound=candidate>0 && candidate<=99 && !EffectName(picker.line,candidate).empty()
                    ? candidate : picker.defaults[picker.line];
            }
        } else if (changePage) {
            picker.slot=(picker.slot+(next?1:5))%6;
            picker.cursor=picker.choices[picker.slot];
            RefreshOutfit();
        } else if (left || right) picker.cycle.advance(false,false,right?1:-1);
        else if (up) picker.ready=false;
        else if (ok && picker.cycle.focus!=2) { picker.submenu=picker.cycle.focus+1; picker.line=0; }
        else if (ok && picker.cycle.advance(true,false,0)==Action::Launch) {
            pendingCast = {};
            pendingCast.pv=picker.pv;
            playTitle=picker.song;
            for (size_t i=0;i<6;++i) pendingCast.ids[i]=picker.rows[picker.choices[i]].id;
            for (int i=0;i<2;++i) if (picker.sounds[i]!=picker.defaults[i]) pendingCast.sounds[i]=picker.sounds[i];
            picker.leave=10;
            Log("4/4 Start confirmed.");
        }
    } else if (ok) {
        picker.choices[picker.slot]=picker.cursor;
        picker.ready=true;
    } else if (left || right || up || down || changePage) {
        int delta = changePage ? (next?10:-10) : (left||up) ? -1 : 1;
        picker.cursor=((picker.cursor+delta)%count+count)%count;
    } else return true;
    return true;
}

