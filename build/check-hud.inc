std::array<Byte,0x160> submitted{};
bool rejectHud=false;
Byte* MockSubmit(void*, Byte* args) {
    if(rejectHud && Read<unsigned>(args,4)>hud::setId) return nullptr;
    std::memcpy(submitted.data(),args,submitted.size());
    return submitted.data();
}
void TestHud(){
    hud::Meter meter{};
    meter.thresholds={70,85,95};
    int marks=0;
    hud::GradeDividers(meter,[&](float pos){
        assert(std::abs(pos*100-meter.thresholds.at(marks++))<.001f);
    });
    assert(marks==3);
    for(auto [rate,expected]:{std::pair{69.99f,hud::RANK_BAR_C},{70.f,hud::RANK_BAR_S},
        {85.f,hud::RANK_BAR_G},{95.f,hud::RANK_BAR_E},{101.f,hud::RANK_BAR_E}}){
        meter.rate=rate;
        assert(hud::BarColor(meter)==expected);
    }
    assert(!hud::IsPerfect(0,0,0,0) && !hud::IsPerfect(0,100,90,9));
    assert(hud::IsPerfect(5,100,90,9) && !hud::IsPerfect(4,100,90,10));
    meter.rate=96;
    meter.perfect=hud::IsPerfect(0,100,90,10);
    assert(hud::BarColor(meter)==hud::RANK_BAR_P);
    puts("PASS: grade dividers, boundary colors, Perfect independent of percentage");
    assert(hud::Applies(true,1,0));
    for(int mode:{0,2,-1}) assert(!hud::Applies(true,mode,0));
    for(int type:{3,6}) assert(!hud::Applies(true,1,type));
    assert(!hud::Applies(false,1,0));
    static_assert(hud::FRM_TOP01==58);
    for(auto name:hud::names)
        if(name) assert(!std::strstr(name,"BUTTON_") && !std::strstr(name,"TGT_") && !std::strstr(name,"TARGET_"));
    hud::submit=MockSubmit;
    std::array<Byte,0x160> args;
    args.fill(0x5a);
    for(unsigned i=0;i<hud::FRM_TOP01;++i) hud::pairs[i]={500+i,hud::setId+1+i};
    hud::count=hud::FRM_TOP01;
    for(unsigned i=0;i<hud::count;++i){
        Write(args.data(),4,i+500);
        const auto saved=args;
        hud::active=false;
        hud::SubmitHud(nullptr,args.data());
        assert(submitted==saved);
        hud::active=true;
        hud::SubmitHud(nullptr,args.data());
        assert(Read<unsigned>(submitted.data(),4)==hud::setId+1+i);
        Write(submitted.data(),4,i+500);
        assert(args==saved && submitted==saved);
    }
    const auto initialHits=hud::hits.load();
    for(unsigned slot=hud::VALU_COOL01;slot<=hud::VALU_FINE03;++slot){
        const bool small=slot==hud::VALU_COOL02 || slot==hud::VALU_FINE02;
        const bool cool=slot<hud::VALU_FINE01;
        const float w=small?(cool?138.f:132.f):(cool?204.f:194.f),h=small?(cool?36.f:38.f):54.f;
        for(bool combo:{false,true}) for(bool peak:{false,true}){
            if(small && combo) continue;
            auto cell=std::array<Byte,0x160>{};
            float x=small?(peak?1.23f:1.05f):combo?(peak?.62f:.55f):.70f;
            float y=small?(peak?1.17f:1.02f):(peak?.78f:.68f);
            Write(cell.data(),4,500u+slot);
            Write(cell.data(),0x60,x);
            Write(cell.data(),0x74,y);
            Write(cell.data(),0x90,600.f-x*w/2);
            Write(cell.data(),0x94,350.f-y*h/2);
            auto saved=cell;
            hud::SubmitHud(nullptr,cell.data());
            float s=Read<float>(submitted.data(),0x60);
            assert(s==Read<float>(submitted.data(),0x74) && cell==saved);
            assert(std::abs(Read<float>(submitted.data(),0x90)+s*w/2-600)<.001f);
            assert(std::abs(Read<float>(submitted.data(),0x94)+s*h/2-350)<.001f);
            assert(peak ? s*h>48 : std::abs(s*h-48)<.001f);
            if(combo) assert(s*h*92/32<144);
        }
    }
    assert(hud::hits==initialHits+24);
    hud::hits=initialHits;
    puts("PASS: COOL and GOOD size, anchors, combo spacing and pop");
    assert(hud::RingLevel(0)==-1 && hud::RingLevel(127)==7 && hud::RingLevel(255)==15);
    hud::LifeAnimation anim;
    for(int i=0;i<256;++i){
        anim.Update(i,false,100+i);
        assert(anim.level>=-1 && anim.level<=15);
        assert((anim.level==15)==(i==255));
    }
    anim.Update(255,false,605);
    assert(anim.Frame()==15 && anim.gained);
    anim.Update(255,true,606);
    anim.Update(255,true,2500);
    anim.Update(255,false,2600);
    assert(anim.Frame()==15);
    anim.Update(32,false,2700);
    assert(!anim.gained && anim.level==1 && anim.flashLevel==15);
    for(int i=0;i<=1600;i+=5){
        anim.Update(32,false,2700+i);
        bool warning=false;
        hud::LifeLayers(anim,[&](int slot,float,float,float scale,float alpha,bool,float){
            assert(slot>=0 && slot<int(hud::pieces.size()) && scale>0 && alpha>=0 && alpha<=1);
            if(slot==hud::GAUGE_ICON_EXC) warning=true;
            if(i>1340) assert(slot==hud::Ring1 || slot==hud::GAUGE_ICON_EXC);
        });
        assert(warning);
    }
    puts("PASS: sixteen life states, max pulse, pause/resume, damage and warning");
    std::array<Byte,0x1820> queues{};
    std::array<Byte,0x1610> chunk{};
    Write(queues.data(),16,chunk.data());
    Write(chunk.data(),0,5);
    auto cmd=[&](int i){return chunk.data()+16+0x160*i;};
    auto visible=[&](int i){return Read<Byte>(cmd(i),11)==255;};
    using P=hud::Part;
    for(int focus=0;focus<5;++focus){
        hud::PauseMenu menu;
        for(int row=0;row<5;++row){
            Byte* plate=cmd(2*row);
            Byte* label=cmd(2*row+1);
            for(auto* c:{plate,label}){
                Write(c,11,Byte{255});
                Write(c,0x74,1.f);
                Write(c,0x1c,23);
            }
            Write(plate,0x94,205.f+146.f*float(row));
            Write(label,0x94,225.f+146.f*float(row));
            menu.Add(plate,{0,row==1 && focus!=1?P::Locked:P::Plate});
            assert(!menu.Complete());
            menu.Add(label,{0,P::Label,2*row+int(row==focus)});
        }
        assert(menu.Complete() && menu.selected==(1u<<focus) && menu.z==23);
        assert(menu.Disabled(1)==(focus!=1));
        menu.Render([](const auto&){return false;});
        for(int i=0;i<10;++i) assert(visible(i));
        auto alternate=menu;
        alternate.Add(cmd(10),{0,P::Label,10});
        assert(!alternate.Complete());
        menu.Render([](const auto&){return true;});
        for(int i=0;i<10;++i) assert(!visible(i));
    }
    puts("PASS: pause focus, locked retry, partial menus, alternate layouts and fallback");
    const P parts[]={P::Top,P::Bottom,P::Life,P::Bar};
    for(unsigned i=0;i<5;++i){
        Write(cmd(i),4,100+i);
        Write(cmd(i),11,Byte{255});
        if(i<4) hud::bindings[i]={100+i,parts[i]};
    }
    hud::bindingCount=4;
    hud::framesEnabled=hud::loggedFrame=true;
    int calls=0;
    bool accept=false;
    meter.paused=true;
    auto run=[&]{hud::ReplaceFrames(queues.data(),meter,[&](const hud::Meter& data,bool top,bool bottom){
        assert(data.paused);
        calls+=int(top)+2*int(bottom);
        return accept;
    });};
    fSpritesReady=false;
    run(); assert(!calls && visible(0) && visible(1));
    fSpritesReady=true;
    run(); assert(calls==3 && visible(0) && visible(1));
    accept=true;
    Write(cmd(1),4,999u);
    run(); assert(calls==4 && !visible(0) && visible(1) && !visible(2) && visible(3));
    run(); assert(calls==4);
    Write(cmd(1),4,101u);
    run(); assert(calls==6 && !visible(1) && !visible(3) && visible(4));
    hud::ResetFrame();
    fSpritesReady=false;
    puts("PASS: life levels, missing assets, failed draw, separate frame anchors, untouched notes");
    rejectHud=true;
    hud::SubmitHud(nullptr,args.data());
    assert(args==submitted);
    rejectHud=false;
    Write(args.data(),4,499u);
    hud::SubmitHud(nullptr,args.data());
    assert(args==submitted && hud::hits==hud::count);
    hud::active=false;
    puts("PASS: Console only, 58 substitutions, native targets, unmodified draw arguments, missing-art fallback");
    static Point printed{};
    static bool centered{};
    hud::originalLine=[](float x,float y,int res,int priority,const char* text,bool center,unsigned color,const Rect* clip){
        assert(text && color==42 && !clip && (priority==16 || priority==17));
        assert(res==(x==hud::trackStart?fullHd:9));
        printed={x,y};centered=center;
    };
    auto line=[](int p,const char* s){hud::PrintHudLine(10,990,9,p,s,false,42,nullptr);};
    hud::framesEnabled=fSpritesReady=true;
    line(17,"off");assert(!centered && printed.y==990);
    hud::active=true;
    line(16,"title");assert(!centered && printed.x==10);
    playTitle[0]='T';
    printed.x=-1;
    line(16,"title");assert(hud::UseFTitle() && printed.x==-1);
    hud::framesEnabled=false;
    line(16,"title");assert(!hud::UseFTitle() && printed.x==10);
    hud::framesEnabled=true;
    playTitle={};
    line(17,"lyrics");assert(!centered && printed.x==251 && printed.y==938);
    line(17,"one\ntwo");assert(!centered && printed.x==251 && printed.y==884);
    hud::PrintHudLine(960,876,fullHd,17,"centered input",true,42,nullptr);
    assert(!centered && printed.x>246 && printed.y+40<hud::lowerFrameY+44);
    static_assert(hud::trackSpan+2*hud::trackEndInset==908*1.5f);
    hud::framesEnabled=false;
    line(17,"fallback");assert(!centered && printed.y==990);
    hud::active=fSpritesReady=false;
    puts("PASS: left-aligned lyrics, two lines, title, inactive skin and fallback");
}

