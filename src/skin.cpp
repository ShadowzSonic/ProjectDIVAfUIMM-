#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib,"winmm.lib")

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace {

using Byte = std::uint8_t;
using Color = std::uint32_t;
struct Point { float x, y; };
struct Rect { float x, y, width, height; };
struct StringRange { const char* begin; const char* end; };
using Display = void (*)(Byte*);
using Control = bool (*)(Byte*);
using Destroy = bool (*)(Byte*);
using Preview = void (*)(Byte*, const char*, int, float, float, float, bool);

constexpr std::size_t displayRva = 0x6EE7B0;
constexpr std::size_t controlRva = 0x6EDC40;
constexpr std::size_t destroyRva = 0x6EE720;
constexpr std::size_t displaySlotRva = 0xCC8460;
constexpr std::size_t controlSlotRva = 0xCC8450;
constexpr std::size_t destroySlotRva = 0xCC8458;
constexpr std::size_t stateOffset = 0x6C;
constexpr std::size_t drawnOffset = 0x25920;
constexpr std::size_t rankingOffset = 0x2592B;
constexpr std::size_t previewOffset = 0x258D8;
constexpr std::size_t previewRequestRva = 0x6F7650;
constexpr std::size_t listOffset = 0x25930;
constexpr std::size_t vectorOffset = listOffset + 0xF0;
constexpr std::size_t cursorOffset = 0x1A50 + 0x163E0 + 0x10D8 + 4;
constexpr std::size_t difficultyOffset = 0x262C8;
constexpr std::size_t editionOffset = 0x262CC;
constexpr unsigned visibleRows = 8;
constexpr int fullHd = 14;
constexpr int backgroundPriority = 24;
constexpr int shapePriority = 26;
constexpr int textPriority = 31;
constexpr int additiveSpriteBlend = 2; // The native sprite mode selects SRC_ALPHA + ONE.
constexpr int idlePreview = 3;
constexpr int skinToggleVirtualKey = VK_F8; // F7 belongs to New Classics chart-style switching.
constexpr char menuThemePath[] = "rom/sound/bgm/dfs_ps3_song_select.ogg";

constexpr Color midnight = 0xFF112536;
constexpr Color ink = 0xFF172E41;
constexpr Color deep = 0xFF122936;
constexpr Color slate = 0xFF27485D;
constexpr Color rowEven = 0xFF1C364B;
constexpr Color rowOdd = 0xFF214055;
constexpr Color aqua = 0xFF00CCEB;
constexpr Color ice = 0xFFD9F6FC;
constexpr Color white = 0xFFF4FBFF;
constexpr Color soft = 0xFFAAD0E2;
constexpr Color separator = 0xFF4D7D91;

struct Difficulty { const char* name; Color accent; };
constexpr std::array difficulties{
    Difficulty{"EASY", 0xFFA8DD71}, Difficulty{"NORMAL", aqua}, Difficulty{"HARD", 0xFFD5A0FA},
    Difficulty{"EXTREME", 0xFFFF866E}, Difficulty{"EX EXTREME", 0xFFF4D481}
};

struct List {
    const Byte* const* songs;
    unsigned count;
    unsigned selected;
    unsigned difficulty;
    int edition;
};

struct Art {
    std::uint32_t id;
    float width;
    float height;
};

enum class FArt {
#define F_SPRITE(role, group, name) role,
#include "f_sprites.inc"
#undef F_SPRITE
    Circle,Cross,Square,Pad,SelectKey,GlyphFirst, Count = GlyphFirst + 7218
};

constexpr std::uint32_t fSetId = 0x5D170510;
constexpr unsigned fVisibleRows = 7;
std::array<Art, static_cast<std::size_t>(FArt::Count)> fSprites{};
bool checkedFSet = false;
bool heldFSet = false;
bool fSpritesReady = false;
bool loggedFReady = false;
bool loggedFUnavailable = false;

const Byte* game;
Display originalDisplay;
Control originalControl;
Destroy originalDestroy;
Preview originalPreview;
Byte* menuThemeOwner;
ULONGLONG lastThemeRequest;
bool loggedMenuTheme;
std::filesystem::path logPath;
std::filesystem::path confirmPath;

void Log(const char* message);
void ConfirmCue() {
    if (!PlaySoundW(confirmPath.c_str(),nullptr,SND_FILENAME|SND_ASYNC|SND_NODEFAULT))
        Log("Could not play the DIVA F confirmation sound.");
}
bool enabled = true;
bool shortcutHeld = false;
bool loggedDisplay = false;
bool loggedListWait = false;
template<class Function>
Function Native(std::size_t rva) {
    return reinterpret_cast<Function>(game + rva);
}

template<class Value>
Value Read(const Byte* address, std::size_t offset) {
    Value value{};
    std::memcpy(&value, address + offset, sizeof(value));
    return value;
}

template<class Value>
void Write(Byte* address, std::size_t offset, Value value) {
    std::memcpy(address + offset, &value, sizeof(value));
}

void Log(const char* message) {
    FILE* file = nullptr;
    if (_wfopen_s(&file, logPath.c_str(), L"ab") == 0) {
        std::fprintf(file, "%s\n", message);
        std::fclose(file);
    }
    OutputDebugStringA(message);
}

bool IsSongBrowser(const Byte* selector) {
    return Read<int>(selector, 0x68) == 6 && Read<int>(selector, stateOffset) == 6 &&
        Read<Byte>(selector, drawnOffset) != 0 && Read<Byte>(selector, rankingOffset) == 0 &&
        !Native<bool (*)()>(0x6D8D50)(); // Playlist mode owns a different selector workflow.
}

List ActiveList(const Byte* selector) {
    const auto* vector = Read<const Byte*>(selector, vectorOffset);
    if (!vector) return {};
    const auto first = Read<std::uintptr_t>(vector, 0);
    const auto last = Read<std::uintptr_t>(vector, sizeof(void*));
    if (!first || first >= last || (last - first) % sizeof(void*) != 0 || last - first > 65536 * sizeof(void*)) return {};

    const auto count = static_cast<unsigned>((last - first) / sizeof(void*));
    const int cursor = Read<int>(selector, cursorOffset);
    const int difficulty = Read<int>(selector, difficultyOffset);
    const int edition = Read<int>(selector, editionOffset);
    if (cursor < 0 || static_cast<unsigned>(cursor) >= count || difficulty < 0 ||
        static_cast<unsigned>(difficulty) >= difficulties.size() || edition < 0 || edition > 2) return {};
    return {reinterpret_cast<const Byte* const*>(first), count, static_cast<unsigned>(cursor),
            static_cast<unsigned>(difficulty), edition};
}

std::string_view GameString(const Byte* value) {
    const auto length = Read<std::size_t>(value, 0x10);
    const auto capacity = Read<std::size_t>(value, 0x18);
    if (length == 0 || length > capacity || length > 2048) return {};
    const char* bytes = capacity < 16 ? reinterpret_cast<const char*>(value) : Read<const char*>(value, 0);
    return bytes ? std::string_view(bytes, length) : std::string_view{};
}

const Byte* SongDb(const Byte* song) {
    const auto* row = song ? Read<const Byte*>(song, 0) : nullptr;
    return row ? Read<const Byte*>(row, 0) : nullptr;
}

std::string_view Title(const Byte* song, const Byte* db) {
    if (song && Read<Byte>(song, 0x41)) return "Random Song";
    if (song) {
        const auto title = GameString(song + 8);
        if (!title.empty()) return title;
    }
    if (db) {
        const auto title = GameString(db + 8);
        if (!title.empty()) return title;
    }
    return "Unknown song";
}

std::array<char, 192> FitTitle(std::string_view text, float maxWidth, float height) {
    std::array<char, 192> result{};
    float remaining = maxWidth / height - 1.8f;
    std::size_t i = 0;
    while (i < text.size() && i < result.size() - 7) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const unsigned count = lead < 0x80 ? 1u : lead < 0xE0 ? 2u : lead < 0xF0 ? 3u : 4u;
        const float width = count == 1 ? 0.64f : 1.02f;
        if (lead < 32 || remaining < width || text.size() - i < count) break;
        std::memcpy(result.data() + i, text.data() + i, count);
        remaining -= width;
        i += count;
    }
    if (i < text.size()) std::memcpy(result.data() + i, "...", 3);
    return result;
}

int layerFloor=0,layerCeiling=31;
thread_local bool composingHud=false;
thread_local bool hudFailed=false;
void StartSprite(Byte* args, int priority) {
    Native<void (*)(void*)>(0x5B78D0)(args);
    if(composingHud) Write(args,0x14,0);
    Write(args, 0x18, 0);             // 2D menu layer
    Write(args, 0x1C, std::clamp(priority,layerFloor,layerCeiling));
    Write(args, 0x20, fullHd);
    Write(args, 0x24, fullHd);
}

void Fill(Rect rect, Color color, int priority = shapePriority) {
    alignas(16) std::array<Byte, 0x160> args{};
    StartSprite(args.data(), priority);
    Write(args.data(), 0x00, 3);          // SPR_KIND_RECT
    Write(args.data(), 0x08, color);
    Write(args.data(), 0x0C, 0x08000000u);
    Write(args.data(), 0x34, rect.x);
    Write(args.data(), 0x38, rect.y);
    Write(args.data(), 0x12C, 1u);
    Write(args.data(), 0x130, rect.width);
    Write(args.data(), 0x134, rect.height);
    Native<void (*)(void*)>(0x5B49C0)(args.data());
}

Color ToRgba(Color color) {
    return (color & 0xFF00FF00u) | ((color & 0x00FF0000u) >> 16) | ((color & 0xFFu) << 16);
}

void Line(Point from, Point to, Color color, int priority = backgroundPriority + 1) {
    Native<void (*)(const Point*, const Point*, int, int, Color, int)>(0x5B49E0)(
        &from, &to, fullHd, priority, ToRgba(color), 0);
}

void Label(float x, float y, const char* value, float height, Color color = white, bool alignRight = false) {
    alignas(16) std::array<Byte, 0x48> font{};
    alignas(16) std::array<Byte, 0x80> args{};
    Native<void (*)(void*, int, bool)>(0x2C4E10)(font.data(), 18, true);
    Native<void (*)(void*, float, float)>(0x2C5240)(font.data(), height, height);
    Native<void (*)(void*)>(0x2C53D0)(args.data());
    Native<void (*)(void*, const void*)>(0x2C5450)(args.data(), font.data());
    Native<void (*)(void*, int)>(0x2C5650)(args.data(), fullHd);
    Write(args.data(), 0x04, ToRgba(color));
    Write(args.data(), 0x20, textPriority);
    Write(args.data(), 0x24, 0);
    Write(args.data(), 0x30, x);
    Write(args.data(), 0x34, y);
    Write(args.data(), 0x38, x);
    Write(args.data(), 0x3C, y);
    Native<void (*)(void*, unsigned, const char*)>(0x2C57B0)(args.data(), alignRight ? 0x10002u : 0x10001u, value);
}

std::uint32_t JacketId(int pv, bool extra) {
    if (pv < 0) return UINT32_MAX;
    char name[64]{};
    const int length = std::snprintf(name, sizeof(name), "SPR_SEL_PV%03d_SONG_JK%03d%s", pv, pv, extra ? "_EX" : "");
    if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(name)) return UINT32_MAX;
    const StringRange range{name, name + length};
    const auto* entry = Native<const Byte* (*)(void*, const StringRange&)>(0x5BC8F0)(nullptr, range);
    return entry ? Read<std::uint32_t>(entry, 0) : UINT32_MAX;
}

Art ReadJacket(std::uint32_t id) {
    if (id == UINT32_MAX) return {};

    // Follow the native sprite submit path to retrieve the dimensions from the live sprite set.
    const auto* record = Native<const Byte* (*)(void*, std::uint32_t)>(0x5BC870)(nullptr, id);
    if (!record) return {};
    const auto packed = Read<std::uint32_t>(record, 0x18);
    if (packed == UINT32_MAX) return {};
    const auto* set = Native<const Byte* (*)(void*, std::uint32_t)>(0x5B8EC0)(nullptr, (packed >> 16) & 0xFFFu);
    if (!set || Read<Byte>(set, 0x38) == 0) return {};
    std::array<float, 4> bounds{};
    Native<void (*)(const Byte*, float*, std::uint32_t)>(0x5B7370)(set, bounds.data(), packed);
    if (!(bounds[2] >= 1 && bounds[3] >= 1 && bounds[2] <= 8192 && bounds[3] <= 8192)) return {};
    return {id, bounds[2], bounds[3]};
}

std::uint32_t RequestSpriteSet(const StringRange& name, std::uint32_t expectedId = UINT32_MAX) {
    const auto* entry = Native<const Byte* (*)(void*, const StringRange&)>(0x5BC770)(nullptr, name);
    if (!entry || Read<std::int32_t>(entry, 0x28) < 0) return UINT32_MAX;
    const auto id = Read<std::uint32_t>(entry, 0);
    if (id == UINT32_MAX || (expectedId != UINT32_MAX && id != expectedId)) return UINT32_MAX;
    constexpr char empty[] = "";
    const StringRange defaultPath{empty, empty};
    Native<void (*)(std::uint32_t, const StringRange*)>(0x5B4770)(id, &defaultPath);
    return id;
}

#include "jackets.inc"
bool LoadFArt() {
    if (fSpritesReady) return true;
    if (!checkedFSet) {
        checkedFSet = true;
        constexpr char name[] = "SPR_DFS_F_PORT";
        heldFSet = RequestSpriteSet({name, name + sizeof(name) - 1}, fSetId) == fSetId;
        if (!heldFSet && !loggedFUnavailable) {
            Log("The original PS3 sprite set is absent. Using the built-in fallback skin.");
            loggedFUnavailable = true;
        }
    }
    if (!heldFSet || Native<bool (*)(std::uint32_t)>(0x5B4810)(fSetId)) return false;
    for (std::size_t i = 0; i < fSprites.size(); ++i) {
        fSprites[i] = ReadJacket(fSetId + 1 + static_cast<std::uint32_t>(i));
        if (fSprites[i].width <= 0) {
            Native<void (*)(std::uint32_t)>(0x5B48B0)(fSetId);
            heldFSet = false;
            if (!loggedFUnavailable) {
                Log("The original PS3 atlas could not be read. Using the built-in fallback skin.");
                loggedFUnavailable = true;
            }
            return false;
        }
    }
    fSpritesReady = true;
    if (!loggedFReady) {
        Log("Original Project DIVA f Song Select textures loaded and drew the Arcade song list.");
        loggedFReady = true;
    }
    return true;
}

void ReleaseFArt() {
    if (heldFSet) Native<void (*)(std::uint32_t)>(0x5B48B0)(fSetId);
    heldFSet = false;
    checkedFSet = false;
    fSpritesReady = false;
}

float JacketScale(const Art& art, Rect frame) {
    return std::min(frame.width / art.width, frame.height / art.height);
}

float detailShift=0;
#include "scene.inc"

void DrawTexture(const Art& art, Rect frame, int priority, bool keepAspect, bool flipY = false,
                 Byte opacity = 255, bool additive = false, float rotation = 0, bool behindModel = false,
                 Color tint = 0xFFFFFFu) {
    alignas(16) std::array<Byte, 0x160> args{};
    StartSprite(args.data(), priority);
    Write(args.data(), 0x04, art.id);
    if (behindModel) Write(args.data(),0x14,2);
    Write(args.data(), 0x08, tint | (static_cast<Color>(opacity) << 24));
    Write(args.data(), 0x0C, 0x00400000u); // Center anchor.
    if (additive) Write(args.data(), 0x10, additiveSpriteBlend);
    Write(args.data(), 0x34, frame.x + frame.width / 2);
    Write(args.data(), 0x38, frame.y + detailShift + frame.height / 2);
    const float scaleX = keepAspect ? JacketScale(art, frame) : frame.width / art.width;
    const float scaleY = keepAspect ? scaleX : frame.height / art.height;
    Write(args.data(), 0x40, scaleX);
    Write(args.data(), 0x44, flipY ? -scaleY : scaleY);
    Write(args.data(), 0x54, rotation);
    if (auto* command = Native<Byte* (*)(void*)>(0x5B49C0)(args.data())) {
        // Sprite submission fills in its source atlas resolution. Draw this frame in FHD units.
        Write(command, 0x24, fullHd);
        if (behindModel) setupSubmitted=true;
    } else if(composingHud) hudFailed=true;
}

void DrawJacket(const Art& art, Rect frame) {
    DrawTexture(art, frame, shapePriority + 1, true);
}

const Byte* ChartRecord(const Byte* profile, int pv, int databaseDifficulty, int edition) {
    if (!profile || pv < 0 || databaseDifficulty < 0 || databaseDifficulty >= 5 || edition >= 2) return nullptr;
    const auto* song = Native<const Byte* (*)(const Byte*, int)>(0x1D5D50)(profile, pv);
    return song ? Native<const Byte* (*)(const Byte*, int, int, int)>(0x1D9DF0)(
        song, 0, databaseDifficulty, edition) : nullptr;
}

int BestScore(const Byte* profile, int pv, int databaseDifficulty, int edition) {
    const auto* record = ChartRecord(profile, pv, databaseDifficulty, edition);
    return record ? std::max(0, Read<int>(record, 0x108)) : 0;
}

unsigned FirstVisible(const List& list, unsigned rows = visibleRows) {
    const unsigned lastStart = list.count > rows ? list.count - rows : 0;
    const unsigned preferred = list.selected > 3 ? list.selected - 3 : 0;
    return std::min(preferred, lastStart);
}

void Backdrop() {
    Fill({0, 0, 1920, 1001}, 0xFF5BB5CE, backgroundPriority);
    Fill({0, 0, 1082, 1001}, 0xFF357F9B, backgroundPriority);
    Fill({1082, 0, 838, 1001}, 0xFF83C5D8, backgroundPriority);
    for (int i = 0; i < 26; ++i) {
        const float x = -604.0f + static_cast<float>(i) * 103.0f;
        Line({x, 0}, {x + 600, 1000}, i % 5 == 0 ? 0xAAE3F9FF : 0x44D9F6FC);
    }
    for (int i = 0; i < 12; ++i) {
        const float x = static_cast<float>(i) * 195.0f;
        Line({x, 0}, {x - 465, 1000}, i % 4 == 0 ? 0x88EAFBFF : 0x3370B8D1);
    }
    Line({53, 980}, {410, 386}, 0xAAE7FAFF);
    Line({1886, 75}, {1517, 714}, 0xAAF7FAFF);
}

void DrawList(const List& list) {
    Fill({49, 123, 1114, 828}, midnight);
    Fill({49, 123, 1114, 3}, 0xFF7BCEE7);
    for (std::size_t i = 0; i < difficulties.size(); ++i) {
        const float x = 70.0f + static_cast<float>(i) * 212.0f;
        const auto& tab = difficulties[i];
        const bool active = i == list.difficulty;
        Fill({x, 144, 201, 51}, active ? tab.accent : slate);
        Fill({x, 191, 201, 4}, tab.accent);
        Label(x + 14, 153, tab.name, 26, active ? ink : white);
    }
    const auto first = FirstVisible(list);
    for (unsigned i = 0; i < visibleRows && first + i < list.count; ++i) {
        const unsigned index = first + i;
        const float y = 221.0f + static_cast<float>(i) * 85.0f;
        const bool selected = index == list.selected;
        const auto* song = list.songs[index];
        const auto title = FitTitle(Title(song, SongDb(song)), 925, 34);
        Fill({71, y, 1048, 73}, selected ? 0xFF00748A : (i % 2 == 0 ? rowEven : rowOdd));
        Fill({71, y + 72, 1048, 1}, selected ? white : separator);
        Fill({71, y, selected ? 10.0f : 3.0f, 73}, selected ? aqua : separator);
        if (selected) {
            for (int j = 0; j < 5; ++j) {
                const float x = 1007.0f + static_cast<float>(j) * 15.0f;
                Line({x, y + 3}, {x - 42, y + 69}, 0x8846D7E9, shapePriority + 1);
            }
            Fill({71, y, 1048, 2}, aqua, shapePriority + 1);
            Fill({1099, y + 16, 20, 41}, aqua, shapePriority + 1);
        }
        Label(97, y + 15, title.data(), 34);
    }

    constexpr float trackHeight = 668;
    Fill({1133, 222, 8, trackHeight}, slate);
    const float thumbSize = list.count <= visibleRows ? trackHeight :
        std::max(31.0f, trackHeight * visibleRows / static_cast<float>(list.count));
    const float scroll = list.count > visibleRows ? static_cast<float>(first) / static_cast<float>(list.count - visibleRows) : 0;
    Fill({1133, 222 + (trackHeight - thumbSize) * scroll, 8, thumbSize}, aqua);
    char count[36]{};
    std::snprintf(count, sizeof(count), "%u / %u", list.selected + 1, list.count);
    Label(1116, 907, count, 23, soft, true);
}

void DrawDetails(const List& list, const Byte* profile) {
    Fill({1190, 123, 680, 828}, ice);
    Fill({1190, 123, 680, 49}, ink);
    Fill({1190, 123, 680, 3}, difficulties[list.difficulty].accent, shapePriority + 1);
    Label(1216, 130, "SELECTED SONG", 26);

    constexpr Rect frame{1296, 198, 468, 468};
    Fill({frame.x - 9, frame.y - 9, frame.width + 18, frame.height + 18}, ink);
    Fill(frame, deep, shapePriority + 1);
    const auto* song = list.songs[list.selected];
    const bool random = song && Read<Byte>(song, 0x41) != 0;
    const auto* db = random ? nullptr : SongDb(song);
    const int pv = db ? Read<int>(db, 0) : -1;
    const auto art = VisibleJacket(pv,list.edition==1);
    if (art.width > 0) {
        DrawJacket(art, frame);
    } else {
        for (int i = 0; i < 18; ++i) {
            const float y = frame.y + 15.0f + i * 24.0f;
            const float diagonal = std::min(95.0f, frame.y + frame.height - y - 2);
            Line({frame.x + 12, y}, {frame.x + 12 + diagonal, y + diagonal}, 0xFF234A60, shapePriority + 2);
            Line({frame.x + frame.width - 12 - diagonal, y}, {frame.x + frame.width - 12, y + diagonal},
                 0xFF234A60, shapePriority + 2);
        }
        if(random) Label(frame.x + 109, frame.y + 210, "Random Song", 29, soft);
    }
    if (!loggedDisplay) {
        Log("Arcade skin drew its first song list. Album art is read from the game's SONG_JK sprites.");
        loggedDisplay = true;
    }

    const auto title = FitTitle(Title(song, db), 625, 40);
    Label(1216, 702, title.data(), 40, ink);
    Fill({1216, 767, 626, 1}, separator);
    Label(1216, 789, "BPM", 24, ink);
    Label(1405, 789, "CHART", 24, ink);
    Label(1606, 789, "BEST SCORE", 24, ink);
    Fill({1374, 793, 1, 104}, separator);
    Fill({1580, 793, 1, 104}, separator);

    char value[32]{};
    const int bpm = db ? Read<int>(db, 0x4C) : 0;
    if (bpm > 0 && bpm < 2000) std::snprintf(value, sizeof(value), "%d", bpm);
    else std::snprintf(value, sizeof(value), "--");
    Label(1216, 829, value, 39, ink);

    const int dbDifficulty = Native<int (*)(void*, unsigned)>(0x40CA50)(nullptr, list.difficulty);
    const auto* chart = db && dbDifficulty >= 0 && dbDifficulty < 5 && list.edition < 2
        ? Native<const Byte* (*)(const Byte*, int, int)>(0x4BCA70)(db, dbDifficulty, list.edition) : nullptr;
    const int level = chart ? Read<int>(chart, 0x40) : 0;
    if (level > 0 && level <= 20) std::snprintf(value, sizeof(value), "%d.%d", level / 2, (level % 2) * 5);
    else std::snprintf(value, sizeof(value), "--");
    Label(1405, 829, value, 39, ink);

    const int score = chart ? BestScore(profile, pv, dbDifficulty, list.edition) : 0;
    if (score > 0) std::snprintf(value, sizeof(value), "%d", score);
    else std::snprintf(value, sizeof(value), "--");
    Label(1606, 829, value, 34, ink);
    Fill({1216, 921, 626, 3}, difficulties[list.difficulty].accent, shapePriority + 1);
}

void DrawSkin(const List& list) {
    Backdrop();
    Fill({0, 0, 1920, 95}, midnight);
    Fill({49, 21, 7, 54}, aqua, shapePriority + 1);
    Label(79, 13, "Arcade", 51);
    Label(305, 31, "Song Select", 30, soft);
    Fill({0, 92, 1920, 3}, aqua, shapePriority + 1);
    const auto* profile = Native<const Byte* (*)()>(0x1D6510)();
    const int vp = profile ? Native<int (*)(const Byte*)>(0x1D5FD0)(profile) : 0;
    char vpLabel[35]{};
    std::snprintf(vpLabel, sizeof(vpLabel), "%d VP", std::max(0, vp));
    Label(1870, 26, vpLabel, 36, white, true);
    DrawList(list);
    DrawDetails(list, profile);
    Label(53, 963, "F8  Switch skin", 22, deep);
}

constexpr float fScaleY = 1080.0f / 544.0f;
constexpr Color fTextDark = 0xFF18262B;

const Art& OriginalArt(FArt sprite) {
    return fSprites[static_cast<std::size_t>(sprite)];
}

Rect FRect(Rect rect) {
    return {rect.x * 2, rect.y * fScaleY, rect.width * 2, rect.height * fScaleY};
}

void FSprite(FArt sprite, Rect rect, int priority, bool flipY = false) {
    DrawTexture(OriginalArt(sprite), FRect(rect), priority, false, flipY);
}

void FCentered(FArt sprite, float x, float y, float scale, int priority) {
    const auto& art = OriginalArt(sprite);
    const float width = art.width * scale;
    const float height = art.height * scale;
    FSprite(sprite, {x - width / 2, y - height / 2, width, height}, priority);
}

void FLabel(float x, float y, const char* value, float height, Color color = white, bool alignRight = false) {
    Label(x * 2, y * fScaleY, value, height * fScaleY, color, alignRight);
}

int BestRank(const Byte* record) {
    if (!record) return 0;
    return std::clamp(Native<int (*)(const Byte*)>(0x1D9A10)(record), 0, 5);
}

constexpr std::array fRanks{FArt::NoResult, FArt::Cheap, FArt::Standard, FArt::Great, FArt::Excellent, FArt::Perfect};
constexpr std::array fBadges{FArt::StandardBadge, FArt::GreatBadge, FArt::ExcellentBadge, FArt::PerfectBadge};

struct RankDraw {
    FArt sprite;
    float x, y, width, height, rotation;
    Byte opacity;
    bool additive;
};

struct RankFrame { unsigned first, count; };
struct RankClip {
    std::span<const RankDraw> draws;
    std::span<const RankFrame> frames;
};

#include "../build/FGradeFrames.h"

constexpr std::array gradeLoops{greatLoop, excellentLoop, perfectLoop};
constexpr Rect fDetailsFrame{586, 320, 344, 162};
constexpr Rect rankEffectBounds{
    fDetailsFrame.x + 4, fDetailsFrame.y + 4, fDetailsFrame.width - 8, fDetailsFrame.height - 8
};
constexpr Point gradeCenter{758, 367};

struct RankAnimation {
    int pv = -1;
    int difficulty = -1;
    int edition = -1;
    int rank = 0;
    ULONGLONG changedAt = 0;
} rankAnimation;

float RankSpriteScale(const RankDraw& draw) {
    const auto frame = FRect(rankEffectBounds);
    const float x = (gradeCenter.x + draw.x) * 2;
    const float y = (gradeCenter.y + draw.y) * fScaleY;
    const float availableX = std::min(x - frame.x, frame.x + frame.width - x);
    const float availableY = std::min(y - frame.y, frame.y + frame.height - y);
    if (availableX <= 0 || availableY <= 0) return 0;

    // Fit the rotated texture itself, including its outer glow, inside the details frame.
    const float c = std::abs(std::cos(draw.rotation));
    const float s = std::abs(std::sin(draw.rotation));
    const float radiusX = draw.width;
    const float radiusY = std::abs(draw.height) * fScaleY / 2;
    return std::min({1.0f, availableX / (radiusX * c + radiusY * s),
                     availableY / (radiusX * s + radiusY * c)});
}

void DrawRankFrame(const RankClip& clip, std::size_t frame) {
    const auto slice = clip.frames[frame];
    for (const auto& draw : clip.draws.subspan(slice.first, slice.count)) {
        const float scale = RankSpriteScale(draw);
        if (scale <= 0) continue;
        const float width = draw.width * scale;
        const float height = std::abs(draw.height) * scale;
        const Rect box{gradeCenter.x + draw.x - width / 2, gradeCenter.y + draw.y - height / 2, width, height};
        DrawTexture(OriginalArt(draw.sprite), FRect(box), shapePriority + 2, false, draw.height < 0,
                    draw.opacity, draw.additive, draw.rotation);
    }
}

void DrawFGrade(int pv, int difficulty, int edition, int rank, ULONGLONG now) {
    if (pv != rankAnimation.pv || difficulty != rankAnimation.difficulty ||
        edition != rankAnimation.edition || rank != rankAnimation.rank) {
        rankAnimation = {pv, difficulty, edition, rank, now};
    }
    if (rank < 3) {
        FCentered(fRanks[rank], gradeCenter.x, gradeCenter.y, 1, shapePriority + 2);
        return;
    }
    const auto& loop = gradeLoops[static_cast<std::size_t>(rank - 3)];
    const auto elapsed = now - rankAnimation.changedAt;
    DrawRankFrame(loop, (elapsed * 60 / 1000) % loop.frames.size());
}

#include "titles.inc"
void DrawFTabs(unsigned difficulty) {
    constexpr std::array on{FArt::EasyOn, FArt::NormalOn, FArt::HardOn, FArt::ExtremeOn};
    constexpr std::array off{FArt::EasyOff, FArt::NormalOff, FArt::HardOff, FArt::ExtremeOff};
    constexpr std::array labels{FArt::EasyText, FArt::NormalText, FArt::HardText, FArt::ExtremeText};
    for (unsigned tab = 0; tab < on.size(); ++tab) {
        const float x = 124.f + 208.f * static_cast<float>(tab);
        const bool selected = tab == std::min(difficulty, 3u);
        if (selected) {
            // The striped lip fits over the 8px rail at y=214.
            DrawTexture(OriginalArt(on[tab]),{x-104,115,208,107},shapePriority+1,false);
        } else {
            DrawTexture(OriginalArt(FArt::TabBase),{x-104,134,208,80},shapePriority,false);
            DrawTexture(OriginalArt(off[tab]),{x-96,142,192,56},shapePriority+1,false);
        }
        if (tab == 3 && difficulty == 4) {
            FText("EX EXTREME",x,155,174,27,28,white,1);
        } else {
            FCentered(labels[tab],x/2,(selected ? 154.f : 170.f)/fScaleY,.75f,shapePriority+2);
        }
    }
    FSprite(FArt::SortBase, {438, 65, 134, 44}, shapePriority);
    FCentered(FArt::SortIcon, 460, 85, 0.76f, shapePriority + 1);
    FCentered(FArt::SortText, 512, 85, 0.75f, shapePriority + 1);
}

void DrawFList(const List& list, const Byte* profile, int dbDifficulty) {
    DrawTexture(OriginalArt(FArt::ListFrameTop),{20,214,1040,24},shapePriority,false);
    DrawTexture(OriginalArt(FArt::ListFrameSide),{20,238,1040,490*fScaleY-238},shapePriority,false);
    FSprite(FArt::ListFrameBottom, {10, 490, 520, 12}, shapePriority);

    const unsigned first = FirstVisible(list, fVisibleRows);
    for (unsigned row = 0; row < fVisibleRows && first + row < list.count; ++row) {
        const unsigned index = first + row;
        const float y = 142.0f + 54.0f * static_cast<float>(row);
        const auto* song = list.songs[index];
        const auto* db = SongDb(song);
        const bool selected = index == list.selected;
        const float rowWidth = selected ? 518.0f : 502.5f;
        const float rowHeight=selected ? 66.f : 48.f;
        FSprite(selected ? FArt::RowSelected : FArt::Row,
                {270 - rowWidth / 2, y - rowHeight/2, rowWidth, rowHeight}, shapePriority + 1);
        FCentered(FArt::SongIcon, 48, y, 0.85f, shapePriority + 2);
        FText(Title(song,db),150,y*fScaleY,770,47,29);
        if (db && !Read<Byte>(song, 0x41)) {
            const int rank = BestRank(ChartRecord(profile, Read<int>(db, 0), dbDifficulty, list.edition));
            if (rank >= 2) FCentered(fBadges[rank - 2], 492, y, 1, shapePriority + 2);
        }
    }

    FSprite(FArt::ScrollbarTop, {530, 109, 18, 12}, shapePriority + 1);
    FSprite(FArt::ScrollbarTrack, {530, 121, 18, 366}, shapePriority + 1);
    FSprite(FArt::ScrollbarTop, {530, 487, 18, 12}, shapePriority + 1, true);
    constexpr float trackHeight = 364;
    const float thumb = list.count <= fVisibleRows ? trackHeight :
        std::max(15.0f, trackHeight * fVisibleRows / static_cast<float>(list.count));
    const float scroll = list.count > fVisibleRows ?
        static_cast<float>(first) / static_cast<float>(list.count - fVisibleRows) : 0;
    FSprite(FArt::ScrollbarThumb, {537, 122 + scroll * (trackHeight - thumb), 6, thumb}, shapePriority + 2);
}

void DrawFDetails(const List& list, const Byte* profile, int dbDifficulty, bool compact=false) {
    // The album slot is square in the output viewport even when the source F canvas is 960 x 544.
    const float jacketSize = compact ? 354.f : 480.f;
    const Rect frame{758 * 2 - jacketSize / 2, 77 * fScaleY, jacketSize, jacketSize};
    const auto* song = list.songs[list.selected];
    const bool random = song && Read<Byte>(song, 0x41) != 0;
    const auto* db = random ? nullptr : SongDb(song);
    const int pv = db ? Read<int>(db, 0) : -1;
    const auto jacket = VisibleJacket(pv,list.edition==1);
    Fill(frame, 0xFF203F4A);
    if (jacket.width > 0) {
        DrawJacket(jacket, frame);
    } else {
        if(random) Label(frame.x + 95, frame.y + 212, "Random Song", 29);
    }

    constexpr std::array panels{FArt::EasyPanel, FArt::NormalPanel, FArt::HardPanel, FArt::ExtremePanel};
    detailShift=compact?-122.f:0.f;
    FSprite(panels[std::min(list.difficulty, 3u)], fDetailsFrame, shapePriority);
    FSprite(FArt::DetailsPanel, {587, 321, 342, 160}, shapePriority + 1);
    FCentered(FArt::BpmText, 627, 332, 0.75f, shapePriority + 2);
    char value[32]{};
    const int bpm = db ? Read<int>(db, 0x4C) : 0;
    if (bpm > 0 && bpm < 2000) std::snprintf(value, sizeof(value), "%d", bpm);
    else std::snprintf(value, sizeof(value), "---");
    FText(value,1428,660,110,34,29,fTextDark,2,false);

    const auto* record = ChartRecord(profile, pv, dbDifficulty, list.edition);
    const int rank = BestRank(record);
    DrawFGrade(pv, dbDifficulty, list.edition, rank, GetTickCount64());
    const auto* chart = db && dbDifficulty >= 0 && dbDifficulty < 5 && list.edition < 2
        ? Native<const Byte* (*)(const Byte*, int, int)>(0x4BCA70)(db, dbDifficulty, list.edition) : nullptr;
    const int level = chart ? std::clamp(Read<int>(chart, 0x40), 0, 20) : 0;
    for (int star = 0; star < 10; ++star) {
        const int units = level - star * 2;
        const auto sprite = units >= 2 ? FArt::Star : units == 1 ? FArt::HalfStar : FArt::EmptyStar;
        FCentered(sprite, 650 + static_cast<float>(star) * 24, 397, 1, shapePriority + 2);
    }

    FCentered(FArt::HighScoreText, 688, 434, 0.75f, shapePriority + 2);
    const int score = record ? std::max(0, Read<int>(record, 0x108)) : 0;
    std::snprintf(value, sizeof(value), "%d", score);
    FText(value,1760,862,263,43,29,fTextDark,2,false);
    detailShift=0;
}

void DrawHeader(const char* prompt) {
    DrawTexture(OriginalArt(FArt::Header),{0,0,1920,92},shapePriority,false);
    DrawTexture(OriginalArt(FArt::HeaderIcon),{0,0,134,92},shapePriority+2,false);
    DrawTexture(OriginalArt(FArt::HeaderTitle),{152,17,393,54},shapePriority+2,false);
    FText(prompt,600,34,950,50);
    const auto* profile = Native<const Byte* (*)()>(0x1D6510)();
    const int vp = profile ? Native<int (*)(const Byte*)>(0x1D5FD0)(profile) : 0;
    char wallet[32]{};
    std::snprintf(wallet, sizeof(wallet), "%d VP", std::max(0, vp));
    FText(wallet,1900,34,340,50,29,white,2);
}

void Footer(const char* hints) {
    Fill({0, 995, 1920, 85}, 0xFF151418, 30);
    Fill({0, 995, 1920, 3}, 0xFF60ECF4, 30);
    FLabel(940, 512, hints, 17, white, true);
}

void DrawOriginalSkin(const List& list) {
    FSprite(FArt::Backdrop, {0, 0, 960, 514}, backgroundPriority);
    DrawHeader("Select a song.");
    const auto* profile = Native<const Byte* (*)()>(0x1D6510)();

    const int dbDifficulty = Native<int (*)(void*, unsigned)>(0x40CA50)(nullptr, list.difficulty);
    DrawFTabs(list.difficulty);
    DrawFList(list, profile, dbDifficulty);
    DrawFDetails(list, profile, dbDifficulty);
}

#include "modules.inc"

bool ThemeTrackQueued() {
    const auto* music = Native<const Byte* (*)(int)>(0x5AEDA0)(0);
    return music && GameString(music) == menuThemePath && Native<bool (*)(const Byte*)>(0x5AF150)(music);
}

void StopMenuTheme(Byte* selector) {
    if (menuThemeOwner != selector) return;
    menuThemeOwner = nullptr;
    if (ThemeTrackQueued()) Native<void (*)(int)>(0x5AB1C0)(0);
}

bool ThemeScreen(const Byte* selector) {
    // On Back the next state is already 6 while the previous state is
    // still 8. Keep ownership across that frame without relaxing input checks.
    const bool returning = menuThemeOwner==selector && Read<int>(selector,stateOffset)==6 &&
        Read<int>(selector,0x68)==8 && !Read<Byte>(selector,rankingOffset);
    return enabled && (returning || IsSongBrowser(selector) ||
        (InSettings(selector) && picker.cycle.step!=Step::Setup));
}

void UpdateMenuTheme(Byte* selector) {
    if (!originalPreview) return;
    if (!ThemeScreen(selector)) {
        StopMenuTheme(selector);
        return;
    }
    const auto now = GetTickCount64();
    if (menuThemeOwner == selector && (ThemeTrackQueued() || now - lastThemeRequest < 1000)) return;
    if (menuThemeOwner && menuThemeOwner != selector) StopMenuTheme(menuThemeOwner);
    auto* preview = selector + previewOffset;
    if (Read<int>(preview, 0) != idlePreview) {
        Native<void (*)(Byte*, bool)>(0x6F79E0)(preview, true);
    }
    lastThemeRequest = now;
    if (Native<bool (*)(int, const char*, bool)>(0x5AB150)(0, menuThemePath, false)) {
        menuThemeOwner = selector;
        if (!loggedMenuTheme) {
            Log("The PS3 Song Select BGM was queued through the native music player.");
            loggedMenuTheme = true;
        }
    } else {
        menuThemeOwner = nullptr;
    }
}

void PreviewRequest(Byte* preview, const char* path, int pv, float start, float duration,
                    float fade, bool immediate) {
    // Suppress only requests directed at the active skin's own preview player.
    if (menuThemeOwner && preview == menuThemeOwner + previewOffset && ThemeScreen(menuThemeOwner)) return;
    originalPreview(preview, path, pv, start, duration, fade, immediate);
}

bool Foreground() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

bool UpdateInput() {
    if (!Foreground()) {
        shortcutHeld = false;
        return false;
    }
    const bool shortcut = (GetAsyncKeyState(skinToggleVirtualKey) & 0x8000) != 0;
    if (shortcut && !shortcutHeld) {
        enabled = !enabled;
        ClosePicker();
        pendingCast = {};
    }
    shortcutHeld = shortcut;

    const auto* input = Native<const void* (*)(int)>(0x2AC970)(0);
    return input && enabled && Native<bool (*)(const void*, int)>(0x2AAF80)(input, 0x91);
}

bool Ctrl(Byte* selector) {
    if ((IsSongBrowser(selector) || InSettings(selector)) && UpdateInput()) return false;
    const bool setup=enabled && InSettings(selector) && Read<int>(selector,stateOffset)==8 &&
        !Read<Byte>(selector,settings+0x31) && !Read<Byte>(selector,settings+0x30);
    if (!UpdatePerformer(setup && picker.cycle.step==Step::Setup)) return false;
    if (enabled && InSettings(selector) && PickerInput(selector)) {
        UpdateMenuTheme(selector);
        TrackJackets(ActiveList(selector));
        return false;
    }
    UpdateMenuTheme(selector);
    const bool fromList=enabled && Read<int>(selector,stateOffset)==6;
    const bool result = originalControl(selector);
    if (fromList && InSettings(selector)) ConfirmCue();
    if (enabled && InSettings(selector) && Read<int>(selector,stateOffset)==8) {
        if (picker.rows.empty()) OpenPicker(selector);
    } else if (!picker.rows.empty()) ClosePicker();
    if (IsSongBrowser(selector)) pendingCast = {};
    UpdateMenuTheme(selector);
    TrackJackets(enabled && (IsSongBrowser(selector) || InSettings(selector) || ThemeScreen(selector)) ? ActiveList(selector) : List{});
    return result;
}

bool Dest(Byte* selector) {
    setupSubmitted=false;
    if (!UpdatePerformer(false)) return false;
    ClosePicker();
    StopMenuTheme(selector);
    TrackJackets({});
    ReleaseFArt();
    rankAnimation = {};
    return originalDestroy(selector);
}

void Disp(Byte* selector) {
    setupSubmitted=false;
    const int state=Read<int>(selector,stateOffset);
    const bool covered=enabled && state>=3 && state<=10 && state!=9 &&
        Read<Byte>(selector,drawnOffset) && !Read<Byte>(selector,rankingOffset) && !Native<bool (*)()>(0x6D8D50)();
    if (!covered) {
        originalDisplay(selector);
        rankAnimation = {};
        return;
    }
    // Preserve chained display callbacks while suppressing the native selector's draw pass.
    const auto drawn=Read<Byte>(selector,drawnOffset);
    Write(selector,drawnOffset,Byte{0});
    originalDisplay(selector);
    Write(selector,drawnOffset,drawn);
    const bool art=LoadFArt();
    if (art && (state==7 || state==8)) {
        if(picker.cycle.step==Step::Setup) {DrawSetup(selector);FFooter(false);}
        else DrawChoice(selector);
        return;
    }
    Fill({0,0,1920,1080},midnight,23);
    if (state==10 || state<6) return;
    if (state==7 || state==8) {
        rankAnimation={};
        if (!picker.rows.empty()) Label(50,160,picker.rows[picker.cursor].name.data(),38);
        Footer("Left / Right   Options       Up   Outfit       Enter   Confirm       Esc   Back");
        return;
    }
    const auto list = ActiveList(selector);
    if (list.count) {
        if (art) DrawOriginalSkin(list);
        else DrawSkin(list);
    } else if (!loggedListWait) {
        Log("Arcade browser reached. Waiting for a valid song list before drawing the skin.");
        loggedListWait = true;
    }
    if(art) FFooter(true);
    else Footer("F7   Style       T   Sort       R   Customize       Enter   Select       Esc   Back");
}

bool IsSupported(const Byte* base) {
    if (!base) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 4096) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
        nt->FileHeader.TimeDateStamp == 0x635B31AB && nt->OptionalHeader.SizeOfImage == 0x23E73000;
}

template<class Function>
bool IsExecutable(Function function) {
    MEMORY_BASIC_INFORMATION memory{};
    if (!function || !VirtualQuery(reinterpret_cast<const void*>(function), &memory, sizeof(memory)) ||
        memory.State != MEM_COMMIT || (memory.Protect & PAGE_GUARD) != 0) return false;
    constexpr DWORD executable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (memory.Protect & executable) != 0;
}

#include "gameplay.inc"

bool InstallPreviewHook(Byte* base) {
    auto* entry = base + previewRequestRva;
    constexpr std::array<Byte, 14> expected{
        0x48, 0x85, 0xD2, 0x0F, 0x84, 0x0F, 0x02, 0x00, 0x00, 0x48, 0x89, 0x5C, 0x24, 0x18
    };
    if (std::memcmp(entry, expected.data(), expected.size()) != 0) return false;

    constexpr std::array<Byte, 14> indirectJump{0xFF, 0x25, 0, 0, 0, 0};
    // Relocate the displaced null-path branch as a local early return.
    constexpr std::array<Byte, 11> gatewayCode{
        0x48, 0x85, 0xD2, 0x75, 0x01, 0xC3, 0x48, 0x89, 0x5C, 0x24, 0x18
    };
    auto* gateway = static_cast<Byte*>(VirtualAlloc(nullptr, gatewayCode.size() + indirectJump.size(),
                                                    MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!gateway) return false;
    std::memcpy(gateway, gatewayCode.data(), gatewayCode.size());
    std::memcpy(gateway + gatewayCode.size(), indirectJump.data(), indirectJump.size());
    Write(gateway, gatewayCode.size() + 6, entry + expected.size());
    DWORD saved = 0;
    if (!VirtualProtect(gateway, gatewayCode.size() + indirectJump.size(), PAGE_EXECUTE_READ, &saved) ||
        !VirtualProtect(entry, expected.size(), PAGE_EXECUTE_READWRITE, &saved)) {
        VirtualFree(gateway, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), gateway, gatewayCode.size() + indirectJump.size());
    originalPreview = reinterpret_cast<Preview>(gateway);
    auto patch = indirectJump;
    Write(patch.data(), 6, &PreviewRequest);
    std::memcpy(entry, patch.data(), patch.size());
    FlushInstructionCache(GetCurrentProcess(), entry, patch.size());
    DWORD ignored = 0;
    VirtualProtect(entry, patch.size(), saved, &ignored);
    return true;
}

bool Install(Byte* base) {
    if (!IsSupported(base)) {
        Log("DIVA f Song Select v1.5.6 is inactive. The Steam executable does not match v1.04.");
        return false;
    }
    constexpr char tableMarker[] = "p_startsetting_selector_01";
    if (std::memcmp(base + 0xCC8470, tableMarker, sizeof(tableMarker)) != 0) {
        Log("DIVA f Song Select v1.5.6 is inactive. The Mega Mix selector table could not be identified.");
        return false;
    }

    auto* ctrlSlot = base + controlSlotRva;
    auto* dispSlot = base + displaySlotRva;
    auto* destSlot = base + destroySlotRva;
    const auto priorCtrl = Read<Control>(ctrlSlot, 0);
    const auto priorDisp = Read<Display>(dispSlot, 0);
    const auto priorDest = Read<Destroy>(destSlot, 0);
    if (priorCtrl == &Ctrl || priorDisp == &Disp || priorDest == &Dest) return false;
    if (!IsExecutable(priorCtrl) || !IsExecutable(priorDisp) || !IsExecutable(priorDest)) {
        Log("DIVA f Song Select v1.5.6 is inactive. A selector callback is unavailable.");
        return false;
    }

    DWORD saved = 0;
    if (!VirtualProtect(ctrlSlot, displaySlotRva - controlSlotRva + sizeof(Display), PAGE_READWRITE, &saved)) {
        Log("DIVA f Song Select v1.5.6 is inactive. The selector table could not be opened for patching.");
        return false;
    }
    game = base;
    // Keep whichever callbacks the game and earlier mods installed. An entry-point detour,
    // such as Eden Project's OldMan controller, stays in the call path through this address.
    originalControl = priorCtrl;
    originalDisplay = priorDisp;
    originalDestroy = priorDest;
    Write(ctrlSlot, 0, &Ctrl);
    Write(dispSlot, 0, &Disp);
    Write(destSlot, 0, &Dest);
    DWORD ignored = 0;
    VirtualProtect(ctrlSlot, displaySlotRva - controlSlotRva + sizeof(Display), saved, &ignored);
    return true;
}

} // namespace

extern "C" __declspec(dllexport) void PostInit() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&PostInit), &self)) return;
    wchar_t path[32768]{};
    const auto length = GetModuleFileNameW(self, path, static_cast<DWORD>(std::size(path)));
    if (length == 0 || length >= std::size(path)) return;
    const auto root = std::filesystem::path(path).parent_path();
    logPath = root / L"DivaFSongSelect.log";
    confirmPath = root / L"rom/sound/sys_kettei.wav";
    auto* base = reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
    if (Install(base)) {
        Log(hud::InstallHud(base) ? "Console HUD installed for New Classics." :
            "Console HUD skipped: New Classics or compatible gameplay callbacks unavailable.");
        if (!InstallScene(base)) Log("Setup filter unavailable. Using foreground backdrop.");
        if (!InstallCast(base)) Log("Module override unavailable. Current outfits will be used.");
        Log("DIVA f Song Select v1.5.6 installed. F7 is reserved for New Classics; F8 switches the skin.");
        std::error_code error;
        if (!std::filesystem::is_regular_file(root / menuThemePath, error)) {
            Log("The PS3 menu music file is missing. Stock song previews are enabled.");
        } else if (!InstallPreviewHook(base)) {
            Log("The song preview hook is unavailable. Stock song previews are enabled.");
        }
    }
}
