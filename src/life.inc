// The disc's gauge00..gauge15 contain one through sixteen segments.
// Use the last clip only at maximum life, and no segments on failure.
int RingLevel(int life){return life==255?15:life>0?std::min(14,(life-1)/16):-1;}
struct LifeAnimation {
    int level=-1,flashLevel=-1;
    bool gained=false,paused=false;
    ULONGLONG last=0,elapsed=0;
    void Update(int life,bool pause,ULONGLONG now){
        if(last && !pause && !paused) elapsed+=now-last;
        last=now;
        paused=pause;
        const int next=RingLevel(life);
        if(next==level) return;
        gained=next>level;
        flashLevel=level<0?-1:std::max(next,level);
        level=next;
        elapsed=0;
    }
    float Frame() const {return static_cast<float>(elapsed)*.06f;}
};
LifeAnimation gauge;

// PS3 MAIN composition at 60 fps, centered at (74,653) in 720p.
// Keep the sector flash separate from the longer additive icon ripple.
template<class Draw>
void LifeLayers(const LifeAnimation& state,Draw draw){
    const int n=state.level;
    const float t=state.Frame();
    if(n>=0) draw(Ring0+n,0,0,1,1,false,0);
    if(n==15){
        draw(GAUGE_MAIN02,1,0,1,.7f,false,0);
        draw(GAUGE_MAIN02,1,0,1,.5f-std::abs(std::fmod(t,80.f)-40.f)/80.f,true,0);
    }
    draw(n<3?GAUGE_ICON_EXC:GAUGE_ICON_NOTE,0,0,1,1,false,0);
    if(state.flashLevel<0 || t>=79) return;
    const bool up=state.gained;
    if(t<30){
        if(up) draw(GAUGE_UP00,1,0,1,1-t/30,false,0);
        const float a=(state.flashLevel-8)*.3926990817f;
        const float dx=8.f*4/3,dy=-32.f*4/3;
        const int slot=up?GAUGE_UP02:GAUGE_DOWN02;
        const float x=dx*std::cos(a)-dy*std::sin(a),y=dx*std::sin(a)+dy*std::cos(a);
        draw(slot,x,y,1,1-t/30,false,a);
        if(t<8){
            draw(slot,x,y,1,1-t/8,false,a);
            draw(slot,x+4*std::cos(a)-1.33333f*std::sin(a),y+4*std::sin(a)+1.33333f*std::cos(a),1,1-t/8,true,a);
        }
    }
    const float attack=std::min(t/15,1.f);
    draw(up?GAUGE_EFF_UP_FRM:GAUGE_EFF_DOWN_FRM,0,0,1,.5f*std::min(attack,(79-t)/32),true,0);
    for(float age:{t,t-32}){
        if(age<0 || age>=47) continue;
        const float alpha=std::min(age/15,(47-age)/32)*(up?.8f:.5f);
        draw(up?GAUGE_EFF_UP:GAUGE_EFF_DOWN,0,0,1+(up?.2f:-.2f)*age/47,alpha,true,0);
    }
    draw(up?GAUGE_ICON_UP:GAUGE_ICON_DOWN,0,0,1,std::min(attack,(79-t)/64),true,0);
}
void PaintLife(float centerY){
    LifeLayers(gauge,[&](int slot,float x,float y,float scale,float opacity,bool additive,float angle){
        if(opacity<=0) return;
        const auto& art=pieces[slot];
        const float w=art.width*1.5f*scale,h=art.height*1.5f*scale;
        DrawTexture(art,{111+x*1.5f-w/2,centerY+y*1.5f-h/2,w,h},14,false,false,
                    static_cast<Byte>(std::round(opacity*255)),additive,angle);
    });
}
