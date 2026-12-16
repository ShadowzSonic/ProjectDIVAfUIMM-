#include "../src/skin.cpp"
#include <cassert>
#include "check-jackets.inc"
#include "check-hud.inc"
int main() { TestHud(); TestJackets();
    std::vector<Byte> selector(rankingOffset+1);
    menuThemeOwner=selector.data();
    Write(menuThemeOwner,0x68,8);
    Write(menuThemeOwner,stateOffset,6);
    assert(ThemeScreen(menuThemeOwner));
    enabled=false;
    assert(!ThemeScreen(menuThemeOwner));
    enabled=true;
    menuThemeOwner=nullptr;
    assert(!ThemeScreen(selector.data()));
    std::array<Byte,0x700> camera{};
    FramePerformer(camera.data());
    assert(Read<float>(camera.data(),0x690)>3.6f && Read<float>(camera.data(),0x690)<4.75f);
    assert(Read<float>(camera.data(),0x68C)<1.15f);
    assert(!std::memcmp(camera.data()+0x688,camera.data()+0x6A0,24));
    assert(Read<float>(camera.data(),0x688)<0 && Read<float>(camera.data(),0x694)==Read<float>(camera.data(),0x688));
    puts("PASS: Back retains theme, toggle releases it, portrait camera current and target match");
    std::array<Byte,0x1820> manager;
    manager.fill(0x45);
    auto* m=manager.data();
    assert(!FilterSetup(nullptr));
    Write(m,0x10+24*(128+23),static_cast<Byte*>(nullptr));
    auto copy=manager;
    assert(!FilterSetup(m) && manager==copy);
    Write(m,0x10+24*(128+23),m);
    copy=manager;
    assert(FilterSetup(m));
    for(size_t i=0;i<manager.size();i++){
        auto q=(i-16)/24;
        assert(manager[i]==((q<64 && q%32<23)?0:copy[i]));
    }
    puts("PASS: setup-only filter, foreground priorities, backdrop and pool bounds");
}


