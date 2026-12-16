// Only prologues consisting of complete position-independent instructions.
template<class Fn, size_t N>
bool InstallCallback(Byte* entry,const Byte (&prologue)[N],Fn replacement,Fn& original) {
    static_assert(N>=14 && N+14<=32);
    if (std::memcmp(entry,prologue,sizeof prologue)) return false;
    std::array<Byte,14> jump{0xFF,0x25};
    auto* forward = static_cast<Byte*>(VirtualAlloc(nullptr,32,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if (!forward) return false;
    std::memcpy(forward,prologue,sizeof prologue);
    Write(jump.data(),6,entry+sizeof prologue);
    std::memcpy(forward+sizeof prologue,jump.data(),jump.size());
    DWORD old{}, ignored{};
    if (!VirtualProtect(forward,32,PAGE_EXECUTE_READ,&ignored) ||
        !VirtualProtect(entry,jump.size(),PAGE_EXECUTE_READWRITE,&old)) {
        VirtualFree(forward,0,MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(),forward,32);
    original = reinterpret_cast<Fn>(forward);
    Write(jump.data(),6,replacement);
    std::memcpy(entry,jump.data(),jump.size());
    FlushInstructionCache(GetCurrentProcess(),entry,jump.size());
    VirtualProtect(entry,jump.size(),old,&ignored);
    return true;
}

using BuildSprites = void (*)(void*,void*);
BuildSprites originalBuild{};
std::atomic_bool setupSubmitted{false};

// v1.04 rebuilds these non-owning lists from a frame pool. Leave the pool,
// the 3D scene, the background and all priorities used by F intact.
bool FilterSetup(Byte* manager) {
    if (!manager) return false;
    auto queue=[manager](int pass,int layer,int priority) {
        return manager+0x10+0x18*((pass*2+layer)*32+priority);
    };
    if (!Read<Byte*>(queue(2,0,23),0)) return false;
    for(int layer=0;layer<2;++layer)
        std::memset(queue(0,layer,0),0,23*0x18);
    return true;
}

namespace hud { void Compose(Byte* manager); }
void SetupBatch(void* context,void* target) {
    if (setupSubmitted.exchange(false)) {
        const bool filtered=FilterSetup(Read<Byte*>(game,0xCC2D240));
        static bool logged=false;
        if (!logged) {
            Log(filtered ? "Setup backdrop queued. Filtered stock foreground before batch build."
                         : "Setup backdrop missing from background pass. Skipped filter.");
            logged=true;
        }
    }
    hud::Compose(Read<Byte*>(game,0xCC2D240));
    originalBuild(context,target);
}

bool InstallScene(Byte* base) {
    constexpr Byte bytes[]{0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x18,0x48,0x89,0x74,0x24,0x20};
    return InstallCallback(base+0x5BAC20,bytes,&SetupBatch,originalBuild);
}

