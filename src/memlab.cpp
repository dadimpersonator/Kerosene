// Kerosene - memory lab (lab.cpp's mem commands): a way around the game's objects without knowing their layout, for
// the research that has no map yet: where a model keeps its mesh and skeleton (animals: cat ears drawn without a donor
// ped), what a hair piece's definition holds (hair mashups), what a draw command looks like. Read only: nothing here
// writes to the game. Every read is checked (committed, readable memory) and under SEH.
//
// Roots (where a walk starts), optionally followed by /OFF steps that each read a pointer at +OFF and go there:
//   me | $ped | A:B          the ped object (CPed) of you, the lab's last ped, or an entity reference
//   skel:TARGET              that ped's skeleton object (Body Shape's)
//   model:NAME               a model's record (loaded first, no ped made): the game's ModelInfo lookup (0x000BF810)
//   piece:CATEGORY[@TARGET]  what fills that MetaPed category on you (or TARGET): its definition (hair, beards, heads...)
//   0xADDR | g+0xRVA         an address, or one in the game image
//   e.g. me/0x20 is your model's record, the same as model:<your model>.
//
//   mem ROOT [BYTES] [DEPTH]              ROOT's first BYTES (default 0x200) as qwords, each told apart: a pointer into the
//                                         game's code or data (as g+RVA), a pointer to readable memory (followed to DEPTH,
//                                         default 1), text, floats, a hash with its name when known. lab\mem_<root>.txt
//   memfind ROOT VALUE [DEPTH] [BYTES]    every place under ROOT (pointers followed to DEPTH, default 3; BYTES of each
//                                         object, default 0x400) holding VALUE: j:NAME (its joaat, 4 bytes), f:1.5 (a float),
//                                         s:TEXT (inline or pointed-to text), p:ROOT (a pointer to another root: the path
//                                         from a ped to its model's record, say), 0x... / decimal (4 bytes, or 8 when it
//                                         doesn't fit in 4). lab\memfind_<root>.txt, the first ten in the log
//   memsnap NAME ROOT [BYTES] [DEPTH]     remember every qword under ROOT as it is now
//   memdiff NAME                          walk the same paths again and list what changed (change your hair between the two)
//   memreport [delete]                    everything the commands above wrote, in one file (lab\memlab_report.txt); delete
//                                         also deletes the lab's last ped ($ped). Worn Parts > Collect Research Data runs a
//                                         whole round and ends with this.
// Names for hashes: bone names, MetaPed category names, every model in peds.txt, and lab\memnames.txt (one per line).
#include "kerosene.h"

#ifndef _WIN32
namespace memlab {
bool run(const std::vector<std::string>&, const std::function<Entity(const std::string&)>&) { return false; }
}
#else
#include <deque>
#include <map>
#include <set>
#include <unordered_map>

namespace memlab {
namespace {
uintptr_t g_img = 0, g_imgSize = 0;
struct Section { uint32_t rva, size; bool exec; char name[9]; };
std::vector<Section> g_sections;

void image() {
    if (g_img) return;
    g_img = uintptr_t(getGameBase());
    if (!g_img) return;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_img);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_img + dos->e_lfanew);
    g_imgSize = nt->OptionalHeader.SizeOfImage;
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        Section x{s[i].VirtualAddress, s[i].Misc.VirtualSize, (s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0, {}};
        memcpy(x.name, s[i].Name, 8);
        g_sections.push_back(x);
    }
}
bool inImage(uintptr_t a) { return g_img && a >= g_img && a < g_img + g_imgSize; }
const Section* sectionOf(uintptr_t a) {
    if (!inImage(a)) return nullptr;
    const uint32_t r = uint32_t(a - g_img);
    for (const Section& s : g_sections)
        if (r >= s.rva && r < s.rva + s.size) return &s;
    return nullptr;
}

bool committed(uintptr_t a, size_t n) {
    if (a < 0x10000 || a + n < a || (a >> 47)) return false;
    for (uintptr_t p = a & ~uintptr_t(0xFFF); p < a + n; p += 0x1000) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !mi.Protect)
            return false;
    }
    return true;
}
int guardedCopy(void* out, uintptr_t a, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool rd(uintptr_t a, void* out, size_t n) { return committed(a, n) && guardedCopy(out, a, n); }
uint64_t rq(uintptr_t a, bool* ok = nullptr) {
    uint64_t v = 0;
    const bool r = rd(a, &v, 8);
    if (ok) *ok = r;
    return v;
}
bool readable(uintptr_t a) { return committed(a, 16); }

// ---- names for hashes -----------------------------------------------------------------------------------------------
std::unordered_map<uint32_t, std::string> g_names;
void addName(const std::string& n) {
    if (n.empty()) return;
    g_names.emplace(util::joaat(util::lower(n).c_str()), n);
}
void names() {
    if (!g_names.empty()) return;
    static const char* const kBones[] = {
        "skel_root", "skel_pelvis", "skel_spine0", "skel_spine1", "skel_spine2", "skel_spine3", "skel_neck0", "skel_neck1",
        "skel_head", "skel_l_clavicle", "skel_r_clavicle", "skel_l_upperarm", "skel_r_upperarm", "skel_l_forearm",
        "skel_r_forearm", "skel_l_hand", "skel_r_hand", "skel_l_thigh", "skel_r_thigh", "skel_l_calf", "skel_r_calf",
        "skel_l_foot", "skel_r_foot", "skel_tail0", "skel_tail1", "skel_tail2", "skel_tail3", "skel_tail4", "skel_tail5",
        "facial_l_ear1", "facial_l_ear2", "facial_l_ear3", "facial_r_ear1", "facial_r_ear2", "facial_r_ear3", "facial_root",
        "facial_facialroot", "ik_head", "mh_tail", "mh_tail_start", "mh_tail_end", "ph_l_hand", "ph_r_hand"};
    for (const char* b : kBones) addName(b);
    static const char* const kCats[] = {
        "heads", "hair", "beards", "eyes", "teeth", "hats", "masks", "glasses", "earrings", "necklaces", "shirts", "tshirts",
        "coats", "pants", "shoes", "boots", "basetops", "basebottoms", "bodyuppers", "bodylowers", "bodies", "tails",
        "ears", "fur", "coats_closed", "eyebrows", "eyelashes", "nails", "hair_accessories", "headwear", "facialhair"};
    for (const char* c : kCats) addName(c);
    for (const std::string& line : util::readLines(util::dataDir() + L"peds.txt")) {
        std::string s = util::trim(line);
        const size_t sp = s.find_first_of(" \t=,;");
        if (sp != std::string::npos) s = s.substr(0, sp);
        if (!s.empty() && s[0] != '#' && s[0] != '[') addName(s);
    }
    for (const std::string& line : util::readLines(util::dataDir() + L"lab\\memnames.txt")) addName(util::trim(line));
}
std::string nameOf(uint32_t h) {
    const auto it = g_names.find(h);
    return it == g_names.end() ? std::string() : it->second;
}

// ---- roots ----------------------------------------------------------------------------------------------------------
using ModelFn = uint64_t(__fastcall*)(uint64_t, uint32_t*, uint8_t);
int guardedModel(uint64_t key, uint64_t* rec) {
    __try {
        uint32_t n = 0xFFFF;
        *rec = reinterpret_cast<ModelFn>(g_img + 0x000BF810)(key, &n, 1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool modelSigOk() {
    static const uint8_t kSig[] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x85, 0xC9, 0x74, 0x4B, 0x44, 0x8B, 0x15};
    uint8_t b[sizeof kSig];
    return rd(g_img + 0x000BF810, b, sizeof b) && !memcmp(b, kSig, sizeof b);
}

uintptr_t resolve(const std::string& spec, const std::function<Entity(const std::string&)>& entity, std::string* why) {
    std::vector<std::string> parts = util::split(spec, '/');
    if (parts.empty()) { *why = "no root"; return 0; }
    std::string r = util::lower(parts[0]);
    uintptr_t a = 0;
    auto pedOf = [&](const std::string& t) -> uintptr_t {
        const Entity e = entity(t.empty() ? "me" : t);
        if (!e.valid() || !game::exists(e)) { *why = "no such ped: " + t; return 0; }
        const uintptr_t p = uintptr_t(metaped::pedObject(Ped(e)));
        if (!p) *why = "its ped object can't be found";
        return p;
    };
    if (r.rfind("skel:", 0) == 0) {
        const Entity e = entity(r.substr(5).empty() ? "me" : r.substr(5));
        bodyshape::SkelInfo s;
        if (!e.valid() || !bodyshape::skeletonOf(Ped(e), &s)) { *why = "no skeleton for " + r.substr(5); return 0; }
        a = s.obj;
    } else if (r.rfind("model:", 0) == 0) {
        const std::string m = r.substr(6);
        const uint64_t key = (m.size() > 2 && m[0] == '0' && m[1] == 'x') ? strtoull(m.c_str(), nullptr, 16) : util::modelKey(m);
        if (!modelSigOk()) { *why = "the model lookup isn't what 1.0.2.1 has"; return 0; }
        game::loadModel(key, 6000);  // the record is there before; its files only once loaded
        uint64_t rec = 0;
        if (!guardedModel(key, &rec) || !rec) { *why = "no record for " + m; return 0; }
        a = uintptr_t(rec);
    } else if (r.rfind("piece:", 0) == 0) {
        std::string cat = r.substr(6), target = "me";
        const size_t at = cat.find('@');
        if (at != std::string::npos) target = cat.substr(at + 1), cat = cat.substr(0, at);
        const Entity e = entity(target);
        std::vector<metaped::Component> comps;
        std::string w;
        if (!e.valid() || !metaped::look(Ped(e), &comps, &w)) { *why = "the look can't be read: " + w; return 0; }
        for (const metaped::Component& c : comps)
            if (util::lower(metaped::name(c.cat)) == cat || util::fmt("%08x", c.cat) == cat) a = uintptr_t(c.def);
        if (!a) { *why = "nothing in " + cat; return 0; }
        if (!readable(a)) { *why = util::fmt("the definition %llx isn't an address", (unsigned long long)a); return 0; }
    } else if (r.rfind("g+", 0) == 0) {
        a = g_img + uintptr_t(strtoull(r.c_str() + 2, nullptr, 16));
    } else if (r.size() > 2 && r[0] == '0' && r[1] == 'x') {
        a = uintptr_t(strtoull(r.c_str(), nullptr, 16));
    } else {
        a = pedOf(r);
    }
    if (!a) return 0;
    for (size_t i = 1; i < parts.size(); ++i) {
        bool ok = false;
        const uintptr_t off = uintptr_t(strtoull(parts[i].c_str(), nullptr, 16));
        const uintptr_t next = uintptr_t(rq(a + off, &ok));
        if (!ok || !readable(next)) { *why = util::fmt("%s: +%llx doesn't hold a readable pointer", spec.c_str(), (unsigned long long)off); return 0; }
        a = next;
    }
    return a;
}
std::string fileSafe(const std::string& s) {
    std::string o;
    for (char c : s) o += (isalnum(uint8_t(c)) || c == '_' || c == '-') ? c : '_';
    return o.substr(0, 60);
}
std::string g_report;  // everything this session's commands wrote, for memreport
std::wstring labFile(const std::string& name) {
    CreateDirectoryW((util::dataDir() + L"lab").c_str(), nullptr);
    return util::dataDir() + L"lab\\" + std::wstring(name.begin(), name.end());
}

// ---- telling a qword apart ------------------------------------------------------------------------------------------
std::string text(uintptr_t a, size_t max = 48) {  // printable text at a (4 or more characters), or ""
    char b[64] = {};
    if (!rd(a, b, max)) return {};
    size_t n = 0;
    while (n < max && b[n] >= 0x20 && b[n] < 0x7F) ++n;
    return n >= 4 && (n == max || b[n] == 0) ? std::string(b, n) : std::string();
}
std::string describe(uint64_t v, bool* follow) {
    *follow = false;
    std::string d;
    if (v && inImage(uintptr_t(v))) {
        const Section* s = sectionOf(uintptr_t(v));
        d = util::fmt("g+%llX (%s%s)", (unsigned long long)(v - g_img), s ? s->name : "?", s && s->exec ? ", code" : "");
        if (s && !s->exec) {  // a vtable's first entry
            bool ok = false;
            const uint64_t f = rq(uintptr_t(v), &ok);
            if (ok && inImage(uintptr_t(f)) && sectionOf(uintptr_t(f)) && sectionOf(uintptr_t(f))->exec) d += util::fmt(" vtable? [0] g+%llX", (unsigned long long)(f - g_img));
        }
        const std::string t = text(uintptr_t(v));
        if (!t.empty()) d += " \"" + t + "\"";
        return d;
    }
    if (v > 0x10000 && !(v >> 47) && readable(uintptr_t(v))) {
        const std::string t = text(uintptr_t(v));
        if (!t.empty()) return "-> \"" + t + "\"";
        *follow = true;
        return "-> (readable)";
    }
    // not a pointer: inline text, floats, hashes, small numbers
    char c[9] = {};
    memcpy(c, &v, 8);
    bool printable = true;
    for (int i = 0; i < 8; ++i) printable = printable && ((c[i] >= 0x20 && c[i] < 0x7F) || (c[i] == 0 && i >= 4));
    if (printable && c[0]) d = util::fmt("'%s' ", c);
    uint32_t lo = uint32_t(v), hi = uint32_t(v >> 32);
    float flo, fhi;
    memcpy(&flo, &lo, 4), memcpy(&fhi, &hi, 4);
    auto fl = [](float f) { return std::isfinite(f) && std::fabs(f) > 1e-6f && std::fabs(f) < 1e7f; };
    if (fl(flo) || fl(fhi)) d += util::fmt("f(%g, %g) ", flo, fhi);
    const std::string nlo = nameOf(lo), nhi = nameOf(hi);
    if (!nlo.empty()) d += "lo=" + nlo + " ";
    if (!nhi.empty()) d += "hi=" + nhi + " ";
    if (v && v < 0x100000) d += util::fmt("%llu ", (unsigned long long)v);
    else if (lo < 0x100000 && hi < 0x100000 && v) d += util::fmt("u32(%u, %u) ", lo, hi);
    return d;
}

void dumpNode(std::string& out, uintptr_t a, size_t bytes, int depth, int indent, std::set<uintptr_t>& seen, int& nodes) {
    if (!seen.insert(a).second) {
        out += std::string(indent, ' ') + "(seen above)\n";
        return;
    }
    ++nodes;
    for (size_t off = 0; off < bytes; off += 8) {
        bool ok = false;
        const uint64_t v = rq(a + off, &ok);
        if (!ok) {
            out += util::fmt("%s+%03llX  (unreadable from here)\n", std::string(indent, ' ').c_str(), (unsigned long long)off);
            break;
        }
        bool follow = false;
        const std::string d = describe(v, &follow);
        out += util::fmt("%s+%03llX  %016llX  %s\n", std::string(indent, ' ').c_str(), (unsigned long long)off, (unsigned long long)v, d.c_str());
        if (follow && depth > 0 && nodes < 300) dumpNode(out, uintptr_t(v), std::min<size_t>(bytes, 0x100), depth - 1, indent + 4, seen, nodes);
    }
}

// ---- finding ----------------------------------------------------------------------------------------------------------
struct Want {
    int kind = 0;  // 1 u32, 2 u64, 3 float, 4 text, 5 pointer
    uint32_t u32 = 0;
    uint64_t u64 = 0;
    float f = 0;
    std::string s;
};
bool parseWant(const std::string& v, const std::function<Entity(const std::string&)>& entity, Want* w, std::string* why) {
    if (v.rfind("j:", 0) == 0) w->kind = 1, w->u32 = util::joaat(util::lower(v.substr(2)).c_str());
    else if (v.rfind("f:", 0) == 0) w->kind = 3, w->f = float(atof(v.c_str() + 2));
    else if (v.rfind("s:", 0) == 0) w->kind = 4, w->s = v.substr(2);
    else if (v.rfind("p:", 0) == 0) {
        w->kind = 5, w->u64 = resolve(v.substr(2), entity, why);
        if (!w->u64) return false;
    } else {
        const uint64_t n = strtoull(v.c_str(), nullptr, (v.size() > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) ? 16 : 10);
        if (n <= 0xFFFFFFFFull) w->kind = 1, w->u32 = uint32_t(n);
        else w->kind = 2, w->u64 = n;
    }
    return true;
}
struct Node { uintptr_t a; std::string path; int depth; };
void find(uintptr_t root, const std::string& rootName, const Want& w, int maxDepth, size_t bytes, std::vector<std::string>* hits) {
    std::deque<Node> q{{root, rootName, 0}};
    std::set<uintptr_t> seen{root};
    std::vector<uint8_t> buf(bytes);
    int nodes = 0;
    while (!q.empty() && nodes < 20000 && hits->size() < 200) {
        const Node n = q.front();
        q.pop_front();
        ++nodes;
        size_t got = bytes;
        while (got >= 8 && !rd(n.a, buf.data(), got)) got /= 2;  // objects near the end of a mapping
        if (got < 8) continue;
        for (size_t off = 0; off + 4 <= got; off += 4) {
            uint32_t v32;
            memcpy(&v32, &buf[off], 4);
            bool hit = false;
            if (w.kind == 1) hit = v32 == w.u32;
            else if (w.kind == 3) { float f; memcpy(&f, &v32, 4); hit = std::fabs(f - w.f) <= 1e-4f * std::max(1.f, std::fabs(w.f)); }
            else if ((w.kind == 2 || w.kind == 5) && off % 8 == 0 && off + 8 <= got) { uint64_t v; memcpy(&v, &buf[off], 8); hit = v == w.u64; }
            else if (w.kind == 4 && off + w.s.size() <= got) hit = !memcmp(&buf[off], w.s.data(), w.s.size());
            if (hit) hits->push_back(util::fmt("%s +%llX", n.path.c_str(), (unsigned long long)off));
        }
        if (w.kind == 4)  // text a pointer points to
            for (size_t off = 0; off + 8 <= got; off += 8) {
                uint64_t v;
                memcpy(&v, &buf[off], 8);
                if (v > 0x10000 && !(v >> 47) && text(uintptr_t(v), 64).find(w.s) != std::string::npos)
                    hits->push_back(util::fmt("%s/%llX -> \"%s\"", n.path.c_str(), (unsigned long long)off, text(uintptr_t(v), 64).c_str()));
            }
        if (n.depth >= maxDepth) continue;
        for (size_t off = 0; off + 8 <= got; off += 8) {
            uint64_t v;
            memcpy(&v, &buf[off], 8);
            if (v <= 0x10000 || (v >> 47) || inImage(uintptr_t(v)) || seen.count(uintptr_t(v)) || !readable(uintptr_t(v))) continue;
            seen.insert(uintptr_t(v));
            q.push_back({uintptr_t(v), util::fmt("%s/%llX", n.path.c_str(), (unsigned long long)off), n.depth + 1});
        }
    }
    util::log("lab: memfind: %d objects looked at", nodes);
}

// ---- snapshots ------------------------------------------------------------------------------------------------------
struct Snap { std::string root; size_t bytes; int depth; std::map<std::string, uint64_t> values; };
std::map<std::string, Snap> g_snaps;
void walk(uintptr_t a, const std::string& path, size_t bytes, int depth, std::set<uintptr_t>& seen, std::map<std::string, uint64_t>& out) {
    if (!seen.insert(a).second || out.size() > 200000) return;
    for (size_t off = 0; off < bytes; off += 8) {
        bool ok = false;
        const uint64_t v = rq(a + off, &ok);
        if (!ok) break;
        const std::string p = util::fmt("%s+%llX", path.c_str(), (unsigned long long)off);
        out[p] = v;
        if (depth > 0 && v > 0x10000 && !(v >> 47) && !inImage(uintptr_t(v)) && readable(uintptr_t(v)))
            walk(uintptr_t(v), util::fmt("%s/%llX", path.c_str(), (unsigned long long)off), bytes, depth - 1, seen, out);
    }
}
}  // namespace

bool run(const std::vector<std::string>& t, const std::function<Entity(const std::string&)>& entity) {
    const std::string cmd = t.empty() ? std::string() : util::lower(t[0]);
    if (cmd != "mem" && cmd != "memfind" && cmd != "memsnap" && cmd != "memdiff" && cmd != "memreport") return false;
    auto arg = [&](size_t i) { return i < t.size() ? t[i] : std::string(); };
    auto num = [&](size_t i, uint64_t def) { return arg(i).empty() ? def : strtoull(arg(i).c_str(), nullptr, 0); };
    image();
    names();
    std::string why;
    if (cmd == "memreport") {
        if (util::lower(arg(1)) == "delete") {
            Entity e = entity("$ped");
            if (e.valid() && game::exists(e) && e != game::me()) game::deleteEntity(e);
        }
        {  // what fills each of your MetaPed categories (the names piece:CATEGORY takes)
            std::vector<metaped::Component> comps;
            std::string w;
            const Entity me = entity("me");
            if (me.valid() && metaped::look(Ped(me), &comps, &w)) {
                g_report += "# your MetaPed categories (piece:NAME)\n";
                for (const metaped::Component& c : comps)
                    g_report += util::fmt("%s (%08x) = %llx\n", metaped::name(c.cat).c_str(), c.cat, (unsigned long long)c.def);
                g_report += "\n";
            } else {
                g_report += "# your MetaPed categories: " + w + "\n\n";
            }
        }
        const std::wstring f = labFile("memlab_report.txt");
        util::writeFile(f, util::fmt("# Kerosene memory lab report (game image %llX)\n\n", (unsigned long long)g_img) + g_report);
        g_report.clear();
        util::notify("Research data saved: Kerosene\\lab\\memlab_report.txt (send it with ViceHook.log)");
        util::log("lab: memreport: %s", util::toUtf8(f).c_str());
        return true;
    }
    if (cmd == "mem") {
        const std::string root = arg(1).empty() ? "me" : arg(1);
        const uintptr_t a = resolve(root, entity, &why);
        if (!a) { util::log("lab: mem %s: %s", root.c_str(), why.c_str()), g_report += util::fmt("# mem %s: %s\n\n", root.c_str(), why.c_str()); return true; }
        std::string out = util::fmt("# mem %s at %llX (game image %llX)\n", root.c_str(), (unsigned long long)a, (unsigned long long)g_img);
        std::set<uintptr_t> seen;
        int nodes = 0;
        dumpNode(out, a, size_t(num(2, 0x200)), int(num(3, 1)), 0, seen, nodes);
        const std::wstring f = labFile("mem_" + fileSafe(root) + ".txt");
        util::writeFile(f, out), g_report += out + "\n";
        util::log("lab: mem %s at %llX: %d objects, %s", root.c_str(), (unsigned long long)a, nodes, util::toUtf8(f).c_str());
    } else if (cmd == "memfind") {
        const std::string root = arg(1).empty() ? "me" : arg(1);
        const uintptr_t a = resolve(root, entity, &why);
        Want w;
        if (!a || arg(2).empty() || !parseWant(arg(2), entity, &w, &why)) {
            util::log("lab: memfind %s %s: %s", root.c_str(), arg(2).c_str(), why.empty() ? "usage: memfind ROOT VALUE [DEPTH] [BYTES]" : why.c_str());
            g_report += util::fmt("# memfind %s %s: %s\n\n", root.c_str(), arg(2).c_str(), why.c_str());
            return true;
        }
        std::vector<std::string> hits;
        find(a, root, w, int(num(3, 3)), size_t(num(4, 0x400)), &hits);
        std::string out = util::fmt("# memfind %s %s: %zu places (paths: /OFF follows the pointer at +OFF)\n", root.c_str(), arg(2).c_str(), hits.size());
        for (const std::string& h : hits) out += h + "\n";
        const std::wstring f = labFile("memfind_" + fileSafe(root + "_" + arg(2)) + ".txt");
        util::writeFile(f, out), g_report += out + "\n";
        util::log("lab: memfind %s %s: %zu places, %s", root.c_str(), arg(2).c_str(), hits.size(), util::toUtf8(f).c_str());
        for (size_t i = 0; i < hits.size() && i < 10; ++i) util::log("lab:   %s", hits[i].c_str());
    } else if (cmd == "memsnap") {
        const std::string name = arg(1), root = arg(2).empty() ? "me" : arg(2);
        const uintptr_t a = name.empty() ? 0 : resolve(root, entity, &why);
        if (!a) { util::log("lab: memsnap %s %s: %s", name.c_str(), root.c_str(), name.empty() ? "usage: memsnap NAME ROOT [BYTES] [DEPTH]" : why.c_str()); return true; }
        Snap s{root, size_t(num(3, 0x400)), int(num(4, 2)), {}};
        std::set<uintptr_t> seen;
        walk(a, root, s.bytes, s.depth, seen, s.values);
        util::log("lab: memsnap %s: %zu values under %s", name.c_str(), s.values.size(), root.c_str());
        g_report += util::fmt("# memsnap %s: %zu values under %s\n\n", name.c_str(), s.values.size(), root.c_str());
        g_snaps[name] = std::move(s);
    } else {
        const auto it = g_snaps.find(arg(1));
        if (it == g_snaps.end()) { util::log("lab: memdiff %s: no such snapshot (memsnap it first)", arg(1).c_str()); return true; }
        const Snap& s = it->second;
        const uintptr_t a = resolve(s.root, entity, &why);
        if (!a) { util::log("lab: memdiff %s: %s", arg(1).c_str(), why.c_str()); return true; }
        std::map<std::string, uint64_t> now;
        std::set<uintptr_t> seen;
        walk(a, s.root, s.bytes, s.depth, seen, now);
        std::string out = util::fmt("# memdiff %s (%s): path  before -> now\n", arg(1).c_str(), s.root.c_str());
        int changed = 0, gone = 0, added = 0;
        for (const auto& [p, v] : s.values) {
            const auto n = now.find(p);
            if (n == now.end()) { ++gone; continue; }
            if (n->second != v) {
                bool f1, f2;
                out += util::fmt("%s  %016llX -> %016llX  %s\n", p.c_str(), (unsigned long long)v, (unsigned long long)n->second,
                                 describe(n->second, &f1).c_str());
                (void)f2;
                ++changed;
            }
        }
        for (const auto& [p, v] : now) if (!s.values.count(p)) ++added;
        out += util::fmt("# %d changed, %d paths gone, %d new\n", changed, gone, added);
        const std::wstring f = labFile("memdiff_" + fileSafe(arg(1)) + ".txt");
        util::writeFile(f, out), g_report += out + "\n";
        util::log("lab: memdiff %s: %d changed, %d paths gone, %d new: %s", arg(1).c_str(), changed, gone, added, util::toUtf8(f).c_str());
    }
    return true;
}
}  // namespace memlab
#endif
