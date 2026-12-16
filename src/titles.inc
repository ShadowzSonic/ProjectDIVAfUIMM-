// BLUS31319 FMH3 maps Unicode to the proportional DIVA_24_26 cells.
constexpr unsigned short codes[]{
#include "../build/FGlyphs.inc"
};
static_assert(std::size(codes)==7218);
struct Spacing { int left,width; };
constexpr Spacing latin[]{
#include "../build/FSpacing.inc"
};
static_assert(std::size(latin)==95);
void FText(std::string_view text,float x,float cy,float width,float height,int z=29,
           Color color=white,int align=0,bool shadow=true) {
    if(text.empty() || !fSpritesReady) return;
    wchar_t chars[256]{};
    int n=MultiByteToWideChar(CP_UTF8,0,text.data(),int(std::min<size_t>(255,text.size())),chars,256);
    const Art* glyphs[256]{};
    Spacing metrics[256]{};
    float total=0;
    for(int i=0;i<n;++i){
        if(chars[i]>=0xDC00 && chars[i]<=0xDFFF) continue;
        auto* it=std::lower_bound(std::begin(codes),std::end(codes),chars[i]);
        if(it==std::end(codes) || *it!=chars[i]) it=std::end(codes)-1;
        glyphs[i]=&OriginalArt(FArt(int(FArt::GlyphFirst)+int(it-codes)));
        metrics[i]=it-codes<95 ? latin[it-codes] : Spacing{1,23};
        total+=metrics[i].width+2;
    }
    if(total<=0) return;
    const float sy=height/24, sx=std::min(sy*1.06f,width/total);
    x-=align==1?total*sx/2:align==2?total*sx:0;
    for(int i=0;i<n;++i) if(auto* a=glyphs[i]) {
        if(chars[i]!=32){
            Rect r{std::round(x-metrics[i].left*sx),std::round(cy-12*sy),26*sx,26*sy};
            if(shadow) DrawTexture(*a,{r.x+2,r.y+3,r.width,r.height},z,false,false,180,false,0,false,0);
            DrawTexture(*a,r,z,false,false,255,false,0,false,color&0xFFFFFF);
        }
        x+=(metrics[i].width+2)*sx;
    }
}
void SongLettering(std::string_view title,int pv,float x,float cy,float width,float height) {
    if ((pv>=600 && pv<=632) || (pv>=637 && pv<=642)) {
        auto role=FArt(int(FArt::S_PV_TIT_600)+2*(pv-600-(pv>=637?4:0)));
        const auto& art=OriginalArt(role);
        const float scale=std::min(width/art.width,height/art.height);
        DrawTexture(art,{x,cy-scale*art.height/2,art.width*scale,art.height*scale},29,false);
    } else FText(title,x,cy,width,height*.84f,29,0xFF414348,0,false);
}
void FFooter(bool browser){
    Fill({0,1020,1920,60},0xFF101013,30);
    auto hint=[](FArt icon,float x,const char* label){
        DrawTexture(OriginalArt(icon),{x,1026,46,50},31,false);
        FText(label,x+51,1052,305,39,31);
    };
    if(browser){
        hint(FArt::Square,44,": Sort");
        hint(FArt::Cross,267,": OK");
        hint(FArt::Circle,446,": Back");
        DrawTexture(OriginalArt(FArt::SelectKey),{865,1027,86,47},31,false);
        FText(": Help",956,1052,150,39,31);
        hint(FArt::Pad,1170,": Move Cursor");
    }else{
        hint(FArt::Pad,1200,": Move Cursor");
        hint(FArt::Cross,1552,": OK");
        hint(FArt::Circle,1734,": Back");
    }
}
