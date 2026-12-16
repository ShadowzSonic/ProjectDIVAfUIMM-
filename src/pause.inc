// Steam's TOPMENU labels encode the action and the current cursor separately
// from the panel. Read the live batch so the game still owns all input.
void BindPause(){
    auto bind=[](const char* suffix,Part part,int variant=0){
        char name[96]{};
        std::snprintf(name,sizeof name,"SPR_NSWGAM_GAME_%s",suffix);
        const StringRange key{name,name+std::strlen(name)};
        const auto* rec=Native<const Byte* (*)(void*,const StringRange&)>(0x5BC8F0)(nullptr,key);
        if(rec) Bind(Read<unsigned>(rec,0),part,variant);
    };
    for(auto name:{"TOPMENU_BTN","TOPMENU_BTN_ON","TOPMENU_BTN_CURSOL","TOPMENU_BTN_ON_EFFECT"})
        bind(name,Part::Plate);
    bind("TOPMENU_BTN_OFF",Part::Locked);
    for(auto name:{"WIN_TOP_01","WIN_MIDDLE_01","WIN_BOTTOM_01"}) bind(name,Part::Window);
    for(int i=0;i<12;++i){
        char label[40]{};
        std::snprintf(label,sizeof label,"TOPMENU_TXT_%02d%s",1+i/2,i%2?"_ON":"");
        bind(label,Part::Label,i);
    }
}

struct PauseMenu {
    std::array<Byte*,64> commands{};
    size_t count=0;
    unsigned rows=0,selected=0;
    int z=0,plates=0;
    bool unsupported=false;
    std::array<Byte,5> opacity{};
    std::array<float,5> labelY{},lockedY{};
    int locks=0;
    static float CenterY(Byte* cmd,float halfHeight){
        const float y=Read<float>(cmd,0x94);
        return (y!=0?y:Read<float>(cmd,0x7c))+halfHeight*Read<float>(cmd,0x74);
    }
    void Add(Byte* cmd,Binding b){
        if(count==commands.size()){unsupported=true;return;}
        commands[count++]=cmd;
        if(b.part==Part::Plate) ++plates;
        if(b.part==Part::Locked){
            if(locks==5){unsupported=true;return;}
            lockedY[locks++]=CenterY(cmd,49);
            ++plates;
        }
        if(b.part!=Part::Label) return;
        const int row=b.variant/2;
        if(row>=5){unsupported=true;return;}
        rows|=1u<<row;
        labelY[row]=CenterY(cmd,25);
        if(b.variant%2) selected|=1u<<row;
        opacity[row]=std::max(opacity[row],Read<Byte>(cmd,11));
        z=std::max(z,Read<int>(cmd,0x1c));
    }
    bool Disabled(int row) const {
        for(int j=0;j<locks;++j)
            if(std::abs(lockedY[j]-labelY[row])<30.f) return true;
        return false;
    }
    bool Complete() const {
        if(locks){
            int matches=0;
            for(int i=0;i<5;++i) if(Disabled(i)) ++matches;
            if(matches!=locks) return false;
        }
        return !unsupported && rows==31 && plates>=5 && selected && !(selected&(selected-1))
            && z>=0 && z<32;
    }
    template<class Renderer> void Render(Renderer draw) const {
        if(!Complete() || !draw(*this)) return;
        for(size_t i=0;i<count;++i) Write(commands[i],11,Byte{0});
    }
};

bool PaintPause(const PauseMenu& menu){
    constexpr int labels[]{PauseResume,PauseRetry,-1,PauseOptions,PauseBack};
    composingHud=true;
    hudFailed=false;
    // 960x544 GAM_WIN composition at 2x. Keep the original 58-unit row pitch.
    auto center=[&](int id,float y,Byte alpha,float scale=2.f,bool glow=false){
        const Art& a=pieces[id];
        const float w=a.width*scale,h=a.height*scale;
        DrawTexture(a,{960-w/2,y-h/2,w,h},menu.z,false,false,alpha,glow);
    };
    center(PauseWindow,540,*std::max_element(menu.opacity.begin(),menu.opacity.end()));
    const float t=float(GetTickCount64()%1000)/1000.f;
    const float pulse=std::min(t*2,2-2*t);
    for(int i=0;i<5;++i){
        const float y=540.f+116.f*float(i-2);
        const Byte alpha=menu.Disabled(i)?Byte(menu.opacity[i]/2):menu.opacity[i];
        center(PauseIdle,y,alpha);
        if(menu.selected&(1u<<i)){
            center(PauseFocus,y,alpha);
            center(PauseFocus,y,Byte(alpha*.5f*pulse),2.f,true);
        }
        if(labels[i]>=0) center(labels[i],i?y-4:y,alpha);
        else FText("Timing Adjustment",960,y-4,510,52,menu.z,menu.Disabled(i)?0x888888u:white,1,false);
    }
    composingHud=false;
    static bool logged=false;
    if(!hudFailed && !logged){Log("F pause menu active (five actions).");logged=true;}
    return !hudFailed;
}
