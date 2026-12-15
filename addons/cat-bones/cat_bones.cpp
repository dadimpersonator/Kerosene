// Cat Bones: a Kerosene addon that lists every bone of a ped's skeleton, for the cat ears and tail research
// (research/animals/CAT_EARS.md). The same dump as Kerosene's lab command "bones", as an addon you drop in beside
// Kerosene.asi: spawn a cat (or any ped), and every bone goes to a text file with its parent, its place in the ped's own
// frame and the names the game resolves from a few thousand guesses.
//
// Game build 1.0.2.1 only (PE timestamp and image size checked, and the first bytes of every game routine it calls).
// It only reads game memory; every read and every game call is guarded (__try / __except, guards.cpp), so a bad pointer
// gives an error line, not a crash. The routines are the ones Kerosene's Body Shape and Wardrobe use:
//   0x0526E340  CPed* from a 16-byte entity reference (metaped.cpp)
//   ped vtable +0xA8  the ped's skeleton object; +0 pose buffer, +0x18 skeleton data, +0x1D0 rig bones, +0x1D4 all
//               bones, +0x1D8 posed slots (bodyshape.cpp openSkel)
//   0x000746E0  bone index from joaat(name); 0x04FB4F10 / 0x05129280 a bone's world position / rotation
//
// Build: build.bat (Visual Studio) or build.sh (Linux: clang + MinGW-w64). Output: CatBones.asi.
#include "kerosene_addon.h"

#include <windows.h>

#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "natives.h"  // ViceHook SDK
#include "guards.h"   // every read of game memory and every game call, under __try / __except

namespace {
const KeroseneApiV1* g_api = nullptr;

// ---- the game --------------------------------------------------------------------------------------
constexpr uint32_t kGameBuild = 1794606036u, kImageSize = 0x0B06D000u;
constexpr uint32_t kResolve = 0x0526E340, kBoneIndex = 0x000746E0, kWorldPos = 0x04FB4F10, kWorldRot = 0x05129280;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[16]; };
const Sig kSigs[] = {
    {kResolve, 6, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8}},
    {kBoneIndex, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}},
    {kWorldPos, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF}},
    {kWorldRot, 16, {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x8C, 0x24, 0x80, 0x00}},
};
uintptr_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 usable, -1 not
std::string g_why;

bool peek(uintptr_t a, void* out, size_t n) { return cb_peek(a, out, n) != 0; }
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && peek(a, &v, sizeof(T)); }
bool readable(uintptr_t a, size_t n) {
    if (a < 0x10000 || !n) return false;
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(a), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    return a + n <= reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
}
bool inImage(uintptr_t a) { return a >= g_base && a < g_base + kImageSize; }

bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !rd(g_base + 0x3C, pe) || pe < 0x40 || pe > 0x1000 || !rd(g_base + pe + 8, stamp) || !rd(g_base + pe + 0x18 + 0x38, size)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != kGameBuild || size != kImageSize) {
        g_why = "needs game build 1.0.2.1";
        return false;
    }
    for (const Sig& s : kSigs) {
        uint8_t now[16] = {};
        if (!peek(g_base + s.rva, now, s.n) || memcmp(now, s.b, s.n) != 0) {
            char b[96];
            snprintf(b, sizeof b, "the game's routine at %08X isn't what 1.0.2.1 has", s.rva);
            g_why = b;
            return false;
        }
    }
    g_state = 1;
    return true;
}

uintptr_t guardedResolve(const Entity& e) {
    alignas(16) uint64_t ref[2] = {e.a, e.b};
    return cb_call1(g_base + kResolve, uintptr_t(ref));
}
uintptr_t guardedGetter(uintptr_t fn, uintptr_t ctx) { return cb_call1(fn, ctx); }
int guardedBoneIndex(uintptr_t skel, uint32_t id) { return cb_boneIndex(g_base + kBoneIndex, skel, id); }
bool guardedVec(uint32_t rva, uintptr_t skel, int bone, V4* v) { return cb_vec(g_base + rva, skel, bone, v) != 0; }

// ---- the skeleton ------------------------------------------------------------------------------------
struct Skel {
    uintptr_t obj = 0, buf = 0;
    int n = 0;
    uint32_t count = 0, n0 = 0;
    uintptr_t slotTab() const { return buf + size_t(2 * n + 1) * 48; }
};
bool openSkel(uintptr_t ped, Skel& s) {
    s = {};
    uintptr_t vt = 0, fn = 0;
    if (!ped || !rd(ped, vt) || !inImage(vt) || !rd(vt + 0xA8, fn) || !inImage(fn)) return false;
    const uintptr_t obj = guardedGetter(fn, ped);
    int32_t n = 0;
    uint32_t p = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 0x14, p) || !rd(obj + 0x1D0, s.n0) || !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n)) return false;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || p == 0 || p > 48 || s.n0 > s.count) return false;
    s.n = n;
    if (!readable(s.buf, size_t(2 * n + 1) * 48 + size_t(s.count) * 4)) return false;
    s.obj = obj;
    return true;
}
int slotOf(const Skel& s, int bone) {
    int16_t slot = -1;
    if (bone < 0 || bone >= int(s.count) || !rd(s.slotTab() + size_t(bone) * 2, slot) || slot < 0 || slot >= s.n) return -1;
    return slot;
}
int parentOf(const Skel& s, int bone) {
    int16_t parent = -1;
    if (bone < 0) return -1;
    if (bone < int(s.n0)) {
        uintptr_t sd = 0, par0 = 0;
        if (rd(s.obj + 0x18, sd) && sd > 0x10000 && rd(sd + 0x40, par0) && par0 > 0x10000) rd(par0 + size_t(bone) * 2, parent);
    } else {
        uintptr_t par1 = 0;
        if (rd(s.obj + 0x198, par1) && par1 > 0x10000) rd(par1 + size_t(bone - s.n0) * 2, parent);
    }
    return parent;
}
bool worldPos(uintptr_t skel, int bone, float* o) {
    V4 v;
    if (bone < 0 || !guardedVec(kWorldPos, skel, bone, &v) || !std::isfinite(v.x + v.y + v.z)) return false;
    o[0] = v.x, o[1] = v.y, o[2] = v.z;
    return true;
}
bool worldRot(uintptr_t skel, int bone, float* q) {
    V4 v;
    if (bone < 0 || !guardedVec(kWorldRot, skel, bone, &v) || !std::isfinite(v.x + v.y + v.z + v.w)) return false;
    q[0] = v.x, q[1] = v.y, q[2] = v.z, q[3] = v.w;
    return true;
}
void qrot(const float* q, const float* v, float* o) {
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    o[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    o[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    o[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

// ---- hashes ------------------------------------------------------------------------------------------
std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}
uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        h += uint8_t(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
inline uint64_t rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
inline uint64_t fmix64(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ULL;
    k ^= k >> 33;
    return k;
}
// The game's 64-bit model key: MurmurHash3_x64_128 (seed 0) of the lower-case name, low half (Kerosene's util::modelKey).
uint64_t modelKey(const std::string& name) {
    const std::string s = lower(name);
    const uint8_t* data = reinterpret_cast<const uint8_t*>(s.data());
    const size_t len = s.size(), nblocks = len / 16;
    uint64_t h1 = 0, h2 = 0;
    const uint64_t c1 = 0x87c37b91114253d5ULL, c2 = 0x4cf5ad432745937fULL;
    for (size_t i = 0; i < nblocks; ++i) {
        uint64_t k1, k2;
        memcpy(&k1, data + i * 16, 8);
        memcpy(&k2, data + i * 16 + 8, 8);
        k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
        h1 = rotl64(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52dce729;
        k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2;
        h2 = rotl64(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495ab5;
    }
    const uint8_t* tail = data + nblocks * 16;
    uint64_t k1 = 0, k2 = 0;
    const size_t rem = len & 15;
    for (size_t i = rem; i > 8; --i) k2 ^= uint64_t(tail[i - 1]) << ((i - 9) * 8);
    if (rem > 8) { k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2; }
    for (size_t i = rem < 8 ? rem : 8; i > 0; --i) k1 ^= uint64_t(tail[i - 1]) << ((i - 1) * 8);
    if (rem) { k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1; }
    h1 ^= len;
    h2 ^= len;
    h1 += h2;
    h2 += h1;
    h1 = fmix64(h1);
    h2 = fmix64(h2);
    h1 += h2;
    return h1;
}

// ---- natives with the full 64-bit model key (the SDK's wrappers take a 32-bit Hash) ------------------
constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull, kRequestModel = 0x9DB903CF05D701C5ull,
                   kHasModelLoaded = 0x622A2E49ED7C4747ull, kModelNoLongerNeeded = 0xD742B065B5269106ull;
uint64_t modelOf(const Entity& e) { return e.valid() ? vh::invoke<uint64_t>(kGetEntityModel, e) : 0; }
bool exists(const Entity& e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }

// ---- the cats --------------------------------------------------------------------------------------
struct Cat { const char* label; const char* model; };
const Cat kCats[] = {
    {"Domestic Cat", "crm_cat_domestic_m_00"},
    {"Feral Cat", "crm_cat_feral_m_00"},
    {"American Shorthair", "crm_cat_shorthairamerican_m_00"},
    {"Bobcat", "crm_bobcat_florida_m_00"},
    {"Black Bobcat", "crm_bobcat_rareblack_m_00"},
};
constexpr int kCatCount = int(sizeof kCats / sizeof kCats[0]);
std::string nameOf(uint64_t key) {
    for (const Cat& c : kCats)
        if (modelKey(c.model) == key) return c.model;
    char b[24];
    snprintf(b, sizeof b, "0x%016llX", (unsigned long long)key);
    return b;
}

// ---- name guesses ------------------------------------------------------------------------------------
std::string fmt(const char* f, ...) {
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
std::vector<std::string> boneGuesses(const std::vector<std::string>& extra) {
    std::vector<std::string> g = extra;
    const char* const pre[] = {"skel_", "ch_", "fb_", "fx_", "ph_", "ik_", "facial_", ""};
    const char* const side[] = {"l_", "r_", "left_", "right_"};
    const char* const sfx[] = {"_l", "_r", "_left", "_right"};
    for (const char* p : pre) {
        for (const char* b : {"root", "pelvis", "pelvis1", "pelvisroot", "spine_root", "spineroot", "head", "jaw", "snout", "nose", "mouth",
                              "tongue", "tongue1", "tongue2", "tongue3", "lip", "upperlip", "lowerlip", "chin", "skull", "brow", "forehead",
                              "ears", "ear", "tail", "neck", "spine", "mane", "whisker", "whiskers", "hair", "chest", "belly", "hips",
                              "facial", "face", "faceroot", "face_root", "headroot", "head_root", "jaw_root", "lookat", "camera"})
            g.push_back(std::string(p) + b);
        for (int i = 0; i <= 12; ++i)
            for (const char* b : {"spine", "neck", "tail", "head", "jaw", "tongue", "ear", "ears", "mane"}) {
                g.push_back(fmt("%s%s%d", p, b, i));
                g.push_back(fmt("%s%s_%d", p, b, i));
                g.push_back(fmt("%s%s%02d", p, b, i));
                g.push_back(fmt("%s%s_%02d", p, b, i));
                g.push_back(fmt("%s%s_%03d", p, b, i));
            }
    }
    const char* const sided[] = {"ear", "ear_base", "earbase", "ear_tip", "eartip", "ear_mid", "earmid", "ear_root", "earroot", "eye",
                                 "eyeball", "eyelid", "upperlid", "lowerlid", "brow", "cheek", "whisker", "whiskers", "lip", "nostril",
                                 "clavicle", "upperarm", "forearm", "hand", "finger00", "finger01", "thigh", "calf", "foot", "toe0", "toe1",
                                 "toe", "paw", "frontleg", "backleg", "hindleg", "shoulder", "hip", "knee", "elbow", "wrist", "ankle"};
    for (const char* p : pre)
        for (const char* b : sided) {
            for (const char* s : side) {
                g.push_back(std::string(p) + s + b);
                for (int i = 0; i <= 6; ++i) {
                    g.push_back(fmt("%s%s%s%d", p, s, b, i));
                    g.push_back(fmt("%s%s%s_%d", p, s, b, i));
                    g.push_back(fmt("%s%s%s%02d", p, s, b, i));
                    g.push_back(fmt("%s%s%s_%02d", p, s, b, i));
                }
            }
            for (const char* s : sfx) {
                g.push_back(std::string(p) + b + s);
                for (int i = 0; i <= 6; ++i) {
                    g.push_back(fmt("%s%s%d%s", p, b, i, s));
                    g.push_back(fmt("%s%s_%d%s", p, b, i, s));
                    g.push_back(fmt("%s%s%02d%s", p, b, i, s));
                }
            }
        }
    return g;
}
bool asciiAt(uintptr_t a, std::string* out) {
    char buf[64] = {};
    if (a < 0x10000 || !readable(a, 1) || !peek(a, buf, readable(a, sizeof buf) ? sizeof buf : 1)) return false;
    size_t n = 0;
    while (n < sizeof buf && buf[n]) {
        if (buf[n] < 0x20 || buf[n] > 0x7E) return false;
        ++n;
    }
    if (n < 2 || n >= sizeof buf) return false;
    if (out) out->assign(buf, n);
    return true;
}
std::vector<std::string> probeNames(uintptr_t sd, uint32_t n0, std::string* where) {
    std::vector<std::string> names;
    if (sd < 0x10000 || !n0) return names;
    for (uint32_t off = 0; off < 0x100; off += 8) {
        uintptr_t tab = 0;
        if (!rd(sd + off, tab) || tab < 0x10000) continue;
        for (uint32_t stride : {8u, 0x10u, 0x20u, 0x30u, 0x40u, 0x48u, 0x50u, 0x58u, 0x60u, 0x70u, 0x80u}) {
            for (uint32_t field = 0; field < stride; field += 8) {
                bool ok = true;
                for (uint32_t i = 0; i < 3 && i < n0 && ok; ++i) {
                    uintptr_t p = 0;
                    ok = rd(tab + size_t(i) * stride + field, p) && asciiAt(p, nullptr);
                }
                if (!ok) continue;
                for (uint32_t i = 0; i < n0; ++i) {
                    uintptr_t p = 0;
                    std::string s;
                    names.push_back(rd(tab + size_t(i) * stride + field, p) && asciiAt(p, &s) ? s : std::string());
                }
                if (where) *where = fmt("skeleton data +0x%X -> table, stride 0x%X, name at +0x%X", off, stride, field);
                return names;
            }
        }
    }
    return names;
}

// ---- the dump ----------------------------------------------------------------------------------------
std::string g_dir;                       // our data folder (mods\Kerosene\addons\<id>\)
std::vector<std::string> g_extra;        // more name guesses, typed in the menu
char g_last[KEROSENE_MAX_TEXT] = "Nothing yet";
int g_cat = 0;
bool g_keep = false;
Entity g_lastSpawned;                    // the last ped Kerosene spawned (its spawn event)
Entity g_kept;                           // a cat kept from the last dump

void say(int level, const std::string& s) {
    if (!g_api) return;
    g_api->log(g_api->context, level, s.c_str());
}
void result(const std::string& s) {
    snprintf(g_last, sizeof g_last, "%s", s.c_str());
    say(KEROSENE_LOG_INFO, s);
    if (g_api) g_api->notify(g_api->context, s.c_str());
}

bool writeText(const std::string& path, const std::string& text) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    HANDLE h = CreateFileW(w.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const BOOL ok = WriteFile(h, text.data(), DWORD(text.size()), &wrote, nullptr);
    CloseHandle(h);
    return ok && wrote == text.size();
}

// Every bone of p to bones_<model>.txt in our folder. False (and why) when it can't.
bool dumpBones(const Entity& p, std::string* why, std::string* file) {
    auto fail = [&](const std::string& w) { *why = w; return false; };
    if (!check()) return fail(g_why);
    if (!exists(p)) return fail("no such ped");
    const uintptr_t ped = guardedResolve(p);
    if (!ped) return fail("no such ped");
    Skel s;
    if (!openSkel(ped, s)) return fail("no skeleton yet (still loading?)");

    std::map<int, std::vector<std::string>> named;
    std::set<uint32_t> tried;
    for (const std::string& nm : boneGuesses(g_extra)) {
        const uint32_t id = joaat(nm);
        if (!tried.insert(id).second) continue;
        const int ix = guardedBoneIndex(s.obj, id);
        if (ix >= 0 && ix < int(s.count)) named[ix].push_back(lower(nm));
    }
    uintptr_t sd = 0;
    rd(s.obj + 0x18, sd);
    std::string tableWhere;
    const std::vector<std::string> table = probeNames(sd, s.n0, &tableWhere);

    float r0[3] = {}, q0[4] = {0, 0, 0, 1};
    const bool haveRoot = worldPos(s.obj, 0, r0) && worldRot(s.obj, 0, q0);
    const float qi[4] = {-q0[0], -q0[1], -q0[2], q0[3]};

    const uint64_t model = modelOf(p);
    const std::string name = nameOf(model);
    std::string safe = name;
    for (char& c : safe)
        if (!isalnum(uint8_t(c)) && c != '_') c = '_';
    const std::string path = g_dir + "bones_" + safe + ".txt";

    std::string out = fmt("# Cat Bones dump: %s (model %016llX)\r\n", name.c_str(), (unsigned long long)model);
    out += fmt("# rig bones %u, all bones %u, posed slots %d; positions in metres from bone 0, in its frame (x right, y forward, z up)\r\n",
               s.n0, s.count, s.n);
    out += fmt("# name table: %s\r\n", table.empty() ? "none found" : tableWhere.c_str());
    out += "# idx parent slot        x        y        z  | names (table, then guesses the game resolves to this bone)\r\n";
    int unnamed = 0;
    std::string hits;
    for (int b = 0; b < int(s.count); ++b) {
        float w[3] = {}, l[3] = {};
        const bool havePos = haveRoot && worldPos(s.obj, b, w);
        if (havePos) {
            const float d[3] = {w[0] - r0[0], w[1] - r0[1], w[2] - r0[2]};
            qrot(qi, d, l);
        }
        std::string names;
        if (b < int(table.size()) && !table[size_t(b)].empty()) names = "[" + table[size_t(b)] + "]";
        auto it = named.find(b);
        if (it != named.end())
            for (const std::string& nm : it->second) {
                names += (names.empty() ? "" : " ") + nm;
                if (nm.find("ear") != std::string::npos || nm.find("tail") != std::string::npos) hits += fmt(" %d:%s", b, nm.c_str());
            }
        if (names.empty()) ++unnamed;
        if (havePos)
            out += fmt("%5d %6d %4d %8.3f %8.3f %8.3f  | %s\r\n", b, parentOf(s, b), slotOf(s, b), l[0], l[1], l[2], names.c_str());
        else
            out += fmt("%5d %6d %4d        ?        ?        ?  | %s\r\n", b, parentOf(s, b), slotOf(s, b), names.c_str());
    }
    if (!writeText(path, out)) return fail("can't write " + path);
    say(KEROSENE_LOG_INFO, fmt("bones of %s: %u bones (%u in the rig), %d named by guess, %d unnamed, name table %s -> %s", name.c_str(),
                               s.count, s.n0, int(named.size()), unnamed, table.empty() ? "not found" : tableWhere.c_str(), path.c_str()));
    if (!hits.empty()) say(KEROSENE_LOG_INFO, "ear / tail names that hit:" + hits);
    *file = "bones_" + safe + ".txt";
    return true;
}
// A ped that was just made may need a few frames for its skeleton.
bool dumpWaiting(const Entity& p, const std::string& label) {
    std::string why, file;
    for (int waited = 0;; waited += 100) {
        if (dumpBones(p, &why, &file)) {
            result(label + ": " + file);
            return true;
        }
        if (why.find("no skeleton") == std::string::npos || waited >= 5000) break;
        WAIT(100);
    }
    result(label + ": " + why);
    return false;
}

void deletePed(Entity& e) {
    if (!exists(e) || e == PLAYER::PLAYER_PED_ID()) { e = Entity{}; return; }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    Entity ref = e;
    PED::DELETE_PED(reinterpret_cast<Any>(&ref));
    e = Entity{};
}

// Spawns a cat 3 m ahead (frozen, visible, ignoring the world), dumps it, then deletes or keeps it.
void spawnAndDump(int i, bool keep) {
    const Cat& c = kCats[i];
    std::string why;
    if (!check()) return result(std::string(c.label) + ": " + g_why);
    const uint64_t k = modelKey(c.model);
    vh::invoke<void>(kRequestModel, k, FALSE);
    for (int w = 0; w < 6000 && !(vh::invoke<uint64_t>(kHasModelLoaded, k) & 0xFF); w += 50) {
        WAIT(50);
        vh::invoke<void>(kRequestModel, k, FALSE);
    }
    const Entity me = PLAYER::PLAYER_PED_ID();
    Vector3 at{0, 3, 0, 0};
    at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me, at);
    Ped cat;
    if (!spawnPed(k, at, ENTITY::GET_ENTITY_HEADING(me) + 180.f, &cat) || !cat.valid()) {
        vh::invoke<void>(kModelNoLongerNeeded, k);
        return result(std::string(c.label) + ": the game didn't create it (see ViceHook.log)");
    }
    ENTITY::SET_ENTITY_VISIBLE(cat, TRUE);  // the game's create leaves new peds invisible
    ENTITY::FREEZE_ENTITY_POSITION(cat, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(cat, TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(cat, TRUE);
    WAIT(500);
    dumpWaiting(cat, c.label);
    vh::invoke<void>(kModelNoLongerNeeded, k);
    if (keep) {
        deletePed(g_kept);
        g_kept = cat;
    } else {
        deletePed(cat);
    }
}

// ---- jobs (worker fiber: may wait) -------------------------------------------------------------------
void jobOne(void*) { spawnAndDump(g_cat, g_keep); }
void jobAll(void*) {
    for (int i = 0; i < kCatCount; ++i) spawnAndDump(i, false);
    result(fmt("All %d cats dumped: see the addon's folder", kCatCount));
}
void jobMe(void*) { dumpWaiting(PLAYER::PLAYER_PED_ID(), "Ped you control"); }
void jobSpawned(void*) {
    if (!exists(g_lastSpawned)) return result("No ped spawned with Kerosene yet (or it's gone)");
    dumpWaiting(g_lastSpawned, "Last spawned ped");
}
void jobDeleteKept(void*) {
    const bool had = exists(g_kept);
    deletePed(g_kept);
    result(had ? "The kept cat is gone" : "No cat kept");
}

void post(const char* label, KeroJobFn fn) {
    if (g_api->post_job(g_api->context, label, fn, nullptr) == KEROSENE_QUEUE_FULL) g_api->notify(g_api->context, "Too many jobs waiting");
}
void onOne(void*) { post("Cat Bones: dump a cat", jobOne); }
void onAll(void*) { post("Cat Bones: dump every cat", jobAll); }
void onMe(void*) { post("Cat Bones: dump the ped you control", jobMe); }
void onSpawned(void*) { post("Cat Bones: dump the last spawned ped", jobSpawned); }
void onDeleteKept(void*) { post("Cat Bones: delete the kept cat", jobDeleteKept); }
void onCat(void*, int32_t v) { g_cat = v >= 0 && v < kCatCount ? v : 0; }
void onKeep(void*, int32_t v) { g_keep = v != 0; }
void onExtra(void*, const char* v) {
    g_extra.clear();
    std::string w;
    for (const char* c = v;; ++c) {
        if (!*c || *c == ' ' || *c == ',') {
            if (!w.empty()) g_extra.push_back(w);
            w.clear();
            if (!*c) break;
        } else {
            w += *c;
        }
    }
}
void lastText(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", g_last); }
void gameText(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", check() ? "1.0.2.1: ready" : g_why.c_str()); }

void onEvent(void*, const KeroEventV1* e) {
    if (e->type != KEROSENE_EVENT_ENTITY_SPAWNED || !e->data) return;
    const KeroEntitySpawnedV1* s = static_cast<const KeroEntitySpawnedV1*>(e->data);
    if (s->kind != KEROSENE_ENTITY_PED) return;
    g_lastSpawned.a = s->entity[0];
    g_lastSpawned.b = s->entity[1];
}
}  // namespace

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;
    snprintf(out->id, sizeof out->id, "research.cat-bones");
    snprintf(out->name, sizeof out->name, "Cat Bones");
    snprintf(out->version, sizeof out->version, "0.1");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->size < sizeof(KeroseneApiV1)) return KEROSENE_UNSUPPORTED_ABI;  // needs Kerosene 0.10.0 or later
    g_api = api;
    void* c = api->context;
    char dir[512] = "";
    if (api->get_data_dir(c, dir, sizeof dir) == KEROSENE_OK) g_dir = dir;

    const KeroMenu page = api->menu_create(c, "Cat Bones");
    api->add_header(c, page, "Cats");
    const char* labels[kCatCount];
    for (int i = 0; i < kCatCount; ++i) labels[i] = kCats[i].label;
    const KeroItem cat = api->add_list(c, page, "Cat", "Which cat Spawn & Dump makes.", labels, kCatCount, 0, onCat, nullptr);
    const KeroItem keep = api->add_toggle(c, page, "Keep Cat", "Leave the cat standing after its dump (frozen, invincible) to look at it. "
                                          "Off: it's deleted right after.", 0, onKeep, nullptr);
    api->item_set_saved(c, cat, 1);
    api->item_set_saved(c, keep, 1);
    api->add_action(c, page, "Spawn & Dump Cat", "Spawns the cat 3 m ahead and writes every bone of its skeleton to bones_<model>.txt in "
                    "this addon's folder (mods\\Kerosene\\addons\\research.cat-bones).", onOne, nullptr);
    api->add_action(c, page, "Dump Every Cat", "Spawn & Dump for every cat and bobcat, one after another, each deleted after.", onAll, nullptr);
    api->add_action(c, page, "Delete Kept Cat", "Deletes the cat Keep Cat left standing.", onDeleteKept, nullptr);
    api->add_header(c, page, "Any ped");
    api->add_action(c, page, "Dump Ped You Control", "Every bone of the ped you are (become a cat in Kerosene's Model Changer first, "
                    "to see a cat's skeleton while it moves).", onMe, nullptr);
    api->add_action(c, page, "Dump Last Spawned Ped", "Every bone of the last ped spawned with Kerosene's Ped Spawner.", onSpawned, nullptr);
    const KeroItem extra = api->add_text_input(c, page, "More Name Guesses", "Bone names to try besides the built-in guesses, separated by "
                                               "spaces (e.g. skel_l_ear_a skel_tail_a).", "Bone names to try:", "", onExtra, nullptr);
    api->item_set_saved(c, extra, 1);
    api->add_header(c, page, "Status");
    api->add_info(c, page, "Game", "Cat Bones works on game build 1.0.2.1 only.", gameText, nullptr);
    api->add_info(c, page, "Last Result", "What the last dump did (ViceHook.log has every line).", lastText, nullptr);
    api->add_info(c, page, "Folder", g_dir.c_str(), nullptr, nullptr);
    api->subscribe(c, KEROSENE_EVENT_ENTITY_SPAWNED, onEvent, nullptr);
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { g_api = nullptr; }
}
