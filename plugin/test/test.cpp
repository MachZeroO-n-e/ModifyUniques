// Runs the real plugin against a stand-in for VISE and a simulated game (item tables, one inventory).
#include <vise.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

struct Named { uint32_t hash; const char* name; };
struct Gun { const char* name; uint32_t weapon, bodySlot, standard, partSlot; Named parts[2]; Named uniques[10]; };
const Gun kGuns[] = {
#include "../src/guns.inc"
};
constexpr int N = int(sizeof(kGuns) / sizeof(kGuns[0]));

int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; std::printf("  FAILED line %d: %s\n", __LINE__, #x); } } while (0)

// ---- the simulated game
uint8_t* image; std::string build = "1.0.2.1", lastTold; std::vector<std::string> logs;
struct ItemRow { uint32_t w[26]; }; struct TypeRow { uint32_t w[14]; };
struct SlotRow { uint32_t slot, a, b; };
struct PathRow { uint32_t w[8]; }; struct Pair { uint32_t a, b; };  // PathRow: +0 key, +0x10 ->, +0x18 count
PathRow* places; PathRow* paths; uint16_t nPlaces, nPaths; std::vector<Pair*> steps; Pair* stepMem;
uint8_t* manager; ItemRow* items; TypeRow* types; uint16_t nItems, nTypes; std::vector<SlotRow*> keep;
uint32_t stdType(int g) { return 0x10000000u + g; } uint32_t uniType(int g) { return 0x20000000u + g; }
constexpr int kStepsPerPath = 3;
void put64(void* p, const void* v) { memcpy(p, &v, 8); }
void buildTables() {  // also used to "load them again" at another address
    std::map<uint32_t, uint32_t> m; std::map<uint32_t, TypeRow> t;
    for (int g = 0; g < N; ++g) {
        m[kGuns[g].standard] = stdType(g);
        for (auto& u : kGuns[g].uniques) if (u.hash) m[u.hash] = uniType(g);
        m[kGuns[g].weapon] = 0x60000000u; t[0x60000000u].w[0] = 0x60000000u;
        auto* has = new SlotRow[4]{{0x111, 1, ~0u}, {0x222, 1, ~0u}, {kGuns[g].partSlot, 1, ~0u}, {0x333, 1, ~0u}};
        auto* fits = new SlotRow[1]{{kGuns[g].bodySlot, 0, 0}};
        TypeRow a{}, b{};
        a.w[0] = stdType(g); put64(&a.w[6], has); a.w[8] = 4 | 4 << 16; put64(&a.w[10], fits); a.w[12] = 1 | 1 << 16;
        b.w[0] = uniType(g); put64(&b.w[10], fits); b.w[12] = 1 | 1 << 16;
        t[a.w[0]] = a; t[b.w[0]] = b;
    }
    // each silencer: character > gun > standard body > slot, once per gun it fits, with a path of another gun among them
    std::map<uint32_t, std::vector<int>> parts; for (int g = 0; g < N; ++g) for (auto& p : kGuns[g].parts) if (p.hash) parts[p.hash].push_back(g);
    std::map<uint32_t, PathRow> pl, pa; stepMem = (Pair*)VirtualAlloc(nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); steps.clear(); uint32_t id = 0;
    for (auto& [part, guns] : parts) {
        const uint32_t type = 0x30000000u + id; m[part] = type; auto* list = new uint32_t[guns.size() + 1]; int n = 0;
        auto path = [&](Pair a, Pair b) { Pair* s = stepMem + steps.size() * kStepsPerPath; s[0] = {0x4F31C2D3, 0x7A78C04D}; s[1] = a; s[2] = b; steps.push_back(s);
            PathRow r{}; r.w[0] = 0x50000000u + uint32_t(steps.size()); put64(&r.w[4], s); r.w[6] = kStepsPerPath; pa[r.w[0]] = r; list[n++] = r.w[0]; };
        path({0xBAD, 0xBAD}, {0xBAD, 0xBAD}); for (int g : guns) path({kGuns[g].weapon, kGuns[g].bodySlot}, {kGuns[g].standard, kGuns[g].partSlot});
        PathRow l{}; l.w[0] = 0x40000000u + id; put64(&l.w[4], list); l.w[6] = n; pl[l.w[0]] = l;
        TypeRow a{}; a.w[0] = type; put64(&a.w[2], new Pair[2]{{0x123, 0x456}, {0xE4DF46D5, l.w[0]}}); a.w[4] = 2; t[type] = a; ++id;
    }
    places = new PathRow[pl.size()]; paths = new PathRow[pa.size()]; nPlaces = nPaths = 0; for (auto& [k, v] : pl) places[nPlaces++] = v; for (auto& [k, v] : pa) paths[nPaths++] = v;
    put64(manager + 0xB0, places); memcpy(manager + 0xB8, &nPlaces, 2); put64(manager + 0x98, paths); memcpy(manager + 0xA0, &nPaths, 2);
    items = (ItemRow*)VirtualAlloc(nullptr, sizeof(ItemRow) * m.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    types = (TypeRow*)VirtualAlloc(nullptr, sizeof(TypeRow) * t.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    nItems = nTypes = 0;
    for (auto& [k, v] : m) { auto& r = items[nItems++]; r.w[0] = k; r.w[4] = k; r.w[5] = v; r.w[6] = v == 0x60000000u ? 0xE68A4A98u : 0xC38FD3EFu; }
    for (auto& [k, v] : t) types[nTypes++] = v;
    for (int i = 0; i < nItems; ++i) for (int k = 0; k < nTypes; ++k) if (types[k].w[0] == items[i].w[5]) put64(&items[i].w[2], &types[k]);
    put64(manager + 0x58, items); memcpy(manager + 0x60, &nItems, 2); memcpy(manager + 0x62, &nItems, 2); put64(manager + 8, types); memcpy(manager + 0x10, &nTypes, 2);
}
uint32_t typeOf(uint32_t item) { for (int i = 0; i < nItems; ++i) if (items[i].w[4] == item) return items[i].w[5]; return 0; }
TypeRow* pointed(uint32_t item) { for (int i = 0; i < nItems; ++i) if (items[i].w[4] == item) { TypeRow* p; memcpy(&p, &items[i].w[2], 8); return p; } return nullptr; }
bool agree() { for (int i = 0; i < nItems; ++i) if (pointed(items[i].w[4])->w[0] != items[i].w[5]) return false; return true; }  // number and pointer
int foreignSteps() { int n = 0; for (auto* s : steps) { bool ok = s[2].a == 0xBAD; for (auto& g : kGuns) ok |= s[2].a == g.standard && s[1].a == g.weapon; n += !ok; } return n; }
// what the game's search does: walk each path of the part by item and slot; the last body's type (by pointer) must have the slot
bool canGo(uint32_t part, uint32_t gun, uint32_t gunSlot, uint32_t body, uint32_t slot) {
    TypeRow* p = pointed(part); Pair* q; memcpy(&q, &p->w[2], 8); uint32_t key = 0; for (uint32_t i = 0; i < p->w[4]; ++i) if (q[i].a == 0xE4DF46D5) key = q[i].b;
    for (int i = 0; i < nPlaces; ++i) if (places[i].w[0] == key) { uint32_t* l; memcpy(&l, &places[i].w[4], 8);
        for (uint32_t k = 0; k < places[i].w[6]; ++k) for (int n = 0; n < nPaths; ++n) if (paths[n].w[0] == l[k]) { Pair* s; memcpy(&s, &paths[n].w[4], 8); if (uint64_t(s) == 0x99999000 || paths[n].w[6] != kStepsPerPath) continue;
            if (s[1].a != gun || s[1].b != gunSlot || s[2].a != body || s[2].b != slot) continue;
            TypeRow* b = pointed(body); SlotRow* has; memcpy(&has, &b->w[6], 8); for (uint32_t h = 0; h < (b->w[8] & 0xFFFF); ++h) if (has[h].slot == slot) return true; } }
    return false;
}
int changed() { int n = 0; for (int g = 0; g < N; ++g) for (auto& u : kGuns[g].uniques) if (u.hash && typeOf(u.hash) != uniType(g)) ++n; return n; }
bool otherBytesSame(const std::vector<ItemRow>& was) {
    for (int i = 0; i < nItems; ++i) for (int k = 0; k < 26; ++k) if (k != 5 && k != 2 && k != 3 && was[i].w[k] != items[i].w[k]) return false;
    return true;
}

struct Inv { uint64_t id; uint32_t item, slot; bool on; uint64_t parent; };
std::vector<Inv> inv; uint64_t nextId = 100;  // 1 is the character, 2 the root, 3 the wardrobe, 5 the weapon locker
 uint64_t held; bool inGame = true; int redraws, adds; bool refuse, never, equipFails;
Inv* byId(uint64_t id) { for (auto& i : inv) if (i.id == id) return &i; return nullptr; }
uint64_t give(uint32_t item, uint32_t slot, bool on, uint64_t parent) { inv.push_back({++nextId, item, slot, on, parent}); return nextId; }
// the gun you see: a unique body's own list goes on it and nothing else; without a list, whatever was asked for
std::vector<uint32_t> seen; int puts_; bool deaf;  // deaf: the game never puts a silencer on
struct Comp { uint64_t w[16]; }; uint8_t* pool; std::map<uint32_t, uint32_t> comps; uint32_t poolEnd;
struct Lst { uint32_t room, count; uint32_t* first; };
Lst* lst(uint32_t h) { auto i = comps.find(h); if (i == comps.end()) return nullptr; uint64_t* c = (uint64_t*)(pool + i->second); if (!c[6]) return nullptr; auto** data = (uint64_t**)c[6]; return (Lst*)(data[2][2] + 0x28); }
constexpr uint32_t kChrome = 0x38065D83, kPiece = 0xC892777A;  // the Chromium W-10 and the silencer in its own list
uint32_t plain(uint32_t h, int i) { return h == kChrome && i == 1 ? kPiece : h * 31 + i; }
void buildComps() {
    poolEnd = 0x100; comps.clear(); memset(pool, 0, 0x40000); std::vector<uint32_t> order;
    auto comp = [&](uint32_t h, bool list) { uint8_t* c = pool + poolEnd; uint64_t* q = (uint64_t*)c; auto* base = new uint32_t[4]{0, 0, 0, h ^ 0x77}; put64(&q[2], base); c[0x19] = 2; memcpy(c + 0x20, &h, 4);
        if (list) { auto* tab = new uint8_t[40]{}; tab[30] = 2; tab[31] = 1; uint32_t kinds = 20; memcpy(c + 0x3C, &kinds, 4); put64(&q[8], tab); auto* x = new uint64_t[8]{}; auto* l = (Lst*)(x + 5);
            *l = {3, 3, new uint32_t[3]{plain(h, 0), plain(h, 1), plain(h, 2)}}; auto* e = new uint64_t[4]{}; put64(&e[2], x); auto** data = new uint64_t*[3]{nullptr, nullptr, e}; put64(&q[6], data); }
        comps[h] = poolEnd; order.push_back(poolEnd); poolEnd += sizeof(Comp); };
    for (auto& g : kGuns) { if (!comps.count(g.standard)) comp(g.standard, false); for (auto& u : g.uniques) if (u.hash && !comps.count(u.hash)) comp(u.hash, true); for (auto& p : g.parts) if (p.hash && !comps.count(p.hash)) comp(p.hash, false); }
    static uint8_t mgr[0x40]; auto* o = new uint32_t[order.size()]; std::copy(order.begin(), order.end(), o); uint32_t n = uint32_t(order.size()); memcpy(mgr + 0x14, &n, 4); put64(mgr + 0x18, o);
    put64(image + 0x0A922F88, mgr); put64(image + 0x0AB83EC0, pool);
}
bool listsPlain() { for (auto& g : kGuns) for (auto& u : g.uniques) if (u.hash) { Lst* l = lst(u.hash); if (l && !(l->room == 3 && l->count == 3 && l->first[0] == plain(u.hash, 0))) return false; } return true; }
void dressGun() { seen.clear(); for (auto& i : inv) if (i.on && i.parent == held) { if (Lst* l = lst(i.item)) { if (uint64_t(l->first) == 0x99999000 || l->count > 10) return; for (uint32_t k = 0; k < l->count; ++k) if (!(deaf && k == 3)) seen.push_back(l->first[k]); return; } } }
bool has(uint32_t h) { return std::count(seen.begin(), seen.end(), h) == 1; }
int silencers() { int n = 0; for (auto& g : kGuns) if (byId(held) && g.weapon == byId(held)->item) for (auto& p : g.parts) if (p.hash) n += has(p.hash); return n; }
int kids(uint64_t id) { int n = 0; for (auto& i : inv) n += i.parent == id; return n; }
void rec(const Inv& i, void* out) {
    CHECK((uintptr_t(out) & 15) == 0);
    auto* b = (uint8_t*)out; memset(b, 0, 64); memcpy(b, &i.id, 8); memcpy(b + 0x10, &i.item, 4); memcpy(b + 0x14, &i.parent, 8);
    memcpy(b + 0x24, &i.slot, 4); b[0x28] = i.on; int k = kids(i.id); memcpy(b + 0x38, &k, 4);
}
int simAdd(int in, uint32_t item, const uint64_t* parent, uint32_t slot) {
    ++adds; CHECK(in == 77);
    Inv* p = byId(parent[0]); CHECK(p);
    Inv* gun = p ? byId(p->parent) : nullptr;
    if (!gun || !canGo(item, gun->item, p->slot, p->item, slot)) return 2;
    CHECK(foreignSteps() > 0);  // the steps name the unique body only now
    if (refuse) return 1;
    if (!never) give(item, slot, false, p->id);
    return 0;
}
void people() { inv.clear(); inv.push_back({2, 0x48C58E62, 0, false, 0}); inv.push_back({1, 0x4F31C2D3, 0xD07C7F8D, true, 2}); inv.push_back({3, 0x350BCC77, 0x3DABBFA7, true, 1}); inv.push_back({5, 0x7A2BBA25, 0x5FF915FB, true, 1}); inv.push_back({7, 0x28B9713F, 9, true, 3}); }
uint32_t whoAmI = 0x072B3FF4;
void setGun(int g, uint32_t body, bool alsoStandard) {
    people(); held = give(kGuns[g].weapon, 0x7A78C04D, true, 5);
    if (body != kGuns[g].standard) give(kGuns[g].standard, kGuns[g].bodySlot, alsoStandard, held);
    give(body, kGuns[g].bodySlot, true, held);
}
std::string fittedParts() { std::string s; for (auto& i : inv) if (i.on) for (auto& g : kGuns) if (byId(held)->item == g.weapon) for (auto& p : g.parts) if (p.hash && p.hash == i.item) { s += p.name; CHECK(byId(i.parent) && byId(i.parent)->on); } return s; }

// ---- the stand-in for VISE
void* mainFiber; void* pluginFiber; vise_script_fn scriptFn; vise_key_fn keyFn; bool scriptDone; int menuOpen;
void VISE_CALL hLog(void*, vise_log_level_t, vise_str_view_t m) { logs.emplace_back(m.data, m.len); }
vise_status_t VISE_CALL hTarget(void*, vise_target_image_info_v1* o) { o->base_address = uint64_t(image); o->image_size = 0x0B06D000; o->build = {build.data(), build.size()}; return VISE_OK; }
vise_status_t VISE_CALL hScript(void*, vise_script_fn f, void*, vise_handle_t* h) { scriptFn = f; h->id = 1; return VISE_OK; }
vise_status_t VISE_CALL hUnscript(void*, vise_handle_t) { return VISE_OK; }
vise_status_t VISE_CALL hKey(void*, vise_key_fn f, void*, vise_handle_t* h) { keyFn = f; h->id = 2; return VISE_OK; }
vise_status_t VISE_CALL hUnkey(void*, vise_handle_t) { return VISE_OK; }
vise_status_t VISE_CALL hWait(void*, double) { SwitchToFiber(mainFiber); return VISE_OK; }
vise_status_t VISE_CALL hMenu(void*, int32_t* o) { *o = menuOpen; return VISE_OK; }
vise_status_t VISE_CALL hName(void*, vise_str_view_t n, uint64_t* o) { CHECK(std::string(n.data, n.len) == "VISE::_SHOW_SUBTITLE"); *o = 5; return VISE_OK; }
vise_status_t VISE_CALL hNative(void*, uint64_t hash, vise_native_ctx_v1* c) {
    CHECK(c->size == sizeof(*c));
    auto ptr = [&](int i) { return (void*)c->args[i]; };
    switch (hash) {
    case 5: CHECK(c->arg_count == 2); lastTold = (char*)ptr(0); CHECK(lastTold.find("silencer") == std::string::npos); break;  // one word on screen: the game's own, suppressor
    case 0x6471F11FF69D8A77ull: if (inGame) c->returns[0] = 0xAA, c->returns[1] = 0xBB; break;
    case 0x5C09919CEC2DCB5Dull: CHECK(c->arg_count == 2 && c->args[1] == 0xBB); c->returns[0] = 77; break;
    case 0xC498B5E24B6DE1D7ull: CHECK(c->arg_count == 3); if (held) memcpy(ptr(2), &held, 8); c->returns[0] = held != 0; break;
    case 0xE7A37576779202C1ull: { CHECK(c->arg_count == 5 && *(uint64_t*)ptr(1) == 0); bool ok = false; for (auto& i : inv) if (i.item == uint32_t(c->args[2]) && i.slot == uint32_t(c->args[3])) memcpy(ptr(4), &i.id, 8), ok = true; c->returns[0] = ok; break; }
    case 0x6BB683FC651CCE47ull: CHECK(c->arg_count == 1 && c->args[0] == 0); c->returns[0] = whoAmI; break;
    case 0x3B546F7668FF1710ull: { CHECK(c->arg_count == 4); auto* i = byId(*(uint64_t*)ptr(1)); if (i) rec(*i, ptr(2)); c->returns[0] = i != nullptr; break; }
    case 0xD4C7C4BB3265B7A0ull: { CHECK(c->arg_count == 4); uint64_t p = *(uint64_t*)ptr(1); int n = int(c->args[2]); c->returns[0] = 0;
        for (auto& i : inv) if (i.parent == p && n-- == 0) { rec(i, ptr(3)); c->returns[0] = 1; break; } break; }
    case 0x7AD89F2F8CBCEE1Dull: { CHECK(c->arg_count == 4); auto* i = byId(*(uint64_t*)ptr(1)); CHECK(i); if (i && !equipFails) i->on = c->args[2] != 0; break; }
    case 0xAB6883F352096D4Dull: CHECK(c->arg_count == 8); ++redraws; dressGun(); break;
    case 0x650F4A03C4C6F56Cull: CHECK(c->arg_count == 3 && c->args[2] == 0); c->returns[0] = 0x0B1; c->returns[1] = 0x0B2; break;
    case 0x0BBE7D0D80981DB3ull: CHECK(c->arg_count == 3 && c->args[0] == 0x0B1 && c->args[1] == 0x0B2); c->returns[0] = std::count(seen.begin(), seen.end(), uint32_t(c->args[2])) != 0; break;
    case 0x272EFAD142263DCAull: CHECK(c->arg_count == 2); c->returns[0] = silencers() != 0 || has(kPiece); break;
    case 0x7EB4D8252084C7E1ull: { CHECK(c->arg_count == 3 && c->args[0] == 0x0B1); auto* l = (uint32_t*)ptr(2); CHECK((uintptr_t(l) & 15) == 0 && l[2] == 1 && l[3] == 0 && l[4] == 4); ++puts_; dressGun(); c->returns[0] = 1; break; }
    case 0x097C22FBD51D88D4ull: CHECK(c->arg_count == 3); seen.erase(std::remove(seen.begin(), seen.end(), uint32_t(c->args[2])), seen.end()); break;
    default: CHECK(!"unknown native");
    }
    return VISE_OK;
}
vise_host_api_v1 host{};
void CALLBACK fiber(void*) { scriptFn(nullptr); scriptDone = true; for (;;) SwitchToFiber(mainFiber); }

HMODULE dll; std::wstring dllPath, txtPath;
using AddFn = int (*)(int, uint32_t, const uint64_t*, uint32_t);
bool start(bool realAdd = false) {
    dll = LoadLibraryW(dllPath.c_str()); if (!dll) { std::printf("can't load the plugin %lu\n", GetLastError()); exit(2); }
    scriptDone = false; logs.clear(); vise_plugin_info_v1 info{};
    auto s = ((vise_plugin_entry_fn)GetProcAddress(dll, "vise_plugin_init"))(&host, &info);
    if (s != VISE_OK) { FreeLibrary(dll); return false; }
    CHECK(info.size == sizeof(info) && info.abi_minor <= host.abi_minor);
    if (!realAdd) ((void (*)(AddFn))GetProcAddress(dll, "modifyuniques_test_add"))(simAdd);
    pluginFiber = CreateFiber(1 << 20, fiber, nullptr); return true;
}
void run(int ticks) { while (ticks--) SwitchToFiber(pluginFiber); }
void settle() { run(1); Sleep(60); run(1); Sleep(60); run(1); }  // past the 100 ms retry
void press(uint32_t mods = 0, uint32_t vk = VK_F11) { lastTold.clear(); keyFn(nullptr, vk, 1, mods); keyFn(nullptr, vk, 0, 0); run(400); }
void stop() { ((vise_plugin_shutdown_fn)GetProcAddress(dll, "vise_plugin_shutdown"))(&host); run(3); CHECK(scriptDone); DeleteFiber(pluginFiber); FreeLibrary(dll); }
bool fileThere() { return GetFileAttributesW(txtPath.c_str()) != INVALID_FILE_ATTRIBUTES; }
void fresh() { inGame = true; DeleteFileW(txtPath.c_str()); buildTables(); refuse = never = equipFails = false; adds = redraws = 0; menuOpen = 0; seen.clear(); puts_ = 0; deaf = false; buildComps(); }

// test.exe <plugin> [part]: parts 1 to 6 don't depend on each other and can run at once, each with a folder of its own.
int wmain(int n_, wchar_t** v) {
    const int only = n_ > 2 ? _wtoi(v[2]) : 0; auto part_ = [&](int k) { return !only || only == k; };
    setvbuf(stdout, nullptr, _IONBF, 0);
    wchar_t full[1024]; GetFullPathNameW(v[1], 1024, full, nullptr); dllPath = full;
    txtPath = dllPath.substr(0, dllPath.find_last_of(L"\\/") + 1) + L"ModifyUniques.txt";
    image = (uint8_t*)VirtualAlloc(nullptr, 0x0B06D000, MEM_RESERVE, PAGE_READWRITE);
    VirtualAlloc(image + 0x0AB56000, 0x1000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(image + 0x0A922000, 0x1000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(image + 0x0ABB7000, 0x3000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(image + 0x00B44000, 0x2000, MEM_COMMIT, PAGE_READWRITE);
    VirtualAlloc(image + 0x0AB83000, 0x1000, MEM_COMMIT, PAGE_READWRITE); pool = (uint8_t*)VirtualAlloc(nullptr, 0x40000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    manager = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); put64(image + 0x0ABB75A0, manager);
    host.size = sizeof(host); host.abi_major = VISE_ABI_MAJOR; host.abi_minor = VISE_ABI_MINOR;
    host.log = hLog; host.target_image = hTarget; host.register_script = hScript; host.unregister_script = hUnscript; host.register_key = hKey;
    host.unregister_key = hUnkey; host.script_wait = hWait; host.is_menu_open = hMenu; host.resolve_native_name = hName; host.invoke_native = hNative;
    mainFiber = ConvertThreadToFiber(nullptr);

    if (part_(1)) {
    std::puts("1 every supported unique gets the slots at the start, without F11 and without a file"); fresh(); CHECK(changed() == 0); CHECK(start()); settle(); CHECK(changed() == 99 && agree()); CHECK(!fileThere());
    std::puts("2 wrong gun, standard look, menu open, other key, held key, nothing held");
    held = 0; press(); CHECK(lastTold.find("Hold") == 0);
    setGun(0, kGuns[0].standard, false); press(); CHECK(lastTold.find("standard look") != std::string::npos);
    setGun(0, kGuns[0].uniques[0].hash, true); press(); CHECK(lastTold.find("standard look") != std::string::npos);
    inv.clear(); held = give(0xDEAD, 1, true, 1); press(); CHECK(lastTold.find("no unique") != std::string::npos);
    setGun(0, kGuns[0].uniques[0].hash, false); menuOpen = 1; press(); CHECK(lastTold.empty()); menuOpen = 0;
    press(0, VK_F10); CHECK(lastTold.empty()); press(VISE_KEY_MOD_REPEAT); CHECK(lastTold.empty());
    CHECK(!fileThere() && adds == 0 && redraws == 0 && listsPlain());
    std::puts("3 every one of the 99 uniques: through its silencers and off again");
    stop(); buildTables();
    buildComps(); CHECK(start()); settle(); CHECK(changed() == 99); int uniques = 0;
    for (int g = 0; g < N; ++g) for (auto& u : kGuns[g].uniques) if (u.hash) {
        ++uniques; std::vector<ItemRow> was(items, items + nItems); setGun(g, u.hash, false); adds = 0;
        int n = kGuns[g].parts[1].hash ? 2 : 1; const size_t c = u.hash == kChrome;
        for (int round = 0; round < 2; ++round) { if (c) { press(); CHECK(fittedParts().empty() && seen.size() == 2 && !has(kPiece)); } for (int i = 0; i < n; ++i) { press(); CHECK(fittedParts() == kGuns[g].parts[i].name); CHECK(has(kGuns[g].parts[i].hash) && silencers() == 1 && seen.size() == 4 - c && !has(kPiece) && lastTold.find("not on the gun") == std::string::npos); } press(); CHECK(fittedParts().empty() && silencers() == 0 && seen.size() == 3 && listsPlain()); }
        CHECK(adds == n); CHECK(typeOf(u.hash) == stdType(g)); CHECK(typeOf(kGuns[g].standard) == stdType(g)); CHECK(otherBytesSame(was)); CHECK(agree()); CHECK(foreignSteps() == 0); CHECK(canGo(kGuns[g].parts[0].hash, kGuns[g].weapon, kGuns[g].bodySlot, kGuns[g].standard, kGuns[g].partSlot));
    }
    CHECK(uniques == 99 && changed() == 99); stop();
    std::puts("4 the slots at every start, also before the character is there");
    fresh(); CHECK(start()); settle(); setGun(3, kGuns[3].uniques[0].hash, false); press(); CHECK(fittedParts() == kGuns[3].parts[0].name); const int mine = 99;
    CHECK(changed() == mine); while (!fittedParts().empty()) press(); stop(); buildTables(); CHECK(changed() == 0); inGame = false; CHECK(start()); settle(); CHECK(changed() == mine);
    inGame = true; press(); CHECK(fittedParts() == kGuns[3].parts[0].name); stop(); buildTables(); inGame = false; CHECK(start()); settle(); inGame = true; CHECK(changed() == mine);
    CHECK(!fittedParts().empty()); std::puts("5 the game loads its item list again"); buildTables(); Sleep(100); CHECK(changed() == mine);
    press(); press(); CHECK(fittedParts().empty()); stop();
    std::puts("5b the slots are there before VISE runs any plugin code, however late the item list comes");
    { fresh(); put64(manager + 0x58, nullptr); CHECK(start()); Sleep(150); CHECK(changed() == 0);
      put64(manager + 0x58, items); Sleep(50); CHECK(changed() == mine);  // no run(): the script hasn't had a tick
      settle(); bool said = false; for (auto& l : logs) said |= l.find("before the character was there") != std::string::npos; CHECK(said); stop(); }
    std::puts("5c odd item memory: a pointer that isn't the named type, no places, no path for this gun, damaged lists, read-only steps");
    { const uint32_t u = kGuns[0].uniques[0].hash; auto row = [&] { for (int i = 0; ; ++i) if (items[i].w[4] == u) return &items[i]; };
      auto logged = [](const char* s) { for (auto& l : logs) if (l.find(s) != std::string::npos) return true; return false; };
      fresh(); put64(&row()->w[2], pointed(kGuns[1].standard)); CHECK(start()); settle(); setGun(0, u, false); press();
      CHECK(typeOf(u) == uniType(0) && pointed(u) == pointed(kGuns[1].standard)); CHECK(lastTold.find("couldn't be added") != std::string::npos); stop();
      fresh(); CHECK(start()); settle(); setGun(0, u, false); uint16_t zero = 0; memcpy(manager + 0xB8, &zero, 2); press(); CHECK(logged("no list of places")); CHECK(lastTold.find("didn't take") != std::string::npos);
      memcpy(manager + 0xB8, &nPlaces, 2); PathRow* good = paths; put64(manager + 0x98, (void*)0x12345678); press(); CHECK(fittedParts().empty()); put64(manager + 0x98, good);
      std::vector<PathRow> was(paths, paths + nPaths); for (int i = 0; i < nPaths; ++i) put64(&paths[i].w[4], (void*)0x99999000); logs.clear();
      press(); CHECK(fittedParts().empty()); for (int i = 0; i < nPaths; ++i) paths[i].w[6] = 17; press(); CHECK(fittedParts().empty()); std::copy(was.begin(), was.end(), paths);
      DWORD o; VirtualProtect(stepMem, 0x10000, PAGE_READONLY, &o); press(); CHECK(fittedParts().empty()); CHECK(foreignSteps() == 0); VirtualProtect(stepMem, 0x10000, PAGE_READWRITE, &o);
      press(); CHECK(fittedParts() == kGuns[0].parts[0].name); CHECK(foreignSteps() == 0 && agree()); stop();
      fresh(); CHECK(start()); settle(); setGun(0, u, false); never = true; keyFn(nullptr, VK_F11, 1, 0); run(12); CHECK(foreignSteps() == 1); ((vise_plugin_shutdown_fn)GetProcAddress(dll, "vise_plugin_shutdown"))(&host); DeleteFiber(pluginFiber); FreeLibrary(dll); CHECK(foreignSteps() == 0); }  // unloaded while waiting
    }
    if (part_(2)) {
    std::puts("5d the gun you see: silencer on and off, after a restart, another gun, never on, no list, damaged or read-only list, unloading");
    { const uint32_t part = kGuns[0].parts[0].hash, u = kGuns[0].uniques[0].hash; fresh(); CHECK(start()); settle(); setGun(0, u, false); press(); CHECK(has(part) && puts_ == 0); dressGun(); CHECK(has(part));  // the game makes the gun anew
      auto tick = [&] { for (int i = 0; i < 2; ++i) { Sleep(510); run(3); } }; tick(); CHECK(puts_ == 0 && has(part));
      stop(); CHECK(listsPlain()); buildTables(); dressGun(); CHECK(!has(part)); CHECK(start()); settle(); tick(); CHECK(has(part) && puts_ == 1);  // fitted in the save: shown without F11
      const uint64_t gun = held; held = give(0xDEAD, 1, true, 1); tick(); CHECK(puts_ == 1); held = gun; tick(); CHECK(puts_ == 1);
      while (!fittedParts().empty()) press(); tick(); CHECK(listsPlain() && silencers() == 0); stop();
      auto logged = [](const char* w) { for (auto& l : logs) if (l.find(w) != std::string::npos) return true; return false; };
      auto hidden = [&] { return fittedParts() == kGuns[0].parts[0].name && lastTold.find("not on the gun you see") != std::string::npos; };
      fresh(); deaf = true; CHECK(start()); settle(); setGun(0, u, false); press(); CHECK(hidden()); const int asked = puts_; for (int i = 0; i < 4; ++i) tick(); CHECK(puts_ <= asked + 3); stop(); CHECK(listsPlain());
      fresh(); uint64_t zero = 0; memcpy(pool + comps[u] + 0x30, &zero, 8); CHECK(start()); settle(); setGun(0, u, false); press(); CHECK(hidden() && logged("no list of its own")); stop();
      fresh(); Lst* l = lst(u); const Lst was = *l; CHECK(start()); settle(); setGun(0, u, false); l->first = (uint32_t*)0x99999000; press(); CHECK(hidden()); *l = {3, 65, was.first}; press(); press(); CHECK(l->count == 65 && l->first == was.first); *l = was; stop();
      fresh(); l = lst(u); auto* page = (uint64_t*)VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); memcpy(page + 5, l, sizeof(Lst)); auto** data = *(uint64_t***)(pool + comps[u] + 0x30); put64(&data[2][2], page); DWORD o; VirtualProtect(page, 0x1000, PAGE_READONLY, &o);
      CHECK(start()); settle(); setGun(0, u, false); press(); CHECK(hidden() && logged("can't be changed") && listsPlain()); stop(); }
    }
    if (part_(3)) {
    std::puts("5e a save loaded: the list comes late, after a few looks and after many; then another gun; the list is made anew");
    { const uint32_t part = kGuns[0].parts[0].hash, u = kGuns[0].uniques[0].hash; auto looks = [&](int n) { while (n--) { Sleep(510); run(3); } };
      auto count = [](const char* w) { int n = 0; for (auto& l : logs) n += l.find(w) != std::string::npos; return n; };
      for (int late : {6, 9}) { fresh(); CHECK(start()); settle(); setGun(0, u, false); press(); CHECK(has(part)); stop(); buildTables(); buildComps(); dressGun(); CHECK(!has(part)); puts_ = 0;
        uint64_t data, zero = 0; void* at = pool + comps[u] + 0x30; memcpy(&data, at, 8); memcpy(at, &zero, 8); CHECK(start()); settle(); looks(late); CHECK(!has(part) && puts_ == 0 && count("no list of its own") == 1);
        memcpy(at, &data, 8); looks(7); CHECK(has(part) && puts_ == 1 && count("its list is there now") == 1);
        buildComps(); dressGun(); CHECK(!has(part)); looks(2); CHECK(has(part) && puts_ == 2);  // another save loaded in the same run: the lists are new
        while (!fittedParts().empty()) press(); looks(1); CHECK(listsPlain() && silencers() == 0); stop(); } }
    }
    if (part_(4)) {
    std::puts("5f every gun you own: silenced uniques get their list without being held, at each start; taken off, put back; two characters");
    { auto pass = [&] { Sleep(1050); run(40); }; auto last = [&](uint32_t u) { Lst* l = lst(u); return l->first[l->count - 1]; };
      auto logged = [](const char* w) { int n = 0; for (auto& l : logs) n += l.find(w) != std::string::npos; return n; };
      const uint32_t u = kGuns[0].uniques[0].hash, part = kGuns[0].parts[0].hash, v = kGuns[1].uniques[0].hash;
      fresh(); CHECK(start()); settle(); setGun(0, u, false); press(); CHECK(last(u) == part); auto saved = inv; const uint64_t mine = held; stop(); CHECK(listsPlain());
      for (int session = 0; session < 2; ++session) {  // the save is loaded, nothing in the hand
        buildTables(); buildComps(); inv = saved; held = 0; const uint64_t other = give(kGuns[1].weapon, 0x7A78C04D, true, 5); give(v, kGuns[1].bodySlot, true, other); give(0xDEAD, 1, true, 5); puts_ = 0;
        CHECK(start()); settle(); pass(); CHECK(last(u) == part && lst(u)->count == 4 && lst(v)->count == 3 && puts_ == 0); CHECK(logged("2 guns owned; you are Jason") == 1);
        if (!session) { stop(); CHECK(listsPlain()); } }
      held = mine; run(5); while (!fittedParts().empty()) { press(); CHECK(fittedParts().empty() ? listsPlain() : last(u) != part); } CHECK(listsPlain()); pass(); CHECK(listsPlain()); held = 0;  // F11: off, at once and for good
      for (auto& i : inv) if (i.item == part) i.on = true; pass(); CHECK(last(u) == part); for (auto& i : inv) if (i.item == part) i.on = false; pass(); CHECK(listsPlain());  // on and off without F11, such as in a shop
      for (auto& i : inv) if (i.item == part) i.on = true; uint64_t data, zero = 0; void* at = pool + comps[u] + 0x30; memcpy(&data, at, 8); memcpy(at, &zero, 8); pass(); CHECK(lst(u) == nullptr); memcpy(at, &data, 8); pass(); CHECK(last(u) == part);  // the list comes later
      stop();
      // Copies, as in the real inventory: Lucia's node first, with a plain copy; Jason's with a spare plain one, a carried plain one and the silenced one.
      auto lucia = [&](bool silenced) { inv.push_back({4, 0x4F31C2D3, 0xDEA71BFA, true, 2}); std::rotate(inv.begin() + 1, inv.end() - 1, inv.end()); inv.push_back({6, 0x7A2BBA25, 0x5FF915FB, true, 4}); inv.push_back({8, 0x350BCC77, 0x3DABBFA7, true, 4}); inv.push_back({9, 0xF31883A7, 9, true, 8});
        const uint64_t g = give(kGuns[0].weapon, 0x7A78C04D, true, 6), b = give(u, kGuns[0].bodySlot, true, g); if (silenced) give(part, kGuns[0].partSlot, true, b); return g; };
      auto spare = [&](uint32_t slot) { const uint64_t g = give(kGuns[0].weapon, slot, true, 5); give(u, kGuns[0].bodySlot, true, g); std::rotate(inv.begin() + 6, inv.end() - 2, inv.end()); return g; };
      auto load = [&] { stop(); buildTables(); buildComps(); held = 0; CHECK(start()); settle(); pass(); };  // a restart, nothing held
      auto hold = [&](uint64_t g) { held = g; dressGun(); Sleep(510); run(3); held = 0; pass(); };
      whoAmI = 0x072B3FF4; inv = saved; const uint64_t hers = lucia(false); spare(0x111); const uint64_t plain2 = spare(0x7A78C04D); CHECK(start()); load(); CHECK(last(u) == part); CHECK(logged("you are Jason") == 1 && logged("Lucia/7A78C04D*/00000000") == 1);
      pass(); CHECK(logged("guns owned") == 1);  // said once
      hold(plain2); CHECK(listsPlain()); hold(mine); CHECK(last(u) == part);  // the copy last held decides
      whoAmI = 0xD058819F; pass(); CHECK(listsPlain()); hold(hers); CHECK(listsPlain()); whoAmI = 0x072B3FF4; hold(mine); CHECK(last(u) == part);  // a switch and back
      held = mine; run(5); press(); while (!fittedParts().empty()) press(); held = 0; pass(); CHECK(listsPlain()); load(); CHECK(listsPlain());  // taken off: gone, also after a restart
      stop(); inv = saved; lucia(true); for (auto& i : inv) if (i.item == part && i.id < hers) i.on = false; CHECK(start()); load(); CHECK(listsPlain());  // only hers has one, and you are Jason
      whoAmI = 0xD058819F; pass(); CHECK(last(u) == part); whoAmI = 0; pass(); CHECK(last(u) == part); whoAmI = 0x072B3FF4;
      inv.clear(); pass(); people(); pass(); put64(manager + 0x58, nullptr); pass(); put64(manager + 0x58, items); stop(); CHECK(listsPlain()); }
    }
    if (part_(5)) {
    std::puts("6 the game refuses, never delivers, or doesn't fit the part");
    fresh(); CHECK(start()); settle(); setGun(0, kGuns[0].uniques[0].hash, false); refuse = true; press(); CHECK(lastTold.find("didn't take") != std::string::npos && fittedParts().empty() && foreignSteps() == 0);
    refuse = false; never = true; press(); CHECK(lastTold.find("didn't take") != std::string::npos && foreignSteps() == 0); never = false; equipFails = true; press(); CHECK(lastTold.find("didn't go on") != std::string::npos);
    equipFails = false; press(); CHECK(!fittedParts().empty()); stop();
    std::puts("7 item tables not ready or damaged"); fresh(); put64(manager + 0x58, nullptr); CHECK(start()); settle(); setGun(0, kGuns[0].uniques[0].hash, false); press();
    CHECK(lastTold.find("can't be read") != std::string::npos && !fileThere()); put64(manager + 0x58, (void*)0x12345678); press(); CHECK(changed() == 0); CHECK(fittedParts().empty()); put64(manager + 0x58, items); stop();
    std::puts("8 read-only item memory is left alone"); fresh(); DWORD old; VirtualProtect(items, sizeof(ItemRow) * nItems, PAGE_READONLY, &old); CHECK(start()); settle(); press(); CHECK(changed() == 0); CHECK(lastTold.find("couldn't be added") != std::string::npos); stop();
    std::puts("9 different game code: the real add step refuses"); fresh(); CHECK(start(true)); settle(); press(); CHECK(fittedParts().empty()); bool said = false; for (auto& l : logs) said |= l.find("isn't what is expected") != std::string::npos; CHECK(said); stop();
    std::puts("10 another game version: the plugin doesn't load"); build = "1.0.2.2"; CHECK(!start()); build = "1.0.2.1";
    std::puts("11 an older VISE: the plugin doesn't load"); host.abi_minor = 9; CHECK(!start());
    }
    if (part_(6)) {
    std::puts("12 a built-in silencer: off with F11, kept off, the regular ones, back on; restarts, the weapon wheel, odd cases");
    { int g = 0; while (kGuns[g].weapon != 0x241C85A2) ++g; const uint32_t a = kGuns[g].parts[0].hash, b = kGuns[g].parts[1].hash; auto pass = [&] { Sleep(1050); run(40); }; auto tick = [&] { Sleep(510); run(3); };
      auto logged = [](const char* w) { int n = 0; for (auto& l : logs) n += l.find(w) != std::string::npos; return n; };
      auto names = [](uint32_t h) { Lst* l = lst(kChrome); return std::count(l->first, l->first + l->count, h) == 1; }; auto told = [](const char* w) { return lastTold.find(w) != std::string::npos; };
      auto kept = [] { FILE* f = _wfopen(txtPath.c_str(), L"r"); bool k = false; char line[256]; while (f && fgets(line, 256, f)) k |= !strncmp(line, "- 38065D83", 10); if (f) fclose(f); return k; };
      auto fit = [&](uint32_t part, bool on) { for (auto& i : inv) if (i.item == part) i.on = on; };
      auto off = [&] { return !names(kPiece) && lst(kChrome)->count == 2; };
      auto again = [&](bool hold) { const uint64_t was = held; stop(); CHECK(listsPlain()); buildTables(); buildComps(); dressGun(); CHECK(has(kPiece) || !fittedParts().empty()); if (!hold) held = 0; CHECK(start()); settle(); if (!hold) { pass(); held = was; } };
      fresh(); CHECK(start()); settle(); setGun(g, kChrome, false); dressGun(); CHECK(has(kPiece)); pass(); CHECK(has(kPiece) && listsPlain() && !fileThere());  // left alone until F11
      press(); CHECK(told("built-in suppressor off") && off() && !has(kPiece) && seen.size() == 2 && kept() && adds == 0); pass(); CHECK(off());
      again(false); CHECK(off());  // a restart, not held: the list is right, so the wheel's badge is gone
      again(true); tick(); tick(); CHECK(off() && !has(kPiece));  // a restart, held: the gun was already made with it
      press(); CHECK(fittedParts() == kGuns[g].parts[0].name && has(a) && !has(kPiece)); fit(a, false); pass(); CHECK(off()); fit(a, true); pass(); CHECK(names(a) && !names(kPiece)); again(false); CHECK(names(a) && !names(kPiece));  // off and on in the game's own menu
      dressGun(); press(); CHECK(has(b) && !has(a) && !has(kPiece)); press(); CHECK(told("back on") && has(kPiece) && listsPlain() && !kept() && fittedParts().empty()); again(false); CHECK(listsPlain());  // back as it was
      fit(a, true); pass(); CHECK(names(a) && names(kPiece)); fit(a, false); pass(); CHECK(listsPlain());  // a regular one from the wheel, never taken off
      DeleteFileW(txtPath.c_str()); CreateDirectoryW(txtPath.c_str(), nullptr); press(); CHECK(told("can't be written") && listsPlain()); RemoveDirectoryW(txtPath.c_str());  // can't be kept: not done
      Lst* l = lst(kChrome); uint32_t* first = l->first; l->first = new uint32_t[3]{first[0], 5, 6}; press(); CHECK(told("can't be taken off") && l->count == 3 && !kept() && !fileThere()); l->first = first;  // not in its list
      uint64_t data, zero = 0; void* at = pool + comps[kChrome] + 0x30; memcpy(&data, at, 8); memcpy(at, &zero, 8); press(); CHECK(told("can't be taken off") && !fileThere()); memcpy(at, &data, 8);  // no list
      press(); CHECK(off() && kept()); stop(); CHECK(listsPlain());
      for (auto& u : kGuns[g].uniques) if (u.hash && u.hash != kChrome) { CHECK(start()); settle(); setGun(g, u.hash, false); press(); CHECK(fittedParts() == kGuns[g].parts[0].name); stop(); break; }  // the other W-10s as before
      fresh(); FILE* f = _wfopen(txtPath.c_str(), L"w"); fputs("# x\n241C85A2 Wortham W-10\n38065D83 x\n", f); fclose(f); setGun(g, kChrome, false); CHECK(start()); settle(); pass(); CHECK(listsPlain() && !logged("built-in one off")); stop(); }  // a file without a - line
    }
    DeleteFileW(txtPath.c_str());
    std::printf(fails ? "%d CHECKS FAILED\n" : "ALL PASSED\n", fails); return fails != 0;
}
