FArt SingerIcon(int singer) {
    constexpr FArt icons[]{FArt::ChMiku,FArt::ChRin,FArt::ChLen,FArt::ChLuka,
        FArt::ChExtra,FArt::ChExtra,FArt::ChKaito,FArt::ChMeiko,FArt::ChExtra,FArt::ChExtra};
    return singer>=0 && singer<10 ? icons[singer] : FArt::ChUnknown;
}

// SEL_PV selected buttons use a second full-size copy that grows over 60 frames.
void Button(FArt active,FArt idle,Rect lit,Rect unlit,bool selected,int z) {
    DrawTexture(OriginalArt(idle),unlit,z,false);
    if(!selected) return;
    const auto& art=OriginalArt(active);
    DrawTexture(art,lit,z,false);
    const auto now=GetTickCount64();
    static ULONGLONG epoch=0;
    static int previous=-1;
    const int key=int(picker.cycle.step)*8+picker.cycle.focus*2+int(picker.cycle.no);
    if(key!=previous){previous=key;epoch=now;}
    const float frame=float((now-epoch)%1000)*.06f;
    const float t=std::clamp((frame-10.f)/49.f,0.f,1.f);
    const auto alpha=Byte(127.5f*std::min(frame*.1f,1.f-t));
    const float dx=.1f*lit.width*t,dy=.1f*lit.height*t;
    DrawTexture(art,{lit.x-dx,lit.y-dy,lit.width+2*dx,lit.height+2*dy},z,false,false,alpha,true);
}

void DrawQuestion() {
    Fill({0,0,1920,1080},0x88C2DFDF,31);
    DrawTexture(OriginalArt(FArt::DialogTop),{632,283,656,514},31,false);
    FText("Play this song?",960,478,580,48,31,white,1,false);
    for(int i=0;i<2;++i){
        const float x=i?1120.f:800.f;
        const bool selected=picker.cycle.no==(i==1);
        Button(FArt::S_BTN_SBG_A,FArt::S_BTN_SBG_B,{x-144,604,288,108},{x-134,618,268,88},selected,31);
        FText(i?"No":"Yes",x,658,170,37,31,white,1,false);
    }
}

void DrawChoice(const Byte* selector) {
    auto list=ActiveList(selector);
    Fill({0,0,1920,1080},midnight,23);
    if(!list.count) { FText("Loading...",960,540,840,44,29,white,1);return; }
    const auto* profile=Native<const Byte* (*)()>(0x1D6510)();
    const int d=Native<int (*)(void*,unsigned)>(0x40CA50)(nullptr,list.difficulty);
    const int tab=int(std::min(3u,list.difficulty));
    layerCeiling=27;
    FSprite(FArt::Backdrop,{0,0,960,544},24);
    DrawHeader("Select a song.");
    DrawFTabs(list.difficulty);
    DrawFList(list,profile,d);
    layerCeiling=31;
    if(picker.rows.empty()){ DrawFDetails(list,profile,d);FFooter(true);return; }
    Fill({0,92,1920,928},0x93C4E6E5,28);
    DrawTexture(OriginalArt(FArt(int(FArt::UpperEasy)+tab)),{1140,115,752,330},28,false);
    DrawTexture(OriginalArt(FArt(int(FArt::ChoiceEasy)+tab)),{20,444,1872,548},28,false);
    layerFloor=29;
    DrawFDetails(list,profile,d,true);
    layerFloor=0;
    constexpr FArt labels[]{FArt::EasyText,FArt::NormalText,FArt::HardText,FArt::ExtremeText};
    auto& label=OriginalArt(labels[tab]);
    if(list.difficulty==4) FText("EX EXTREME",57,500,540,43,30);
    else DrawTexture(label,{57,484,label.width*2,label.height*2},30,false);
    DrawTexture(OriginalArt(FArt::SongIcon),{52,558,88,88},30,false);
    FText(picker.song.data(),151,605,753,48,30);
    int rank=BestRank(ChartRecord(profile,picker.pv,d,list.edition));
    if(rank>=2) DrawTexture(OriginalArt(fBadges[rank-2]),{940,560,88,88},30,false);
    auto& row=picker.choices[0] ? picker.rows[picker.choices[0]] : picker.lead;
    const char* name=row.name.data();
    if(row.resolved>=0) for(const auto& c:picker.rows) if(c.id==row.resolved){name=c.name.data();break;}
    DrawTexture(OriginalArt(FArt::ChoiceCast),{44,666,824,100},29,false);
    DrawTexture(OriginalArt(FArt::S_TXT_CAST_VO01),{46,688,190,39},30,false);
    if(row.singer>=0) DrawTexture(OriginalArt(SingerIcon(row.singer)),{250,680,64,72},30,false);
    FText(name,338,717,486,40,30,fTextDark,0,false);
    for(int i=0;i<3;++i){
        bool on=picker.cycle.focus==i;
        float x=958.f+288*i;
        if(i==2){
            Button(FArt::ModuleButton,FArt::ModuleDim,{1531,844,340,148},{1541,854,320,128},on,29);
            DrawTexture(OriginalArt(FArt::StartText),{1644,902,110,34},30,false);
        }else{
            Button(FArt::S_BTN_SBG_A,FArt::S_BTN_SBG_B,{x-10,889,288,108},{x,899,268,88},on,29);
            DrawTexture(OriginalArt(i?FArt::Watch:FArt::Custom),
                i?Rect{x+37,924,194,30}:Rect{x+55,924,158,30},30,false);
        }
    }
    FFooter(false);
    if(picker.videoHint) FText("Use the native PV mode for video playback.",40,1050,1100,36,31);
    if(picker.cycle.step==Step::Question) DrawQuestion();
}

