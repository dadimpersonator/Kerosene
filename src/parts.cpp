// Kerosene - Worn Parts (Wardrobe > Worn Parts, experimental): cat ears and a cat tail on the character you play,
// taken from the game's own cats (research/animals/CAT_EARS.md).
//
// How: a "donor" cat is made (a script ped, never in the save; two for the ears, one ear from each), attached to your
// head bone (ears) or pelvis (tail),
// and on every pose of its skeleton (Body Shape's pose hook, bodyshape::usePoseHook) everything but the part is folded
// away: the bones of the kept chains (facial_l_ear1 / facial_r_ear1 and below; skel_tail0 and below) are moved, turned
// and scaled in the skeleton's object space onto your head or hips, and every other bone is scaled to nothing at the
// attach point, inside your body. Object space is written, not the local pose, because the kept chains hang under the
// bones that are folded away (root, spine, neck, head): a parent scaled to nothing would take its children with it.
//
// Frames. The cat's object space is x right, y forward, z up (the bone dumps). The donor sits on your bone, so its
// object space turns with that bone; the bone's own axes aren't upright, so its turn against your root bone is taken
// once ("level") and taken out again: the part is placed in an upright frame (x right, y forward, z up, at the bone),
// then turned into the bone's. Ears: left and right are mirrored (one Spread and one Tilt for both).
//
// The settings are kept in Kerosene\parts.ini, never in the game's save: whatever you play, the parts that are on come
// back when the game is loaded (the donor is made again when it's gone). After an Insert reload the old donors are
// found again (their references are kept in the process environment) and deleted.
#include "kerosene.h"

#include <atomic>
#include <cmath>
#include <cstring>

namespace parts {
namespace {

// ---- what can be worn ---------------------------------------------------------------------------------------------
struct Donor { const char* label; const char* model; };
const Donor kCats[] = {
    {"Domestic Cat", "crm_cat_domestic_m_00"},
    {"Feral Cat", "crm_cat_feral_m_00"},
    {"American Shorthair", "crm_cat_shorthairamerican_m_00"},
    {"Bobcat", "crm_bobcat_florida_m_00"},
    {"Black Bobcat", "crm_bobcat_rareblack_m_00"},
};
constexpr int kCatCount = int(sizeof kCats / sizeof kCats[0]);

enum Kind { EARS, TAIL, KINDS };
// Each donor cat gives one piece: the ears take two cats, one for each ear (the left cat's left ear, the right cat's
// right ear: the rig's two ears are mirror images), so each cat moves and scales as one whole and the ears match.
enum Unit { EAR_L, EAR_R, TAIL_U, UNITS };
const int kUnitKind[UNITS] = {EARS, EARS, TAIL};
const int kUnitSide[UNITS] = {-1, 1, 0};
const char* const kUnitName[UNITS] = {"left ear", "right ear", "tail"};
struct Def {
    const char* key;
    const char* label;
    const char* anchor;     // your bone it sits on
    const char* roots[2];   // the kept chains (each with every bone below it); two: mirrored left / right
    const char* frame;      // the donor's bone the part is held still against (its head for ears): the part keeps its
                            // own movement (an ear's twitch, a tail's swish) but not the donor's (the cat looking about)
    int donor;              // default donor
    float size, x, y, z;    // defaults: size, and the place in cm (right, forward, up) from the anchor bone
};
const Def kDefs[KINDS] = {
    {"ears", "Cat Ears", "skel_head", {"facial_l_ear1", "facial_r_ear1"}, "skel_head", 0, 3.0f, 0.f, 0.f, 13.f},
    {"tail", "Cat Tail", "skel_pelvis", {"skel_tail0", nullptr}, "skel_pelvis", 0, 2.0f, 0.f, -12.f, 0.f},
};

struct Setting {
    bool on = false;
    int donor = 0;
    float size = 1, spread = 0, tilt = 0;  // spread (cm) and tilt (degrees, outward): ears only
    float x = 0, y = 0, z = 0;             // cm: right, forward, up
    float pitch = 0, yaw = 0, roll = 0;    // degrees
    std::string coat;                      // the donor's look (its items, hex, comma-separated): kept so the colour stays
};
Setting g_set[KINDS];

void defaults(int k) {
    Setting& s = g_set[k];
    const Setting was = s;
    s = Setting{};
    s.on = was.on, s.donor = was.donor, s.coat = was.coat;  // Reset is size, place and turn: the cat and its coat stay
    s.size = kDefs[k].size;
    s.x = kDefs[k].x, s.y = kDefs[k].y, s.z = kDefs[k].z;
}

std::wstring iniPath() { return util::dataDir() + L"parts.ini"; }
void load() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    for (int k = 0; k < KINDS; ++k) g_set[k].donor = kDefs[k].donor, defaults(k);
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    for (int k = 0; k < KINDS; ++k) {
        Setting& s = g_set[k];
        const std::string p = std::string(kDefs[k].key) + "_";
        s.on = ini.geti(p + "on", 0) != 0;
        s.donor = std::clamp(ini.geti(p + "donor", s.donor), 0, kCatCount - 1);
        s.size = ini.getf(p + "size", s.size), s.spread = ini.getf(p + "spread", s.spread), s.tilt = ini.getf(p + "tilt", s.tilt);
        s.x = ini.getf(p + "x", s.x), s.y = ini.getf(p + "y", s.y), s.z = ini.getf(p + "z", s.z);
        s.pitch = ini.getf(p + "pitch", s.pitch), s.yaw = ini.getf(p + "yaw", s.yaw), s.roll = ini.getf(p + "roll", s.roll);
        s.coat = ini.get(p + "coat", "");
    }
}
void save() {
    util::Ini ini;
    for (int k = 0; k < KINDS; ++k) {
        const Setting& s = g_set[k];
        const std::string p = std::string(kDefs[k].key) + "_";
        ini.seti(p + "on", s.on ? 1 : 0);
        ini.seti(p + "donor", s.donor);
        ini.setf(p + "size", s.size), ini.setf(p + "spread", s.spread), ini.setf(p + "tilt", s.tilt);
        ini.setf(p + "x", s.x), ini.setf(p + "y", s.y), ini.setf(p + "z", s.z);
        ini.setf(p + "pitch", s.pitch), ini.setf(p + "yaw", s.yaw), ini.setf(p + "roll", s.roll);
        ini.set(p + "coat", s.coat);
    }
    ini.saveSoon(iniPath(), "# Kerosene Worn Parts (Wardrobe > Worn Parts): put back whenever you play; never in the game's save");
}

// ---- quaternions (x y z w) ------------------------------------------------------------------------------------------
inline void qmul(const float* a, const float* b, float* o) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x, o[1] = y, o[2] = z, o[3] = w;
}
inline void qrot(const float* q, const float* v, float* o) {
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    const float y = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    const float z = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    o[0] = x, o[1] = y, o[2] = z;
}
inline void qaxis(float ax, float ay, float az, float deg, float* q) {
    const float h = deg * 3.14159265f / 360.f, s = std::sin(h);
    q[0] = ax * s, q[1] = ay * s, q[2] = az * s, q[3] = std::cos(h);
}
inline void qnorm(float* q) {
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n > 1e-6f)
        for (int i = 0; i < 4; ++i) q[i] /= n;
    else
        q[0] = q[1] = q[2] = 0, q[3] = 1;
}

// ---- what the pose threads read -----------------------------------------------------------------------------------
constexpr int kMaxSlots = 1024;
struct Set {
    uintptr_t skel = 0;
    int slots = 0;
    int pivot[2] = {-1, -1};     // the chains' root slots (ears: left, right)
    int frame = -1;              // the slot of the donor bone held still (-1: none)
    int8_t keep[kMaxSlots];      // 0 folded away; -1 / +1 left / right ear chain; 2 kept, no side
    float hc[4] = {0, 0, 0, 1};  // the anchor bone's turn from upright, taken out (the conjugate of "level")
    float ru[4] = {0, 0, 0, 1};  // the user's turn
    float tilt[2][4];            // per side: the ear's outward tilt
    float size = 1, spread = 0;
    float t[3] = {0, 0, 0};      // the user's place, metres, upright frame
};
struct Ring {
    Set sets[3];
    int next = 0;
    std::atomic<Set*> live{nullptr};
    Set* fresh() {
        Set* s = &sets[next];
        next = (next + 1) % 3;
        return s;
    }
};
Ring g_ring[UNITS];
// The frame bone as it stood in the first pose after binding: every later pose of the part is moved by the frame's
// change from this, so the frame stands still. state 0 empty, 1 being written, 2 ready.
struct FrameRef {
    std::atomic<int> state{0};
    float q[4], p[3];
};
FrameRef g_ref[UNITS];
std::atomic<int> g_posed[UNITS];  // poses seen (logged now and then: is the donor posed every frame?)

// Pose thread: the donor's object space, every bone but the part folded to the anchor.
void posePart(const Set& S, uintptr_t skel, FrameRef& ref) {
    const uintptr_t buf = *reinterpret_cast<const uintptr_t*>(skel);
    const int n = *reinterpret_cast<const int32_t*>(skel + 0x1D8);
    if (!buf || n != S.slots) return;
    bodyshape::rebuildPose(skel);  // this pose's object-space transforms
    auto G = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(n + 1 + sl) * 48); };
    if (S.frame >= 0 && S.frame < n) {  // hold the frame bone still: undo its movement since the reference
        const float* f = G(S.frame);
        if (!std::isfinite(f[0] + f[1] + f[2] + f[3] + f[4] + f[5] + f[6])) return;
        int st = ref.state.load(std::memory_order_acquire);
        if (st == 0 && ref.state.compare_exchange_strong(st, 1)) {
            memcpy(ref.q, f, 16), memcpy(ref.p, f + 4, 12);
            qnorm(ref.q);
            ref.state.store(2, std::memory_order_release);
        }
        if (ref.state.load(std::memory_order_acquire) == 2) {
            float qf[4], cf[4], M[4], fp[3];
            memcpy(qf, f, 16), memcpy(fp, f + 4, 12);
            qnorm(qf);
            cf[0] = -qf[0], cf[1] = -qf[1], cf[2] = -qf[2], cf[3] = qf[3];
            qmul(ref.q, cf, M);  // the frame's turn back to where it stood
            for (int sl = 0; sl < n; ++sl) {
                const int k = S.keep[sl];
                if (!k) continue;
                float* g = G(sl);
                const float d[3] = {g[4] - fp[0], g[5] - fp[1], g[6] - fp[2]};
                float r[3], q[4];
                qrot(M, d, r);
                qmul(M, g, q);
                g[4] = ref.p[0] + r[0], g[5] = ref.p[1] + r[1], g[6] = ref.p[2] + r[2];
                memcpy(g, q, 16);
            }
        }
    }
    float P[3], E[2][3] = {};
    if (S.pivot[1] >= 0) {
        for (int a = 0; a < 3; ++a) {
            E[0][a] = G(S.pivot[0])[4 + a], E[1][a] = G(S.pivot[1])[4 + a];
            P[a] = (E[0][a] + E[1][a]) * 0.5f;
        }
    } else {
        memcpy(P, G(S.pivot[0]) + 4, 12);
    }
    if (!std::isfinite(P[0] + P[1] + P[2])) return;
    for (int sl = 0; sl < n; ++sl) {
        float* g = G(sl);
        const int k = S.keep[sl];
        if (!k) {  // folded away, at the anchor (inside your head or hips)
            g[4] = g[5] = g[6] = 0;
            g[8] = g[9] = g[10] = 1e-4f;
            continue;
        }
        float rel[3] = {g[4] - P[0], g[5] - P[1], g[6] - P[2]}, q[4];
        memcpy(q, g, 16);
        if (k == -1 || k == 1) {  // an ear: its tilt about its own root, then spread outward
            const int side = k > 0 ? 1 : 0;
            const float e[3] = {E[side][0] - P[0], E[side][1] - P[1], E[side][2] - P[2]};
            const float r[3] = {rel[0] - e[0], rel[1] - e[1], rel[2] - e[2]};
            float rr[3], qq[4];
            qrot(S.tilt[side], r, rr);
            rel[0] = e[0] + rr[0] + S.spread * float(k), rel[1] = e[1] + rr[1], rel[2] = e[2] + rr[2];
            qmul(S.tilt[side], q, qq);
            memcpy(q, qq, 16);
        }
        for (float& v : rel) v *= S.size;
        float up[3], qu[4], out[3], qo[4];
        qrot(S.ru, rel, up);
        for (int a = 0; a < 3; ++a) up[a] += S.t[a];
        qmul(S.ru, q, qu);
        qrot(S.hc, up, out);
        qmul(S.hc, qu, qo);
        if (!std::isfinite(out[0] + out[1] + out[2] + qo[0] + qo[1] + qo[2] + qo[3])) continue;
        memcpy(g, qo, 16);
        memcpy(g + 4, out, 12);
        g[8] *= S.size, g[9] *= S.size, g[10] *= S.size;
    }
}
void poseCallback(uintptr_t skel) {
    for (int k = 0; k < UNITS; ++k) {
        const Set* S = g_ring[k].live.load(std::memory_order_acquire);
        if (S && S->skel == skel) {
            posePart(*S, skel, g_ref[k]);
            g_posed[k].fetch_add(1, std::memory_order_relaxed);
        }
    }
}

// ---- the donors (UI fiber and worker fiber: one script thread) ------------------------------------------------------
struct Live {
    Ped donor;
    int donorIdx = -1;      // the model it was made from
    Ped on;                 // the ped it's attached to
    bool making = false;    // a worker job is making it
    double retryAt = 0;
    int fails = 0;
    bool level = true;      // take "level" again at the next bind
    float hc[4] = {0, 0, 0, 1};
    bool dirty = true;      // settings changed: bind again
    double bindAt = 0, checkAt = 0, logAt = 0, quietAt = 0;
    uintptr_t boundSkel = 0;
    int boundSlots = 0;
    std::string why;        // why it isn't on, for the menu ("" when it is)
};
Live g_live[UNITS];
bool g_hookOk = false;
bool g_saidFault = false;
bool g_adopted = false;     // the donors of an earlier Kerosene (before an Insert reload) deleted

const char* kEnv = "KEROSENE_PARTS_DONORS";
#ifdef _WIN32
void setEnv(const char* v) { SetEnvironmentVariableA(kEnv, v); }
bool getEnv(char* v, unsigned n) { return GetEnvironmentVariableA(kEnv, v, n) != 0; }
#else
void setEnv(const char*) {}
bool getEnv(char*, unsigned) { return false; }
#endif
void remember() {
    std::string v;
    for (const Live& l : g_live)
        if (l.donor.valid()) v += util::fmt("%llx:%llx;", (unsigned long long)l.donor.a, (unsigned long long)l.donor.b);
    setEnv(v.empty() ? nullptr : v.c_str());
}
void deleteOld() {
    char v[512] = {};
    if (!getEnv(v, sizeof v)) return;
    for (const std::string& t : util::split(v, ';')) {
        const size_t c = t.find(':');
        if (c == std::string::npos) continue;
        Entity e;
        e.a = strtoull(t.substr(0, c).c_str(), nullptr, 16), e.b = strtoull(t.substr(c + 1).c_str(), nullptr, 16);
        if (game::exists(e) && ENTITY::IS_ENTITY_A_PED(e) && e != game::me()) {
            util::log("parts: deleting a donor left by an earlier Kerosene (%llx:%llx)", (unsigned long long)e.a, (unsigned long long)e.b);
            game::deleteEntity(e);
        }
    }
    setEnv(nullptr);
}

void drop(int u) {
    Live& l = g_live[u];
    g_ring[u].live.store(nullptr, std::memory_order_release);
    if (game::exists(l.donor)) {
        ENTITY::DETACH_ENTITY(l.donor, FALSE, FALSE);
        game::deleteEntity(l.donor);
    }
    l.donor = Ped{}, l.on = Ped{}, l.donorIdx = -1, l.boundSkel = 0;
    remember();
}

void quiet(const Ped& p, bool first);
void coat(int k, const Ped& p);
void make(int u) {
    Live& l = g_live[u];
    const int k = kUnitKind[u];
    l.making = true;
    const int idx = g_set[k].donor;
    const bool posted = jobs::post("Worn Parts: the donor", [u, k, idx] {
        Live& l = g_live[u];
        const uint64_t key = util::modelKey(kCats[idx].model);
        Ped p;
        const Ped me = game::me();
        bool ok = game::exists(me) && game::loadModel(key, 6000) && game::createHelperPed(key, game::offset(me, 0, 0, -3), game::heading(me), &p);
        game::releaseModel(key);
        l.making = false;
        if (!ok || !game::exists(p)) {
            l.retryAt = util::now() + 5.0;
            l.why = util::fmt("the game didn't make the %s (trying again)", kCats[idx].label);
            if (++l.fails <= 10) util::log("parts: %s: %s couldn't be made (try %d)", kUnitName[u], kCats[idx].model, l.fails);
            return;
        }
        if (!g_set[k].on || g_set[k].donor != idx) {  // switched off or another donor chosen meanwhile
            game::deleteEntity(p);
            return;
        }
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
        ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
        ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
        PED::SET_PED_CAN_RAGDOLL(p, FALSE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        quiet(p, true);
        coat(k, p);
        l.donor = p, l.donorIdx = idx, l.on = Ped{}, l.fails = 0, l.dirty = true, l.level = true, l.boundSkel = 0;
        remember();
        util::log("parts: %s: donor %s made (%llx:%llx)", kUnitName[u], kCats[idx].model, (unsigned long long)p.a, (unsigned long long)p.b);
    });
    if (!posted) {  // the queue is full: try again in a moment
        l.making = false;
        l.retryAt = util::now() + 2.0;
        util::log("parts: %s: the job queue is full; trying again", kUnitName[u]);
    }
}

// The donor only stands there: no sounds, no wandering, no idle acts of its own (its ears and tail still move).
void quiet(const Ped& p, bool first) {
    AUDIO::STOP_PED_SPEAKING(p, TRUE);
    AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(p, 0);
    PED::_SET_PED_VOICE_VOLUME(p, 0.f);
    AUDIO::DISABLE_PED_PAIN_AUDIO(p, TRUE);
    if (!first) return;
    // Everything it would do on its own, off: tasks, idle and gesture animations, looking and reaching (IK), fleeing,
    // gravity and loading collision around it. What's left is its skeleton being posed, which the part needs.
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    PED::SET_PED_CAN_PLAY_AMBIENT_ANIMS(p, FALSE);
    PED::SET_PED_CAN_PLAY_AMBIENT_BASE_ANIMS(p, FALSE);
    PED::SET_PED_CAN_PLAY_GESTURE_ANIMS(p, FALSE, 0);
    PED::SET_PED_CAN_HEAD_IK(p, FALSE);
    PED::SET_PED_CAN_ARM_IK(p, FALSE);
    PED::SET_PED_LEG_IK_MODE(p, 0);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0, FALSE);
    PED::SET_PED_GRAVITY(p, FALSE);
    ENTITY::SET_ENTITY_HAS_GRAVITY(p, FALSE);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(p, FALSE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    TASK::TASK_STAND_STILL(p, -1);
}

// The donor's coat: the one kept in parts.ini put on, or (none kept) the one the game gave it kept.
void coat(int k, const Ped& p) {
    Setting& s = g_set[k];
    std::string why;
    {  // research: what the cat is built from (can its body be taken off and the ears left?)
        std::vector<metaped::Component> comps;
        std::string w2;
        if (metaped::look(p, &comps, &w2)) {
            std::string list;
            for (const metaped::Component& c : comps)
                list += util::fmt("%s%s=%llx", list.empty() ? "" : ", ", metaped::name(c.cat).c_str(), (unsigned long long)c.def);
            util::log("parts: %s: the cat is built from %zu parts: %s", kDefs[k].key, comps.size(), list.c_str());
        } else {
            util::log("parts: %s: the cat's parts can't be read: %s", kDefs[k].key, w2.c_str());
        }
        std::vector<metaped::Worn> items;
        if (metaped::worn(p, &items, &w2))
            for (const metaped::Worn& it : items)
                util::log("parts: %s:   item %08x in %s", kDefs[k].key, it.item, metaped::name(it.cat).c_str());
    }
    if (!s.coat.empty()) {
        std::vector<uint32_t> items;
        for (const std::string& t : util::split(s.coat, ','))
            if (!t.empty()) items.push_back(uint32_t(strtoul(t.c_str(), nullptr, 16)));
        const bool ok = !items.empty() && metaped::dress(p, items, &why);
        util::log("parts: %s: coat %s put on: %s", kDefs[k].key, s.coat.c_str(), ok ? "ok" : why.c_str());
        return;
    }
    std::vector<metaped::Worn> worn;
    if (!metaped::worn(p, &worn, &why)) {
        util::log("parts: %s: the donor's coat can't be read: %s", kDefs[k].key, why.c_str());
        return;
    }
    std::string list;
    for (const metaped::Worn& w : worn) list += util::fmt("%s%08x", list.empty() ? "" : ",", w.item);
    util::log("parts: %s: the donor's coat: %s (%zu items)", kDefs[k].key, list.c_str(), worn.size());
    s.coat = list;
    save();
}

// The donor onto your anchor bone. False (l.why says) when it can't be.
bool attachTo(int u, const Ped& me) {
    Live& l = g_live[u];
    const int k = kUnitKind[u];
    bodyshape::SkelInfo ms;
    if (!bodyshape::skeletonOf(me, &ms)) { l.why = "your skeleton can't be read yet"; return false; }
    const int bone = bodyshape::boneOf(ms, kDefs[k].anchor);
    if (bone < 0) { l.why = util::fmt("the ped you play has no %s bone", kDefs[k].anchor); return false; }
    ENTITY::DETACH_ENTITY(l.donor, FALSE, FALSE);
    // (donor, ped, bone, offset, rotation, soft pinning, collision, is ped, fixed rotation, rotation order): the names
    // of the last five aren't confirmed for GTA VI; these are GTA V's usual values
    ENTITY::ATTACH_ENTITY_TO_ENTITY(l.donor, me, bone, game::vec(0, 0, 0), game::vec(0, 0, 0), FALSE, FALSE, FALSE, TRUE, 2);
    const bool on = ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(l.donor, me);
    util::log("parts: %s: attached to %s (bone %d; the natives' indices: by name %d, ped bone %d): %s", kUnitName[u], kDefs[k].anchor, bone,
              ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(me, int(util::joaat(kDefs[k].anchor))), PED::GET_PED_BONE_INDEX(me, int(util::joaat(kDefs[k].anchor))),
              on ? "attached" : "NOT attached");
    if (!on) { l.why = "the game didn't attach it"; return false; }
    l.on = me;
    l.level = true;
    l.dirty = true;
    return true;
}

// The pose set from the settings: UI fiber, at most every 100 ms.
bool bind(int u, const Ped& me) {
    Live& l = g_live[u];
    const int k = kUnitKind[u], only = kUnitSide[u];  // only: the one ear this cat gives (0: the whole chain)
    const Setting& st = g_set[k];
    const Def& d = kDefs[k];
    bodyshape::SkelInfo ds;
    if (!bodyshape::skeletonOf(l.donor, &ds)) { l.why = "the donor's skeleton isn't there yet"; return false; }
    if (ds.slots <= 0 || ds.slots > kMaxSlots) { l.why = "the donor's skeleton is too big"; return false; }
    Set* S = g_ring[u].fresh();
    S->skel = ds.obj, S->slots = ds.slots;
    memset(S->keep, 0, sizeof S->keep);
    int roots[2] = {-1, -1};
    const int nRoots = d.roots[1] ? 2 : 1;
    for (int r = 0; r < nRoots; ++r) {
        roots[r] = bodyshape::boneOf(ds, d.roots[r]);
        S->pivot[r] = roots[r] >= 0 ? bodyshape::slotOfBone(ds, roots[r]) : -1;
        if (S->pivot[r] < 0) { l.why = util::fmt("this donor has no %s", d.roots[r]); return false; }
    }
    if (nRoots == 1) S->pivot[1] = -1;
    const int fb = d.frame ? bodyshape::boneOf(ds, d.frame) : -1;
    S->frame = fb >= 0 ? bodyshape::slotOfBone(ds, fb) : -1;
    if (d.frame && S->frame < 0) util::log("parts: %s: the donor has no %s; the part follows the donor's movement", kUnitName[u], d.frame);
    if (l.level || ds.obj != l.boundSkel) g_ref[u].state.store(0, std::memory_order_release);  // take the still pose again
    int kept = 0;
    for (int b = 0; b < int(ds.bones); ++b) {
        int x = b, side = 0;
        for (int step = 0; step < 64 && x >= 0; ++step, x = bodyshape::parentOfBone(ds, x)) {
            if (x == roots[0]) { side = nRoots == 2 ? -1 : 2; break; }
            if (nRoots == 2 && x == roots[1]) { side = 1; break; }
        }
        if (only && side != only) side = 0;  // the other ear comes from the other cat
        const int sl = side ? bodyshape::slotOfBone(ds, b) : -1;
        if (sl >= 0 && sl < ds.slots) S->keep[sl] = int8_t(side), ++kept;
    }
    // "level": your anchor bone's turn against your root bone, now
    if (l.level) {
        bodyshape::SkelInfo ms;
        float q0[4], qa[4];
        const int ab = bodyshape::skeletonOf(me, &ms) ? bodyshape::boneOf(ms, d.anchor) : -1;
        if (ab < 0 || !bodyshape::boneWorld(ms, 0, nullptr, q0) || !bodyshape::boneWorld(ms, ab, nullptr, qa)) {
            l.why = "your anchor bone can't be read";
            return false;
        }
        const float c0[4] = {-q0[0], -q0[1], -q0[2], q0[3]};
        float h0[4];
        qmul(c0, qa, h0);  // the anchor's turn in your root's frame
        qnorm(h0);
        l.hc[0] = -h0[0], l.hc[1] = -h0[1], l.hc[2] = -h0[2], l.hc[3] = h0[3];
        l.level = false;
        util::log("parts: %s: level %.3f %.3f %.3f %.3f", kUnitName[u], h0[0], h0[1], h0[2], h0[3]);
    }
    memcpy(S->hc, l.hc, 16);
    float qy[4], qx[4], qr[4], t1[4];
    qaxis(0, 0, 1, st.yaw, qy), qaxis(1, 0, 0, st.pitch, qx), qaxis(0, 1, 0, st.roll, qr);
    qmul(qy, qx, t1);
    qmul(t1, qr, S->ru);
    qaxis(0, 1, 0, -st.tilt, S->tilt[0]);  // the left ear's top outward (to -x)
    qaxis(0, 1, 0, st.tilt, S->tilt[1]);
    S->size = std::max(0.05f, st.size);
    S->spread = st.spread / 100.f;
    S->t[0] = st.x / 100.f, S->t[1] = st.y / 100.f, S->t[2] = st.z / 100.f;
    g_ring[u].live.store(S, std::memory_order_release);
    if (ds.obj != l.boundSkel || ds.slots != l.boundSlots)
        util::log("parts: %s: bound to the donor's skeleton (%d slots, %d kept)", kUnitName[u], ds.slots, kept);
    l.boundSkel = ds.obj, l.boundSlots = ds.slots;
    l.dirty = false;
    l.why.clear();
    return true;
}

void tickPart(int u, const Ped& me, double now) {
    Live& l = g_live[u];
    struct Said { std::string why; };
    static Said said[UNITS];
    if (l.why != said[u].why) {  // every change of what a part is waiting on, in the log
        said[u].why = l.why;
        if (!l.why.empty() && l.why != "off") util::log("parts: %s: %s", kUnitName[u], l.why.c_str());
    }
    const int k = kUnitKind[u];
    const Setting& st = g_set[k];
    if (!st.on) {
        if (l.donor.valid()) drop(u);
        l.why = "off";
        return;
    }
    if (l.donor.valid() && (!game::exists(l.donor) || ENTITY::IS_ENTITY_DEAD(l.donor) || l.donorIdx != st.donor)) drop(u);  // gone, or another cat chosen
    if (!l.donor.valid()) {
        g_ring[u].live.store(nullptr, std::memory_order_release);
        if (u == EAR_R && st.coat.empty() && !g_live[EAR_L].donor.valid()) {  // the left ear's cat first: its coat for both
            l.why = "waiting for the left ear's cat";
            return;
        }
        if (!l.making && now >= l.retryAt) {  // queued behind any other job (waiting for an empty queue could wait forever)
            l.why = jobs::busy() ? util::fmt("making the donor (after: %s)", jobs::current()) : std::string("making the donor");
            util::log("parts: %s: making a donor%s%s", kUnitName[u], jobs::busy() ? ", queued after " : "", jobs::busy() ? jobs::current() : "");
            make(u);
        }
        return;
    }
    if (now >= l.quietAt) {  // its sounds stay off (the game turns some back on)
        l.quietAt = now + 0.5;
        quiet(l.donor, false);
    }
    if (l.on != me || now >= l.checkAt) {
        l.checkAt = now + 1.0;
        if (l.on != me || !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(l.donor, me)) {
            g_ring[u].live.store(nullptr, std::memory_order_release);
            if (!attachTo(u, me)) return;
        }
        bodyshape::SkelInfo ds;
        if (bodyshape::skeletonOf(l.donor, &ds) && (ds.obj != l.boundSkel || ds.slots != l.boundSlots)) l.dirty = true;
    }
    if (l.dirty && now >= l.bindAt) {
        l.bindAt = now + 0.1;
        bind(u, me);
    }
    if (now >= l.logAt) {  // is the donor posed (every frame?)
        l.logAt = now + 10.0;
        const int seen = g_posed[u].exchange(0);
        if (g_ring[u].live.load()) util::log("parts: %s: %d poses in the last 10 s", kUnitName[u], seen);
    }
}

void touch(int k) {
    for (int u = 0; u < UNITS; ++u)
        if (kUnitKind[u] == k) g_live[u].dirty = true;
    save();
}
void dropKind(int k) {
    for (int u = 0; u < UNITS; ++u)
        if (kUnitKind[u] == k && g_live[u].donor.valid()) drop(u);
}
}  // namespace

// ---- public ---------------------------------------------------------------------------------------------------------
void tick(double now) {
    load();
    bool any = false;
    for (const Setting& s : g_set) any = any || s.on;
    if (!g_adopted) {
        g_adopted = true;
        util::log("parts: Worn Parts ready (ears %s, tail %s)", g_set[EARS].on ? "on" : "off", g_set[TAIL].on ? "on" : "off");
        deleteOld();
    }
    if (!any && !g_hookOk) return;
    if (bodyshape::poseHookFaulted()) {
        if (!g_saidFault) {
            g_saidFault = true;
            for (int u = 0; u < UNITS; ++u) drop(u);
            util::notify(i18n::tr("Worn Parts: switched off after a fault (see ViceHook.log)").c_str());
        }
        return;
    }
    if (any && !g_hookOk) {
        std::string why;
        g_hookOk = bodyshape::usePoseHook(&poseCallback, &why);
        if (!g_hookOk) {
            static std::string said;
            if (why != said) util::log("parts: waiting for the pose hook: %s", why.c_str()), said = why;
            for (Live& l : g_live) l.why = why;
            return;
        }
        util::log("parts: pose callback in place");
    }
    const Ped me = game::me();
    if (!game::exists(me)) return;
    for (int u = 0; u < UNITS; ++u) tickPart(u, me, now);
}

void off() {
    for (int u = 0; u < UNITS; ++u) drop(u);
    bodyshape::usePoseHook(nullptr);
    g_hookOk = false;
}

int buildMenu() {
    load();
    const int firstPage = ui::menuCount();
    const int root = ui::create("Worn Parts");
    int page[KINDS];
    for (int k = 0; k < KINDS; ++k) {
        page[k] = ui::create(kDefs[k].label);
        ui::get(page[k]).rebuild = [k](ui::Menu& m) {
            Setting& s = g_set[k];
            const bool ears = k == EARS;
            m.toggle("Wear", &s.on, ears ? "Cat ears on your head, from one of the game's cats." : "A cat's tail on your hips, from one of the game's cats.",
                     [k] { touch(k); });
            std::vector<std::string> cats;
            for (const Donor& c : kCats) cats.push_back(c.label);
            m.list("Cat", &s.donor, cats, ears ? "Whose ears." : "Whose tail (the bobcats' are short).", [k] { g_set[k].coat.clear(), touch(k); }).noWrap();
            m.action("New Coat", "Another of this cat's colours, the game's pick: keep pressing until you like one. The one you end on is kept.",
                     [k] {
                         g_set[k].coat.clear();
                         dropKind(k);
                         touch(k);
                     });
            m.real("Size", &s.size, 0.2f, 8.f, 0.1f, "%.1fx", "How big, against the cat's own.", [k] { touch(k); });
            if (ears) {
                m.real("Spread", &s.spread, -10.f, 10.f, 0.25f, "%+.2f cm", "Both ears further apart (right) or closer (left), mirrored.", [k] { touch(k); });
                m.real("Tilt", &s.tilt, -60.f, 60.f, 2.f, "%+.0f deg", "Both ears leaning outward (right) or inward (left), mirrored.", [k] { touch(k); });
            }
            m.real("Left / Right", &s.x, -30.f, 30.f, 0.5f, "%+.1f cm", "Where it sits, from the bone it's on.", [k] { touch(k); });
            m.real("Back / Forward", &s.y, -30.f, 30.f, 0.5f, "%+.1f cm", "Where it sits, from the bone it's on.", [k] { touch(k); });
            m.real("Down / Up", &s.z, -30.f, 30.f, 0.5f, "%+.1f cm", "Where it sits, from the bone it's on.", [k] { touch(k); });
            m.real("Pitch", &s.pitch, -180.f, 180.f, 5.f, "%+.0f deg", "Turned forward or back.", [k] { touch(k); });
            m.real("Yaw", &s.yaw, -180.f, 180.f, 5.f, "%+.0f deg", "Turned left or right.", [k] { touch(k); });
            m.real("Roll", &s.roll, -180.f, 180.f, 5.f, "%+.0f deg", "Leaning to one side.", [k] { touch(k); });
            m.action("Level Again", "Takes which way is up again from how you stand now, and the cat's still pose: use it standing still if the part sits crooked.",
                     [k] {
                         for (int u = 0; u < UNITS; ++u)
                             if (kUnitKind[u] == k) g_live[u].level = true, g_live[u].dirty = true;
                     });
            m.action("Reset", "Size, place and turn back to the defaults.", [k] {
                defaults(k);
                touch(k);
                ui::refresh();
            });
            m.info("Status", "What the part is doing (ViceHook.log has every step, as parts: lines).", [k] {
                if (!g_set[k].on) return i18n::tr("Off");
                for (int u = 0; u < UNITS; ++u)
                    if (kUnitKind[u] == k && !g_live[u].why.empty())
                        return k == EARS ? i18n::tr(kUnitName[u]) + ": " + i18n::tr(g_live[u].why) : i18n::tr(g_live[u].why);
                return i18n::tr("On");
            });
        };
    }
    ui::get(root).rebuild = [page](ui::Menu& m) {
        m.info("Worn Parts", "Parts of the game's animals worn by the character you play. Each comes from a hidden cat that sits on you with "
                             "everything but the part folded away. Kept in Kerosene\\parts.ini, never in the game's save: they come back "
                             "every time you play.");
        for (int k = 0; k < KINDS; ++k)
            m.link(kDefs[k].label, page[k], k == EARS ? "Cat ears: size, spread, tilt, place and turn." : "A cat's tail: size, place and turn.")
                .val([k] { return i18n::tr(g_set[k].on ? "On" : "Off"); })
                .exp();
        m.action("Take Everything Off", "Every part off.", [] {
            for (int k = 0; k < KINDS; ++k) g_set[k].on = false, touch(k);
            ui::refresh();
        });
        m.action("Collect Research Data",
                 "Runs the memory lab's research round (cat model, a cat made and deleted, your hair) and saves one file to "
                 "send: Kerosene\\lab\\memlab_report.txt. Changes nothing but a cat made 3 m ahead and deleted again; about 10 s.",
                 [] {
                     lab::runLines({
                         "mem model:crm_cat_feral_m_00 0x300 1",
                         "memfind model:crm_cat_feral_m_00 j:facial_l_ear1 3 0x400",
                         "memfind model:crm_cat_feral_m_00 j:skel_tail0 3 0x400",
                         "memfind model:crm_cat_feral_m_00 s:cat_feral 2 0x400",
                         "memsnap cat model:crm_cat_feral_m_00 0x400 2",
                         "create crm_cat_feral_m_00",
                         "wait 3000",
                         "memdiff cat",
                         "memfind $ped p:model:crm_cat_feral_m_00 2 0x400",
                         "memfind skel:$ped j:facial_l_ear1 2 0x400",
                         "mem piece:hair 0x200 1",
                         "memfind me p:piece:hair 3 0x400",
                         "mem me/0x20 0x300 1",
                         "memreport delete",
                     });
                     util::notify("Collecting research data (about 10 s)...");
                 });
    };
    for (int id = firstPage; id < ui::menuCount(); ++id) ui::get(id).remember = false;  // parts.ini keeps them
    return root;
}
}  // namespace parts
