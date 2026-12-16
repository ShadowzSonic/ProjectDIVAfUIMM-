// Keep one owned sprite-set reference per PV, including when the stock
// selector also has it loaded. Both editions live in the same set.
struct JacketWindow {
    struct Slot {
        int pv=-1;
        std::uint32_t set=UINT32_MAX;
        bool waiting=false;
    };
    static constexpr int radius=4;
    static constexpr ULONGLONG grace=250;
    std::array<Slot,2*radius+2> slots{};
    Art last{};
    int shown=-1,selected=-1;
    ULONGLONG changed=0;

    template<class Loader>
    void update(const List& list,ULONGLONG now,Loader& loader) {
        std::array<int,2*radius+2> wanted{};
        wanted.fill(-1);
        size_t n=0;
        auto add=[&](int pv){
            if (pv>=0 && std::find(wanted.begin(),wanted.end(),pv)==wanted.end()) wanted[n++]=pv;
        };
        auto track=[&](unsigned i){
            const auto* song=list.songs[i];
            const auto* db=song && !Read<Byte>(song,0x41) ? SongDb(song) : nullptr;
            return db ? Read<int>(db,0) : -1;
        };
        const int pv=list.count ? track(list.selected) : -1;
        if (pv!=selected) { selected=pv; changed=now; }
        add(pv);
        if (pv<0 || (pv!=shown && now-changed>=grace)) {last={};shown=-1;}
        add(shown);
        for(unsigned d=1; d<=radius && d<list.count; ++d) {
            add(track((list.selected+d)%list.count));
            add(track((list.selected+list.count-d)%list.count));
        }
        for(auto& slot:slots) {
            if(slot.pv<0 || std::find(wanted.begin(),wanted.end(),slot.pv)!=wanted.end()) continue;
            if(slot.set!=UINT32_MAX) loader.release(slot.set);
            slot={};
        }
        for(size_t i=0;i<n;++i) {
            Slot* found=nullptr;
            Slot* freeSlot=nullptr;
            for(auto& slot:slots) {
                if(slot.pv==wanted[i]) {found=&slot;break;}
                if(slot.pv<0) freeSlot=&slot;
            }
            if(!found && freeSlot) {
                found=freeSlot;
                found->pv=wanted[i];
                found->set=loader.request(found->pv);
                found->waiting=found->set!=UINT32_MAX;
            }
            if(found && found->waiting) found->waiting=loader.poll(found->set);
        }
    }

    Art display(int pv,Art current,ULONGLONG now) {
        if(pv<0 || pv!=selected) return current;
        if(current.width>0) {
            shown=pv;
            last=current;
            return current;
        }
        return now-changed<grace ? last : Art{};
    }
} jackets;

struct JacketLoader {
    std::uint32_t request(int pv) const {
        char name[48]{};
        const int length=std::snprintf(name,sizeof(name),"SPR_SEL_PV%03d",pv);
        if(length<=0 || static_cast<size_t>(length)>=sizeof(name)) return UINT32_MAX;
        return RequestSpriteSet({name,name+length});
    }
    bool poll(std::uint32_t set) const {return Native<bool (*)(std::uint32_t)>(0x5B4810)(set);}
    void release(std::uint32_t set) const {Native<void (*)(std::uint32_t)>(0x5B48B0)(set);}
};

void TrackJackets(const List& list) {
    JacketLoader loader;
    jackets.update(list,GetTickCount64(),loader);
}

Art VisibleJacket(int pv,bool extra) {
    auto art=ReadJacket(JacketId(pv,extra));
    if(!art.width && extra) art=ReadJacket(JacketId(pv,false));
    return jackets.display(pv,art,GetTickCount64());
}
