// Borrow the game's customization performer manager only while it is idle.
// Its own controller loads the model, motion, and physics and updates the camera.
struct Performer {
    Byte* manager=nullptr;
    int module=-1;
    bool draining=false;
    bool loaded=false;
} performer;

void FramePerformer(Byte* m) {
    // The idle preview reads the current eye/target directly. A destination
    // alone is ignored unless a customization camera tween is active.
    // Pull back toward the native 4.75 camera and keep the optical axis
    // parallel to the performer, centered in the right-hand panel.
    constexpr std::array<float,6> portrait{-.405f,1.055f,3.80f,-.405f,1.025f,-.35f};
    Write(m,0x688,portrait);
    Write(m,0x6A0,portrait);
}

bool UpdatePerformer(bool visible) {
    int id=-1;
    if (visible && !picker.leave && !picker.rows.empty()) {
        auto& row=picker.rows[picker.cursor];
        id=row.id>=0 ? row.id : row.resolved;
        if(id<0 && !picker.modelLogged){Log("No valid performer for this slot.");picker.modelLogged=true;}
    }
    if (performer.manager) {
        auto* m=performer.manager;
        if (id==performer.module && !performer.draining) FramePerformer(m);
        if (Read<int>(m,0x6FC)==0) Native<void (*)(Byte*)>(0x22DFA0)(m);
        if (id==performer.module && !performer.draining) {
            if (!performer.loaded && Read<int>(m,0x178)==9) {
                performer.loaded=true;
                char msg[144]{};
                std::snprintf(msg,sizeof msg,"Performer ready: module %d, handle %d, display %d, visible %d.",
                    Read<int>(m,0x148),Read<int>(m,4),Read<int>(m,0x620),int(Read<Byte>(m,0x638)));
                Log(msg);
            }
            return true;
        }
        performer.draining=true;
        Native<void (*)(Byte*,bool)>(0x2302F0)(m,false);
        if (!Native<bool (*)(Byte*)>(0x22F880)(m)) return false;
        performer={};
    }
    if (id<0) return true;
    auto* m=Native<Byte* (*)()>(0x22D900)();
    if (!m || Read<Byte>(m,0x6D8) || Native<bool (*)()>(0x1DE790)()) {
        if(!picker.modelLogged) {
            Log(m && !Read<Byte>(m,0x6D8) ? "Customization task is active." : "Performer manager unavailable or busy.");
            picker.modelLogged=true;
        }
        return true;
    }
    alignas(16) std::array<Byte,0x1D0> params{};
    Write(params.data(),4,1);
    for(int i=0;i<6;++i) {
        Write(params.data(),8+i*8,i==0?id:-1);
        Write(params.data(),12+i*8,-1);
        auto* config=params.data()+0x38+0x44*i;
        std::memset(config,0xFF,20);
        std::memset(config+0x28,1,5);
        std::memset(config+0x30,0xFF,20);
    }
    Write(m,0x578,-1);
    Native<void (*)(Byte*,const Byte*)>(0x22D910)(m,params.data());
    // Init leaves all six display modes at zero. Enable the model once it is ready.
    Native<void (*)(Byte*,int,int)>(0x2302E0)(m,0,1);
    FramePerformer(m);
    performer={m,id};
    Log("Requested native customization performer and pose.");
    return true;
}

void DrawSetup(const Byte* selector) {
    constexpr float sx=1920.f/1910, sy=1020.f/1007;
    auto put=[](FArt role,float x,float y,float w,float h,int z=27){
        DrawTexture(OriginalArt(role),{sx*x,sy*y,sx*w,sy*h},z,false);
    };
    DrawTexture(OriginalArt(FArt::StartBackground),{0,0,1920,1080},23,false,false,255,false,0,
                performer.manager && originalBuild);
    if (picker.rows.empty()) return;
    auto list=ActiveList(selector);
    const auto* db=list.count ? SongDb(list.songs[list.selected]) : nullptr;
    const int d=Native<int (*)(void*,unsigned)>(0x40CA50)(nullptr,list.difficulty);
    auto* profile=Native<const Byte* (*)()>(0x1D6510)();
    auto* record=ChartRecord(profile,picker.pv,d,list.edition);
    auto* chart=db && d>=0 && d<5 && list.edition<2 ?
        Native<const Byte* (*)(const Byte*,int,int)>(0x4BCA70)(db,d,list.edition) : nullptr;
    const int level=chart ? std::clamp(Read<int>(chart,0x40),0,20) : 0;
    int pv=picker.pv;
    SongLettering(picker.song.data(),pv,36*sx,110*sy,1060,80*sy);
    if ((pv>=600 && pv<=632) || (pv>=637 && pv<=642)) {
        auto role=FArt(int(FArt::S_PV_TXT01_600)+2*(pv-600-(pv>=637?4:0)));
        const auto& art=OriginalArt(role);
        float scale=std::min(1.45f,1020/art.width);
        put(role,36,164,art.width*scale,art.height*scale);
    }
    for(int i=0;i<90;++i)
        Fill({i*10*sx,287*sy,10*sx,64*sy},0x38383Bu|(unsigned(std::min(195,(90-i)*10))<<24),25);
    put(FArt(int(FArt::S_LEVEL_ESY_TXT)+std::clamp(d,0,3)),18,293,277,51);
    for(int i=0;i<10;++i) {
        const float x=(324+45*i)*sx;
        if (level<=2*i) Fill({x-4,317*sy-4,8,8},0x70808080,27);
        else FText(level==2*i+1?"\xE2\x98\x86":"\xE2\x98\x85",x,317*sy,45,47,30,0xFF08D3D0,1,false);
    }
    put(FArt::S_FRM_SONG2_01,10,384,676,432);
    put(FArt::S_FRM_TXT02,40,413,290,34,28);
    put(FArt::S_FRM_TXT01,40,497,260,34,28);
    put(FArt::S_FRM_TXT03,40,583,322,32,28);
    put(FArt::S_FRM_TXT06,40,667,276,32,28);
    put(FArt(int(FArt::S_RANK_HYPHEN_TXT)+BestRank(record)),378,410,284,39,28);
    char buf[80]{};
    std::snprintf(buf,sizeof buf,"%d",record?std::max(0,Read<int>(record,0x108)):0);
    FText(buf,662*sx,514*sy,285,39,30,white,2,false);
    for(int i=0;i<2;++i) {
        bool focus=picker.submenu==2 && picker.line==i;
        std::snprintf(buf,sizeof buf,"%s%s %d%s",focus?"< ":"",i?"STICK":"BUTTON",std::max(1,picker.sounds[i]),focus?" >":"");
        FText(buf,662*sx,(598+84*i)*sy,270,39,30,focus?aqua:white,2,false);
    }
    int item=Read<int>(selector,settings+0x34);
    if ((item || picker.submenu==1) && item>=0 && item<=3) {
        auto* name=Native<const char* (*)(int)>(0x239BC0)(0x2E+item);
        if(name) FText(name,662*sx,766*sy,580,36,30,picker.submenu==1?aqua:white,2,false);
    } else put(FArt::S_RANK_HYPHEN_TXT,421,749,245,38,28);
    put(FArt::StartLine,1220,126,207,32);
    put(FArt::StartCast,1413,67,87,96,28);
    if(picker.rows[picker.cursor].singer>=0) put(SingerIcon(picker.rows[picker.cursor].singer),1427,79,60,70,29);
    if (picker.slot<3) put(FArt(int(FArt::S_TXT_CAST_VO01)+picker.slot),1225,85,187,38);
    else {
        std::snprintf(buf,sizeof buf,"VOCALS %d",picker.slot+1);
        FText(buf,1231*sx,103*sy,180,36,30,fTextDark,0,false);
    }
    if (!picker.ready) {
        Fill({1060,175,770,61},0xDE222629,28);
        FText("<",1080,204,40,39,30,aqua);
        FText(picker.rows[picker.cursor].name.data(),1126,204,634,40,30);
        FText(">",1810,204,40,39,30,aqua,2);
    }
    for(int i=0;i<2;++i) {
        const float x=i?1248.f:965.f;
        Button(FArt::S_BTN_SBG_A,FArt::S_BTN_SBG_B,{(x-12)*sx,876*sy,288*sx,108*sy},
            {x*sx,891*sy,265*sx,87*sy},picker.cycle.focus==i,27);
        put(FArt::S_ICON_SUB,x+16,907,53,47,28);
        put(i?FArt::S_BTN_TXT_SE:FArt::S_BTN_TXT_ITEM,x+(i?101:72),899,i?118.f:164.f,62,28);
    }
    Button(FArt::ModuleButton,FArt::ModuleDim,{1525*sx,835*sy,340*sx,148*sy},
        {1535*sx,847*sy,320*sx,128*sy},picker.cycle.focus==2,27);
    put(FArt::StartText,1639,893,112,36,28);
}

