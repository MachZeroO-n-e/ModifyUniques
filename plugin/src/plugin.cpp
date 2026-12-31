// ModifyUniques - silencers on unique guns, keeping their look.
// For VISE 0.9.7 or newer on GTA VI 1.0.2.1.
//
// A gun's body decides which part slots it has through its item type. A unique body has a type of its own without
// slots. While the game runs, this plugin gives a unique body the type of the gun's standard body, so it gets the
// slots. That is the type's number and the pointer to it in the body's record, in memory: no game file is touched.
// A part also has a list of places it can go, as steps from the character down: gun, body, slot. They name the
// standard body, so while a silencer is added the steps for this gun name the unique body instead.
//
// F11 with a unique gun in hand: no silencer -> first silencer -> second one, if the gun has two -> none.
// Every supported gun's unique bodies get the slots at each start, so the game's own menus can fit silencers too.
// A unique with a silencer built in (kBuiltIn): built-in one -> none -> first -> second -> built-in one. Taking it off
// is kept in ModifyUniques.txt beside this plugin, as the save has no place for it. It counts for both characters.
//
// The add request (checks, layout, order of calls) is Kerosene's wallet.cpp, by Maxello1 and the Kerosene
// contributors (MIT, LICENSE-Kerosene.txt), as are the weapon catalog and the way parts are fitted.
#include <vise.h>

#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

struct Named { uint32_t hash; const char* name; };
struct Gun {
    const char* name;
    uint32_t weapon, bodySlot, standard, partSlot;
    Named parts[2];
    Named uniques[10];
};
const Gun kGuns[] = {
#include "guns.inc"
};
constexpr int kGunCount = int(sizeof(kGuns) / sizeof(kGuns[0]));

// Uniques whose own list has a silencer: the body and that piece.
struct BuiltIn { uint32_t unique, piece; };
constexpr BuiltIn kBuiltIn[] = {{0x38065D83, 0xC892777A}};  // Chromium W-10
constexpr int kBuiltInCount = int(sizeof(kBuiltIn) / sizeof(kBuiltIn[0]));

constexpr uint32_t kKey = VK_F11;
constexpr const char* kFileName = "ModifyUniques.txt";

const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_script{}, g_keyHandle{};
std::atomic<bool> g_pressed{false}, g_stop{false};
uintptr_t g_base = 0;
bool g_bare[kBuiltInCount] = {};  // the built-in silencer was taken off
HANDLE g_thread = nullptr;
struct Given { std::atomic<int> bodies{0}; std::atomic<bool> early{false}; std::atomic<uint32_t> ms{0}; };
Given g_given;  // the most bodies that had the slots so far, whether before the character was there, and when

void say(vise_log_level_t level, const char* f, ...) {
    char b[600] = "[ModifyUniques] ";
    const size_t at = strlen(b);
    va_list a;
    va_start(a, f);
    vsnprintf(b + at, sizeof(b) - at, f, a);
    va_end(a);
    g_host->log(g_host->ctx, level, vise_str_view_t{b, strlen(b)});
}

void wait(double ms) { g_host->script_wait(g_host->ctx, ms); }

// ---- memory ----------------------------------------------------------------------------------------------------------
bool peek(uintptr_t at, void* out, size_t n) {
    SIZE_T got = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
template <typename T> bool peek(uintptr_t at, T* out) { return peek(at, out, sizeof(T)); }

// One u32 changed from `from` to `to`, only where it still is `from` and the page can be written.
bool swapU32(uintptr_t at, uint32_t from, uint32_t to) {
    MEMORY_BASIC_INFORMATION m{};
    if ((at & 3) || !VirtualQuery(reinterpret_cast<const void*>(at), &m, sizeof(m)) || m.State != MEM_COMMIT ||
        (m.Protect != PAGE_READWRITE && m.Protect != PAGE_EXECUTE_READWRITE))
        return false;
    return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), LONG(to), LONG(from)) == LONG(from);
}

bool swapPointer(uintptr_t at, uintptr_t from, uintptr_t to) {  // the same for a pointer
    MEMORY_BASIC_INFORMATION m{};
    if ((at & 7) || !VirtualQuery(reinterpret_cast<const void*>(at), &m, sizeof(m)) || m.State != MEM_COMMIT ||
        (m.Protect != PAGE_READWRITE && m.Protect != PAGE_EXECUTE_READWRITE))
        return false;
    return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(at), LONG64(to), LONG64(from)) == LONG64(from);
}

// ---- the game's item tables ------------------------------------------------------------------------------------------
constexpr uintptr_t kItemManager = 0x0ABB75A0;  // -> the item manager
struct Table { uintptr_t first = 0; uint32_t count = 0, stride = 0; };
// item: +0 key, +8 -> its type, +0x10 item, +0x14 type. type: +0 key, +8 pairs (what, value), +0x18 slots, +0x28 fits.
// places: +0 key, +0x10 -> paths. path: +0 key, +0x10 -> steps (item, slot under it). Each list's length follows it.
struct Tables { Table items, types, places, paths; };

bool sameTables(const Tables& a, const Tables& b) {
    return a.items.first == b.items.first && a.items.count == b.items.count && a.types.first == b.types.first && a.types.count == b.types.count;
}
bool readTables(Tables* t) {
    uintptr_t m = 0;
    uint16_t items = 0, types = 0;
    *t = Tables{};
    if (!g_base || !peek(g_base + kItemManager, &m) || !peek(m + 0x58, &t->items.first) || !peek(m + 0x60, &items) ||
        !peek(m + 0x08, &t->types.first) || !peek(m + 0x10, &types))
        return false;
    t->items.count = items, t->items.stride = 0x68;
    t->types.count = types, t->types.stride = 0x38;
    uint16_t places = 0, paths = 0;
    if (peek(m + 0xB0, &t->places.first) && peek(m + 0xB8, &places)) t->places.count = places, t->places.stride = 0x20;
    if (peek(m + 0x98, &t->paths.first) && peek(m + 0xA0, &paths)) t->paths.count = paths, t->paths.stride = 0x20;
    return items && types && t->items.first && t->types.first;
}
uintptr_t find(const Table& t, uint32_t key) {  // both tables are sorted by key
    uint32_t lo = 0, hi = t.count, k = 0;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (!peek(t.first + uintptr_t(mid) * t.stride, &k)) return 0;
        if (k < key) lo = mid + 1; else hi = mid;
    }
    const uintptr_t at = t.first + uintptr_t(lo) * t.stride;
    return lo < t.count && peek(at, &k) && k == key ? at : 0;
}
uintptr_t itemRecord(const Tables& t, uint32_t item, uint32_t* type) {
    const uintptr_t r = find(t.items, item);
    uint32_t same = 0;
    return r && peek(r + 0x10, &same) && same == item && peek(r + 0x14, type) ? r : 0;
}
// Whether a type's list at `offset` names `slot`. Slot entries are 12 bytes; the fits list has one entry on every body.
bool listsAt(uintptr_t r, uint32_t offset, uint32_t slot) {
    uintptr_t first = 0;
    uint16_t n = 0;
    if (!r || !peek(r + offset, &first) || !peek(r + offset + 8, &n) || !n || n > 512) return false;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t s = 0;
        if (!peek(first + uintptr_t(i) * 12, &s)) return false;
        if (s == slot) return true;
        if (offset == 0x28) break;
    }
    return false;
}

// The type a record points at, if it is the one the record names.
uintptr_t typeOf(uintptr_t record, uint32_t type) {
    uintptr_t p = 0;
    uint32_t key = 0;
    return record && peek(record + 8, &p) && peek(p, &key) && key == type ? p : 0;
}

// Gives every unique body of the gun the standard body's slots. Each step is checked first; anything unexpected is
// left as it is. Returns how many bodies have the slots now.
int giveSlots(const Tables& t, int gun, bool* wrote) {
    const Gun& g = kGuns[gun];
    uint32_t type = 0;
    const uintptr_t to = typeOf(itemRecord(t, g.standard, &type), type);
    if (!to || !listsAt(to, 0x18, g.partSlot) || !listsAt(to, 0x28, g.bodySlot)) return 0;
    int have = 0;
    for (const Named& u : g.uniques) {
        if (!u.hash) break;
        uint32_t own = 0;
        const uintptr_t r = itemRecord(t, u.hash, &own), from = typeOf(r, own);
        if (!from) continue;
        if (own == type) { ++have; continue; }
        if (!listsAt(from, 0x28, g.bodySlot) || listsAt(from, 0x18, g.partSlot)) continue;
        if (!swapPointer(r + 8, from, to)) continue;  // what the game goes by
        if (swapU32(r + 0x14, own, type)) ++have, *wrote = true;
        else swapPointer(r + 8, to, from);
    }
    return have;
}

// The steps that lead a part to the gun's standard body, changed to name the unique body, and back again.
struct Step { uintptr_t at; uint32_t was, now; };
std::vector<Step> g_steps;
void stepsBack() {
    for (const Step& s : g_steps) swapU32(s.at, s.now, s.was);
    g_steps.clear();
}
void stepsTo(const Tables& t, const Gun& g, uint32_t part, uint32_t unique) {
    stepsBack();
    uint32_t type = 0, key = 0;
    uintptr_t pairs = 0, list = 0;
    uint16_t n = 0, many = 0;
    const uintptr_t p = typeOf(itemRecord(t, part, &type), type);
    if (!p || !peek(p + 8, &pairs) || !peek(p + 0x10, &n)) return say(VISE_LOG_INFO, "part %08X: its type can't be read", part);
    for (uint32_t i = 0; i < n && !key; ++i) {
        uint32_t pair[2];
        if (!peek(pairs + 8 * i, pair, 8)) break;
        if (pair[0] == 0xE4DF46D5u) key = pair[1];  // "default"
    }
    const uintptr_t places = key ? find(t.places, key) : 0;
    if (!places || !peek(places + 0x10, &list) || !peek(places + 0x18, &many))
        return say(VISE_LOG_INFO, "part %08X: no list of places (%08X)", part, key);
    int shown = 0;
    for (uint32_t i = 0; i < many; ++i) {
        uint32_t path = 0, steps[16][2] = {};
        uintptr_t first = 0;
        uint16_t count = 0;
        if (!peek(list + 4 * i, &path)) break;
        const uintptr_t r = find(t.paths, path);
        if (!r || !peek(r + 0x10, &first) || !peek(r + 0x18, &count) || !count || count > 16 || !peek(first, steps, count * 8u)) continue;
        bool ours = false;
        for (uint32_t k = 0; k < count; ++k) {
            ours = ours || steps[k][0] == g.weapon || steps[k][0] == g.standard;
            if (!k || steps[k][0] != g.standard || steps[k][1] != g.partSlot || steps[k - 1][1] != g.bodySlot) continue;
            if (swapU32(first + 8 * k, g.standard, unique)) g_steps.push_back({first + 8 * k, g.standard, unique});
        }
        if ((ours || i < 2) && shown++ < 8) {
            char line[16 * 19 + 1] = {};
            for (uint32_t k = 0; k < count; ++k) snprintf(line + strlen(line), sizeof(line) - strlen(line), "%08X/%08X ", steps[k][0], steps[k][1]);
            say(VISE_LOG_INFO, "  path %08X: %s", path, line);
        }
    }
    say(VISE_LOG_INFO, "part %08X: %u places, %u of them now lead to the unique body", part, many, unsigned(g_steps.size()));
}

// The slots have to be there before the game makes the gun's body from the save, which is before VISE gives plugins
// their first tick. So a thread of the plugin's own watches for the item list from the moment the plugin loads, and
// again whenever the game loads the list anew. It only reads and changes memory: no game function, no log.
constexpr uintptr_t kLocalPlayer = 0x0AB56E38;  // -> the character, 0 while there is none
DWORD WINAPI watch(void*) {
    const ULONGLONG start = GetTickCount64();
    Tables seen;
    ULONGLONG due = 0, since = 0;
    while (!g_stop) {
        Tables t;
        if (readTables(&t)) {
            const ULONGLONG now = GetTickCount64();
            if (!sameTables(t, seen)) since = now, due = 0;
            if (now >= due) {
                bool all = true, wrote = false;
                int total = 0;
                for (int i = 0; i < kGunCount; ++i) {
                    const int have = giveSlots(t, i, &wrote);
                    int want = 0;
                    while (want < 10 && kGuns[i].uniques[want].hash) ++want;
                    all = all && have == want;
                    total += have;
                }
                if (total > g_given.bodies) {
                    uintptr_t player = 0;
                    peek(g_base + kLocalPlayer, &player);
                    g_given.early = !player;
                    g_given.ms = uint32_t(now - start);
                    g_given.bodies = total;
                }
                seen = t;
                due = now + (all || now - since > 5000 ? 1000 : 5);  // one that can't be changed doesn't keep this busy
            }
        }
        Sleep(2);
    }
    return 0;
}

// ---- ModifyUniques.txt -----------------------------------------------------------------------------------------------
std::wstring filePath() {  // beside this plugin
    HMODULE me = nullptr;
    wchar_t p[1024];
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&g_base), &me);
    const DWORD n = GetModuleFileNameW(me, p, 1024);
    std::wstring s(p, n < 1024 ? n : 0);
    s.resize(s.find_last_of(L"\\/") + 1);
    for (const char* c = kFileName; *c; ++c) s += wchar_t(*c);
    return s;
}
void load() {
    FILE* f = _wfopen(filePath().c_str(), L"r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        unsigned h = 0;
        if (sscanf(line, "- %8x", &h) != 1) continue;
        for (int i = 0; i < kBuiltInCount; ++i) if (kBuiltIn[i].unique == h) g_bare[i] = true;
    }
    fclose(f);
}
bool store() {
    FILE* f = _wfopen(filePath().c_str(), L"w");
    if (!f) return false;
    fputs("# ModifyUniques. A line with - is a unique gun whose built-in silencer you took off.\n", f);
    for (int i = 0; i < kBuiltInCount; ++i) if (g_bare[i]) fprintf(f, "- %08X\n", kBuiltIn[i].unique);
    return fclose(f) == 0;
}

// ---- natives ---------------------------------------------------------------------------------------------------------
struct Call {
    vise_native_ctx_v1 c{};
    Call() { c.size = sizeof(c); }
    Call& u(uint64_t v) { c.args[c.arg_count++] = v; return *this; }
    Call& p(const void* v) { return u(reinterpret_cast<uintptr_t>(v)); }
    Call& h(const uint64_t v[2]) { return u(v[0]).u(v[1]); }
    bool run(uint64_t native) { return g_host->invoke_native(g_host->ctx, native, &c) == VISE_OK; }
    bool yes(uint64_t native) { return run(native) && uint8_t(c.returns[0]) != 0; }
};

void tell(const char* f, ...) {
    alignas(16) char b[256] = {};
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof(b), f, a);
    va_end(a);
    say(VISE_LOG_INFO, "%s", b);
    static uint64_t subtitle = 0;
    static const char name[] = "VISE::_SHOW_SUBTITLE";
    if (!subtitle && g_host->resolve_native_name(g_host->ctx, vise_str_view_t{name, sizeof(name) - 1}, &subtitle) != VISE_OK) return;
    Call().p(b).u(5000).run(subtitle);
}

// An inventory record: +0x00 id (16 bytes), +0x10 item, +0x24 slot, +0x28 fitted, +0x38 how many items hang under it.
struct Rec {
    alignas(16) uint8_t b[128] = {};
    uint32_t u32(int o) const { uint32_t v; memcpy(&v, b + o, 4); return v; }
    uint32_t item() const { return u32(0x10); }
    uint32_t slot() const { return u32(0x24); }
    bool fitted() const { return b[0x28] != 0; }
    uint32_t kids() const { return u32(0x38) < 256 ? u32(0x38) : 256; }
};
struct alignas(16) Id { uint64_t v[4] = {}; };
Id idOf(const Rec& r) { Id i; memcpy(i.v, r.b, 16); return i; }

bool getItem(int inv, const Id& id, Rec* r) {
    *r = Rec{};
    return Call().u(uint32_t(inv)).p(id.v).p(r->b).u(0).yes(0x3B546F7668FF1710ull);  // INVENTORY_GET_INVENTORY_ITEM
}
bool getChild(int inv, const Id& id, uint32_t i, Rec* r) {
    *r = Rec{};
    return Call().u(uint32_t(inv)).p(id.v).u(i).p(r->b).yes(0xD4C7C4BB3265B7A0ull);  // _INVENTORY_GET_INVENTORY_ITEM_CHILD
}
// The first child of `parent` holding `item` in `slot`; a fitted one before others.
bool child(int inv, const Id& parent, uint32_t item, uint32_t slot, Rec* out) {
    Rec p, c;
    bool found = false;
    if (!getItem(inv, parent, &p)) return false;
    for (uint32_t i = 0; i < p.kids(); ++i) {
        if (!getChild(inv, parent, i, &c) || c.item() != item || c.slot() != slot) continue;
        if (!found || c.fitted()) *out = c;
        found = true;
        if (c.fitted()) break;
    }
    return found;
}
// Puts a part on or off and waits until its record says so.
bool setFitted(int inv, const Id& id, bool on, uint32_t slot) {
    Call().u(uint32_t(inv)).p(id.v).u(on).u(on ? slot : 0).run(0x7AD89F2F8CBCEE1Dull);  // _INVENTORY_EQUIP_ITEM_WITH_GUID
    for (int i = 0; i < 20; ++i) {
        wait(50);
        Rec r;
        if (getItem(inv, id, &r) && r.fitted() == on) return true;
    }
    return false;
}

// ---- adding a part to the inventory (Kerosene's addItemAt) -----------------------------------------------------------
struct AddRequest {
    uint32_t reason = 0xE4DF46D5u, reserved[6] = {}, item = 0;
    int32_t quantity = 0;
    uint32_t parent[4] = {}, slot = 0, flags = 0, options = 0;
    uintptr_t additional = 0;
};
static_assert(offsetof(AddRequest, quantity) == 0x20 && offsetof(AddRequest, parent) == 0x24 && offsetof(AddRequest, slot) == 0x34 &&
              offsetof(AddRequest, additional) == 0x40, "the add request's layout");

struct Sig { uint32_t rva; uint8_t b[12]; };
constexpr uint32_t kManager = 0x0A922BD8, kMutex = 0x0AAD44E0, kNoId = 0x0AB3CD80, kLock = 0x00004B40, kUnlock = 0x04D9DAB0,
                   kFind = 0x00B44D50, kConstruct = 0x05A76220, kFill = 0x03EA46A0, kValidate = 0x03EA4B70,
                   kPedEntity = 0x0526E340, kInventoryOf = 0x050AB0D0, kReady = 0x00129270, kFindSlots = 0x008F8C70,
                   kNewTx = 0x02EC2410, kMakeChange = 0x02EBA520, kAddChange = 0x015A4F20, kCommit = 0x00DAABA0,
                   kFree = 0x04D9C130, kNewItemId = 0x0ABB6900,
                   kThread = 0x055DB994, kSubmit = 0x0583D700, kSubmitImpl = 0x01B111B0, kDestroy = 0x00BFE920;
const Sig kSigs[] = {
    {kFind, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0xB1, 0x00, 0x78}},
    {kConstruct, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC}},
    {kFill, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x8B, 0x01, 0x48, 0x8D, 0x5C}},
    {kValidate, {0x48, 0x83, 0xEC, 0x28, 0x89, 0xCA, 0xB1, 0x01, 0xE8, 0xA3, 0x13, 0x01}},
    {kThread, {0x45, 0x33, 0xC0, 0x33, 0xC9, 0x41, 0x8D, 0x50, 0x02, 0xE9, 0x52, 0x1B}},
    {kSubmit, {0xE9, 0xAB, 0x3A, 0x2D, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {kSubmitImpl, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00}},
    {kDestroy, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48}},
    {kLock, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28}},
    {kUnlock, {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0x00, 0x00}},
    {0x04AA146A, {0x48, 0x8B, 0x0D, 0x67, 0x17, 0xE8, 0x05, 0xE8, 0xDA, 0x38, 0x0A, 0xFC}},  // uses kManager, kFind
    {0x03C04879, {0x48, 0x8D, 0x0D, 0x60, 0xFC, 0xEC, 0x06, 0x48, 0x83, 0xC4, 0x30, 0x5E}},  // uses kMutex
    {0x011FC939, {0x8B, 0x05, 0x41, 0x04, 0x94, 0x09, 0x89, 0x02, 0xC3, 0xCC, 0xCC, 0xCC}},  // uses kNoId
    {kPedEntity, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85}},
    {kInventoryOf, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
    {kReady, {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},
    {kFindSlots, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81}},
    {kNewTx, {0x48, 0x83, 0xEC, 0x28, 0x89, 0xD0, 0x48, 0x8D, 0x54, 0x24, 0x27, 0x44}},
    {kMakeChange, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48}},
    {kAddChange, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00}},
    {kCommit, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xD6, 0x49, 0x8B}},
    {kFree, {0xE9, 0x1B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {0x02EC48AE, {0xC5, 0xF8, 0x28, 0x05, 0x4A, 0x20, 0xCF, 0x07, 0x48, 0x8D, 0x4C, 0x24}},  // uses kNewItemId
};
template <typename F> F at(uint32_t rva) { return reinterpret_cast<F>(g_base + rva); }

struct AddJob { int inv; AddRequest f; bool queued; };
// Only calls into the game here: the compiler's guard below catches faults inside called functions.
__attribute__((noinline)) void addInside(AddJob* j) {
    void* const manager = *at<void* volatile*>(kManager);
    void* const inventory = manager ? at<void* (*)(void*, int)>(kFind)(manager, j->inv) : nullptr;
    if (!inventory || !at<bool (*)(uint32_t)>(kValidate)(j->f.reason)) return;
    alignas(16) uint8_t request[0x200] = {};
    at<void (*)(void*)>(kConstruct)(request);
    at<void (*)(const AddRequest*, void*)>(kFill)(&j->f, request);
    at<void (*)()>(kThread)();
    const uint32_t none = *at<volatile uint32_t*>(kNoId);
    uint32_t id = none;
    at<void (*)(void*, uint32_t*, const void*, bool)>(kSubmit)(inventory, &id, request, false);
    at<void (*)(void*)>(kDestroy)(request);
    j->queued = id != none;
}
void (*volatile g_addInside)(AddJob*) = addInside;
__attribute__((noinline)) bool addGuarded(AddJob* j) {
    void* const mutex = at<void*>(kMutex);
    __try {
        at<void (*)(void*)>(kLock)(mutex);
        __try {
            g_addInside(j);
        } __finally {
            at<void (*)(void*)>(kUnlock)(mutex);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// The game's own slot search and purchase transaction (Kerosene's addItemTo): books `item` into `slot` of `parent`.
struct alignas(16) SlotList { uint32_t capacity, count; uint8_t* data; uint8_t own[4 * 0x38]; };
static_assert(offsetof(SlotList, own) == 0x10, "the slot list's layout");
enum class Buy { Fault, NotReady, NoSlot, Full, Refused, Booked };
struct BuyJob { alignas(16) uint64_t ped[2]; uint32_t item, slot; uint64_t parent[2]; Buy result; uint8_t found; uint32_t all, slots[8]; uint32_t offered; uint64_t owners[8][2]; int64_t room[8]; };
uint64_t swapWords(uint64_t v) { return (v << 32) | (v >> 32); }  // the search writes ids with each half's words swapped
__attribute__((noinline)) void buyInside(BuyJob* j) {
    j->result = Buy::NotReady;
    const uintptr_t entity = at<uintptr_t (*)(const uint64_t*)>(kPedEntity)(j->ped);
    const uint32_t handle = entity ? *reinterpret_cast<const uint32_t*>(entity + 0x9C) : 0;
    const uintptr_t inv = handle ? at<uintptr_t (*)(uint32_t)>(kInventoryOf)(handle) : 0;
    const uint64_t query = inv ? *reinterpret_cast<const uint64_t*>(inv + 0x198) : 0;
    if (!query || !at<uint32_t (*)(uint32_t, uint64_t)>(kReady)(*reinterpret_cast<const uint32_t*>(inv + 0x0C), *reinterpret_cast<const uint64_t*>(inv + 0x10)))
        return;
    SlotList s;
    s.capacity = 4, s.count = 0, s.data = s.own;
    const bool found = at<uint8_t (*)(uint64_t, uint32_t, int64_t, SlotList*, void*, void*)>(kFindSlots)(query, j->item, 1, &s, nullptr, nullptr) != 0;
    alignas(16) uint8_t mine[0x38] = {};
    j->found = found, j->all = s.count;
    j->result = Buy::NoSlot;
    for (uint32_t k = 0; found && s.data && k < s.count && k < 256; ++k) {
        const uint8_t* e = s.data + k * 0x38;
        uint64_t owner[2];
        int64_t room;
        uint32_t slot;
        memcpy(owner, e, 16), memcpy(&room, e + 0x20, 8), memcpy(&slot, e + 0x30, 4);
        const bool raw = owner[0] == j->parent[0] && owner[1] == j->parent[1];
        owner[0] = swapWords(owner[0]), owner[1] = swapWords(owner[1]);
        if (k < 8) j->slots[k] = slot;
        if (slot != j->slot) continue;
        if (j->offered < 8) memcpy(j->owners[j->offered], owner, 16), j->room[j->offered] = room;
        ++j->offered;
        if (j->result != Buy::NoSlot || !(raw || (owner[0] == j->parent[0] && owner[1] == j->parent[1]))) continue;
        memcpy(mine, e, 0x38);
        j->result = room > 0 ? Buy::Refused : Buy::Full;
    }
    if (s.data && s.data != s.own) at<void (*)(void*)>(kFree)(s.data);
    if (j->result != Buy::Refused) return;
    constexpr uint32_t reason = 0xBC9403C8u;
    uint64_t tx = at<uint64_t (*)(uint64_t, uint32_t, uint8_t, uint32_t)>(kNewTx)(query, reason, 0, 0);
    if (!tx) return;
    alignas(16) uint8_t change[0x200] = {}, id[16];
    memcpy(id, at<const void*>(kNewItemId), 16);
    at<void (*)(void*, uint32_t, int64_t, const uint8_t*, uint32_t, uint8_t, uint32_t, const uint8_t*, uint64_t, uint8_t)>(kMakeChange)(
        change, j->item, 1, mine, j->slot, 0, reason, id, 0, 1);
    at<void (*)(uint64_t, void*, uint8_t)>(kAddChange)(tx, change, 0);
    at<void (*)(void*)>(kDestroy)(change);
    const uint32_t none = *at<volatile uint32_t*>(kNoId);
    uint32_t booked = none;
    if (*reinterpret_cast<const uint32_t*>(tx + 0x16C))  // how many changes it holds
        at<void (*)(uint64_t, uint32_t*, uint64_t*)>(kCommit)(query, &booked, &tx);
    else
        (*reinterpret_cast<void (***)(uint64_t, uint32_t)>(tx))[3](tx, 1);
    if (booked != none) j->result = Buy::Booked;
}
void (*volatile g_buyInside)(BuyJob*) = buyInside;
__attribute__((noinline)) bool buyGuarded(BuyJob* j) {
    __try {
        g_buyInside(j);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
void logSearch(const char* what, const BuyJob& b) {
    char slots[8 * 9 + 1] = {};
    for (uint32_t i = 0; i < b.all && i < 8; ++i) snprintf(slots + i * 9, 10, "%08X ", b.slots[i]);
    say(VISE_LOG_INFO, "%s: search for %08X answered %u with %u entries: %s", what, b.item, b.found, b.all, slots);
}
#ifdef MODIFYUNIQUES_TEST
int (*g_testAdd)(int, uint32_t, const Id&, uint32_t) = nullptr;
#endif
enum class Add { Queued, Refused, NoSlot, Unsupported, Fault };
Add addPart(const uint64_t ped[2], int inv, uint32_t item, const Id& parent, uint32_t slot) {
    (void)ped;
#ifdef MODIFYUNIQUES_TEST
    if (g_testAdd) return Add(g_testAdd(inv, item, parent, slot));
#endif
    static bool faulted = false;
    if (faulted) return Add::Fault;
    for (const Sig& s : kSigs) {
        uint8_t now[12];
        if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
            say(VISE_LOG_WARN, "the game's code at %08X isn't what is expected: nothing added", s.rva);
            return Add::Unsupported;
        }
    }
    BuyJob b{};
    b.ped[0] = ped[0], b.ped[1] = ped[1], b.item = item, b.slot = slot, b.parent[0] = parent.v[0], b.parent[1] = parent.v[1];
    if (!buyGuarded(&b)) {
        faulted = true;
        return Add::Fault;
    }
    static const char* const results[] = {"fault", "inventory not ready", "no slot for it on this gun", "the slot is full", "refused", "booked"};
    say(VISE_LOG_INFO, "part %08X into slot %08X of %016llX%016llX: %s; %u such slots in the inventory", item, slot,
        (unsigned long long)parent.v[0], (unsigned long long)parent.v[1], results[int(b.result)], b.offered);
    logSearch("this gun", b);
    for (uint32_t i = 0; i < b.offered && i < 8; ++i)
        say(VISE_LOG_INFO, "  slot of %016llX%016llX, room %lld", (unsigned long long)b.owners[i][0], (unsigned long long)b.owners[i][1], (long long)b.room[i]);
    if (b.result == Buy::Booked) return Add::Queued;
    if (b.result == Buy::NoSlot) return Add::NoSlot;
    if (b.result == Buy::NotReady) return Add::Refused;
    AddJob j{inv, {}, false};  // full or refused: the add request, which can put a second part beside the first
    j.f.item = item, j.f.quantity = 1, j.f.slot = slot;
    memcpy(j.f.parent, parent.v, 16);
    if (!addGuarded(&j)) {
        faulted = true;
        return Add::Fault;
    }
    return j.queued ? Add::Queued : Add::Refused;
}

// ---- the gun you see -------------------------------------------------------------------------------------------------
// The game dresses a gun with a list of components, found by the same hashes as the items. A unique body is a component
// with a list of its own (data kind 0x0F): the game then puts exactly that list on the gun and skips every other part.
// So while a silencer is fitted it is added to the unique body's list, in memory, and taken out again after.
// Component: +0x10 -> its place (+0xC), +0x20 hash, +0x30 -> data, +0x3C kinds, +0x40 -> (first, count) bytes per kind.
constexpr uint32_t kComponents = 0x0A922F88, kComponentPool = 0x0AB83EC0;  // manager (+0x14 count, +0x18 -> offsets), pool
uintptr_t component(uint32_t hash) {
    static std::vector<std::pair<uint32_t, uintptr_t>> known;
    uint32_t h = 0, n = 0;
    for (size_t i = 0; i < known.size(); ++i) {
        if (known[i].first != hash) continue;
        if (peek(known[i].second + 0x20, &h) && h == hash) return known[i].second;
        known.erase(known.begin() + i--);
    }
    uintptr_t m = 0, pool = 0, list = 0;
    if (!hash || !peek(g_base + kComponents, &m) || !peek(g_base + kComponentPool, &pool) || !pool || !peek(m + 0x14, &n) || !n || n > 200000 || !peek(m + 0x18, &list))
        return 0;
    std::vector<uint32_t> at_(n);
    if (!peek(list, at_.data(), n * 4u)) return 0;
    for (const uint32_t o : at_) {
        uint8_t type = 0;
        if (!o || !peek(pool + o + 0x20, &h) || h != hash) continue;
        if (!peek(pool + o + 0x19, &type) || !type) return 0;
        known.push_back({hash, pool + o});
        return pool + o;
    }
    return 0;
}
uint32_t placeOf(uint32_t hash) {
    uintptr_t base = 0;
    uint32_t place = 0;
    const uintptr_t c = component(hash);
    return c && peek(c + 0x10, &base) && peek(base + 0xC, &place) ? place : 0;
}
struct List { uint32_t room = 0, count = 0; uintptr_t first = 0; };
uintptr_t ownList(uint32_t unique, List* l) {  // where the unique body's list is
    uintptr_t table = 0, data = 0, entry = 0, x = 0;
    uint32_t kinds = 0;
    uint8_t range[2] = {};
    const uintptr_t c = component(unique);
    if (!c || !peek(c + 0x3C, &kinds) || kinds <= 0x0F || !peek(c + 0x40, &table) || !peek(table + 2 * 0x0F, range, 2) || !range[1] || !peek(c + 0x30, &data) ||
        !peek(data + 8 * range[0], &entry) || !peek(entry + 0x10, &x) || !x || !peek(x + 0x28, l, sizeof(*l)) || !l->count || l->count > 64 || l->room < l->count || !l->first)
        return 0;
    return x + 0x28;
}
int builtIn(uint32_t unique) {  // its index in kBuiltIn, or -1
    for (int i = 0; i < kBuiltInCount; ++i) if (kBuiltIn[i].unique == unique) return i;
    return -1;
}
uint32_t leftOut(uint32_t unique) {  // the built-in silencer that was taken off, or 0
    const int i = builtIn(unique);
    return i >= 0 && g_bare[i] ? kBuiltIn[i].piece : 0;
}
struct Dressed { uint32_t unique, part, out; uintptr_t at; List was, now; };
std::vector<Dressed> g_dressed;
void undress(uint32_t unique) {
    for (size_t i = 0; i < g_dressed.size(); ++i) {
        const Dressed d = g_dressed[i];
        if (d.unique != unique) continue;
        g_dressed.erase(g_dressed.begin() + i--);
        if (swapU32(d.at + 4, d.now.count, d.was.count) && swapPointer(d.at + 8, d.now.first, d.was.first)) swapU32(d.at, d.now.room, d.was.room);
    }
}
void undressAll() { while (!g_dressed.empty()) undress(g_dressed.back().unique); }
// True when the unique body's list is what it should be: with the part, if there is one, and without a built-in silencer
// that was taken off. With neither it is the game's own list.
bool dress(uint32_t unique, uint32_t part) {
    const uint32_t out = leftOut(unique);
    if (!part && !out) return undress(unique), true;
    List l;
    for (const Dressed& d : g_dressed)
        if (d.unique == unique && d.part == part && d.out == out && ownList(unique, &l) == d.at && l.first == d.now.first && l.count == d.now.count) return true;
    undress(unique);
    const uintptr_t at_ = ownList(unique, &l);
    if (!at_ || (part && !component(part))) {
        static std::vector<uint32_t> said;  // while a gun is waited for, this is asked again and again
        bool before = false;
        for (const uint32_t x : said) before |= x == unique;
        if (!before) said.push_back(unique), say(VISE_LOG_INFO, "component %08X: %s; silencer %08X: %s", unique, !component(unique) ? "unknown" : at_ ? "has a list" : "no list of its own", part, component(part) ? "known" : "unknown");
        return false;
    }
    uint32_t* mine = new uint32_t[l.count + 1];  // never freed: the game may still be reading it
    if (!peek(l.first, mine, l.count * 4u)) return false;
    char line[64 * 18 + 1] = {};
    uint32_t n = 0;
    for (uint32_t i = 0; i < l.count; ++i) {
        if (part && mine[i] == part) return true;
        if (mine[i] != out) mine[n++] = mine[i];
    }
    if (!n || (!part && n == l.count)) {
        static bool said = false;  // this is asked again and again
        if (!said) said = true, say(VISE_LOG_INFO, "list of %08X: %08X isn't in it", unique, out);
        return false;
    }
    for (uint32_t i = 0; i < n; ++i) {
        if (i < 24) snprintf(line + strlen(line), sizeof(line) - strlen(line), "%08X/%08X ", mine[i], placeOf(mine[i]));
    }
    if (part) mine[n++] = part;
    say(VISE_LOG_INFO, "list of %08X: %s+ %08X/%08X, without %08X", unique, line, part, placeOf(part), out);
    Dressed d{unique, part, out, at_, l, {n, n, reinterpret_cast<uintptr_t>(mine)}};
    if (!swapPointer(at_ + 8, l.first, d.now.first)) return say(VISE_LOG_INFO, "the list can't be changed"), false;
    swapU32(at_, l.room, d.now.room);
    if (!swapU32(at_ + 4, l.count, d.now.count)) {
        swapU32(at_, d.now.room, l.room);
        swapPointer(at_ + 8, d.now.first, l.first);
        return false;
    }
    g_dressed.push_back(d);
    return true;
}

struct Object { alignas(16) uint64_t v[2] = {}; };
bool gunObject(const uint64_t ped[2], Object* o) {
    Call c;
    if (!c.h(ped).u(0).run(0x650F4A03C4C6F56Cull)) return false;  // GET_CURRENT_PED_WEAPON_ENTITY_INDEX, in the hand
    o->v[0] = c.c.returns[0], o->v[1] = c.c.returns[1];
    return o->v[0] || o->v[1];
}
bool isOn(const Object& o, uint32_t part) { return Call().h(o.v).u(part).yes(0x0BBE7D0D80981DB3ull); }  // _IS_WEAPON_MOD_ON_WEAPON_OBJECT
void putOn(const Object& o, uint32_t part) {  // _ADD_WEAPON_OBJECT_COMPONENTS, which also makes the game go through the lists again
    alignas(16) uint32_t list[64] = {};       // its length at +8, its step at +0x10, hashes from +0x28
    list[2] = 1, list[4] = 4;
    for (int i = 10; i < 64; ++i) list[i] = part;
    Call().h(o.v).p(list).run(0x7EB4D8252084C7E1ull);
}
// Takes a piece off the gun you see if the game still has it there. True when it's gone.
bool bare(const uint64_t ped[2], uint32_t piece) {
    Object o;
    if (!gunObject(ped, &o)) return false;
    if (!isOn(o, piece)) return true;
    Call().h(o.v).u(piece).run(0x097C22FBD51D88D4ull);  // _REMOVE_WEAPON_OBJECT_COMPONENT
    return !isOn(o, piece);
}
// After the gun was drawn anew: whether the silencer is on the gun you see.
bool show(const uint64_t ped[2], const Gun& g, uint32_t part, uint32_t unique) {
    Object o;
    for (int i = 0; i < 20 && !gunObject(ped, &o); ++i) wait(100);
    wait(700);  // the game dresses the gun after it is made
    const auto state = [&](const char* when) {
        if (!gunObject(ped, &o)) return say(VISE_LOG_INFO, "%s: no gun in the hand", when), false;
        const bool on = isOn(o, part);
        List l;
        uint32_t parts[64] = {}, there = 0;
        if (ownList(unique, &l) && peek(l.first, parts, l.count * 4u))
            for (uint32_t i = 0; i < l.count; ++i) there += isOn(o, parts[i]);
        say(VISE_LOG_INFO, "%s: on the gun you see: silencer %d, unique body %d, standard body %d, %u of the %u in its list; the game calls it silenced: %d", when, on,
            isOn(o, unique), isOn(o, g.standard), there, l.count, Call().h(ped).yes(0x272EFAD142263DCAull));  // _IS_PED_CURRENT_WEAPON_SILENCED
        return on;
    };
    if (state("drawn anew")) return true;
    if (!gunObject(ped, &o)) return false;
    putOn(o, part);
    wait(500);
    return state("asked again");
}

// ---- F11 -------------------------------------------------------------------------------------------------------------
void redraw(const uint64_t ped[2], uint32_t weapon) {  // put away and drawn again: the game builds the gun anew
    for (const uint32_t w : {0x5595784Fu, weapon}) {   // unarmed, the gun
        Call().h(ped).u(w).u(1).u(0).u(0).u(0).u(0).run(0xAB6883F352096D4Dull);  // SET_CURRENT_PED_WEAPON
        wait(0);
        wait(0);
    }
}

// The unique body in use: the fitted one in the gun's own slot. *standard: the standard one is fitted too.
const Named* wornUnique(int inv, const Id& gun, const Rec& gunRec, const Gun& g, Rec* body, bool* standard) {
    const Named* unique = nullptr;
    Rec r;
    for (uint32_t i = 0; i < gunRec.kids(); ++i) {
        if (!getChild(inv, gun, i, &r) || r.slot() != g.bodySlot || !r.fitted()) continue;
        *standard = *standard || r.item() == g.standard;
        for (const Named& u : g.uniques)
            if (u.hash && u.hash == r.item() && !unique) unique = &u, *body = r;
    }
    return unique;
}

void useKey() {
    Call me;
    if (!me.run(0x6471F11FF69D8A77ull) || !(me.c.returns[0] | me.c.returns[1])) return;  // PLAYER_PED_ID
    const uint64_t ped[2] = {me.c.returns[0], me.c.returns[1]};
    Call q;
    if (!q.h(ped).run(0x5C09919CEC2DCB5Dull)) return;  // _INVENTORY_GET_INVENTORY_ID_FROM_PED
    const int inv = int(q.c.returns[0]);
    Id held;
    Rec gunRec;
    if (inv == 0 || inv == -1 || !Call().h(ped).p(held.v).yes(0xC498B5E24B6DE1D7ull) ||  // _GET_CURRENT_PED_WEAPON_GUID
        !getItem(inv, held, &gunRec))
        return tell("Hold a unique gun first.");
    int n = 0;
    while (n < kGunCount && kGuns[n].weapon != gunRec.item()) ++n;
    if (n == kGunCount) {
        say(VISE_LOG_INFO, "held: %08X", gunRec.item());
        return tell("This gun has no unique version that can take a suppressor.");
    }
    const Gun& g = kGuns[n];

    Rec body, r;
    bool standard = false;
    const Named* unique = wornUnique(inv, held, gunRec, g, &body, &standard);
    if (!unique || standard) return tell("This %s has its standard look. Use a gun shop for its suppressor.", g.name);

    Tables a, b;
    bool wrote = false;
    if (!readTables(&a)) return tell("The game's item list can't be read right now.");
    wait(0);
    if (!readTables(&b) || !sameTables(a, b)) return tell("The game is still loading. Try again in a moment.");
    giveSlots(b, n, &wrote);
    uint32_t type = 0;
    if (!listsAt(typeOf(itemRecord(b, body.item(), &type), type), 0x18, g.partSlot))
        return tell("%s: the suppressor slot couldn't be added.", unique->name);
    if (wrote) say(VISE_LOG_INFO, "%s: its unique bodies have the standard body's slots now", g.name);

    const Id owner = idOf(body);
    int now = -1;  // which silencer is on
    Rec on;
    for (int i = 0; i < 2; ++i)
        if (g.parts[i].hash && child(inv, owner, g.parts[i].hash, g.partSlot, &r) && r.fitted()) now = i, on = r;
    const int own = builtIn(body.item());
    if (now < 0 && own >= 0 && !g_bare[own]) {  // the built-in one is on: take it off
        g_bare[own] = true;
        const bool listed = dress(body.item(), 0);
        if (!listed || !store()) {
            g_bare[own] = false;
            undress(body.item());
            return tell(listed ? "ModifyUniques.txt can't be written, so nothing was changed." : "%s: its built-in suppressor can't be taken off right now.", unique->name);
        }
        redraw(ped, g.weapon);
        wait(700);
        const bool off = bare(ped, kBuiltIn[own].piece);
        say(VISE_LOG_INFO, "without its built-in silencer; the game calls it silenced: %d", Call().h(ped).yes(0x272EFAD142263DCAull));
        return tell(off ? "%s: built-in suppressor off" : "%s: its built-in suppressor is still on the gun you see.", unique->name);
    }
    const int next = now + 1 < 2 && g.parts[now + 1].hash ? now + 1 : -1;
    if (now >= 0 && !setFitted(inv, idOf(on), false, 0)) return tell("%s: the suppressor didn't come off.", unique->name);
    if (next < 0) {
        if (own >= 0) g_bare[own] = false, store();
        undress(body.item());
        redraw(ped, g.weapon);
        wait(500);
        if (Object o; gunObject(ped, &o) && isOn(o, g.parts[now].hash))
            Call().h(o.v).u(g.parts[now].hash).run(0x097C22FBD51D88D4ull);  // _REMOVE_WEAPON_OBJECT_COMPONENT
        return tell(own >= 0 ? "%s: built-in suppressor back on" : "%s: suppressor off", unique->name);
    }
    const Named& part = g.parts[next];
    if (!child(inv, owner, part.hash, g.partSlot, &r)) {
        stepsTo(b, g, part.hash, body.item());
        const Add res = addPart(ped, inv, part.hash, owner, g.partSlot);
        bool there = false;
        for (int i = 0; res == Add::Queued && i < 30 && !there; ++i) {
            wait(100);
            there = child(inv, owner, part.hash, g.partSlot, &r);
        }
        stepsBack();
        if (!there) {
            say(VISE_LOG_WARN, "%s: %s not added (%s)", unique->name, part.name,
                res == Add::Queued ? "queued, but never arrived" : res == Add::Refused ? "refused" : res == Add::NoSlot ? "no slot" : res == Add::Fault ? "fault" : "unsupported");
            redraw(ped, g.weapon);
            return tell(res == Add::Fault ? "%s: something went wrong. Quit without saving." :
                        "%s: the game didn't take the suppressor.", unique->name);
        }
    }
    const bool fitted = setFitted(inv, idOf(r), true, g.partSlot);
    dress(body.item(), fitted ? part.hash : 0);
    redraw(ped, g.weapon);
    if (!fitted) return tell("%s: the %s didn't go on.", unique->name, part.name);
    tell(show(ped, g, part.hash, body.item()) ? "%s: %s on" : "%s: %s is on in your inventory, but not on the gun you see.", unique->name, part.name);
}

// ---- every gun you own -----------------------------------------------------------------------------------------------
// The inventory (as Kerosene's inventory.cpp found it): a root > a node for each character (item 4F31C2D3) > their
// weapon locker (7A2BBA25) > their guns.
struct Owned { Id id; Rec rec; uint32_t who; };  // who: persistent character, 0 when it can't be told
constexpr uint32_t kJason = 0x072B3FF4, kLucia = 0xD058819F;
uint32_t kidsOf(const Rec& r) { return r.u32(0x38) < 4000 ? r.u32(0x38) : 4000; }
// Whose node: by the body item in its wardrobe (item 350BCC77), as Kerosene's wardrobe.cpp does. Kept per node slot.
uint32_t whose(int inv, const Rec& node) {
    static std::vector<std::pair<uint32_t, uint32_t>> known;
    for (const auto& k : known) if (k.first == node.slot()) return k.second;
    Rec w, body;
    for (uint32_t i = 0; i < kidsOf(node); ++i) {
        if (!getChild(inv, idOf(node), i, &w) || w.item() != 0x350BCC77u) continue;
        for (uint32_t k = 0; k < kidsOf(w); ++k) {
            if (!getChild(inv, idOf(w), k, &body) || (body.item() != 0x28B9713Fu && body.item() != 0xF31883A7u)) continue;
            known.push_back({node.slot(), body.item() == 0x28B9713Fu ? kJason : kLucia});
            return known.back().second;
        }
    }
    return 0;
}
bool ownedGuns(int inv, const Tables& t, std::vector<Owned>* out) {
    alignas(16) const uint64_t zero[4] = {};
    Id at_;
    Rec root, node, locker, c;
    out->clear();
    // up from something every story inventory has: the wardrobe, else the wallet
    if (!Call().u(uint32_t(inv)).p(zero).u(0x350BCC77u).u(0x3DABBFA7u).p(at_.v).yes(0xE7A37576779202C1ull) &&  // INVENTORY_GET_GUID_FROM_ITEMID
        !Call().u(uint32_t(inv)).p(zero).u(0x7C407083u).u(0xF8248DC6u).p(at_.v).yes(0xE7A37576779202C1ull))
        return false;
    for (int up = 0; up < 16 && getItem(inv, at_, &root); ++up) {
        Id parent;
        memcpy(parent.v, root.b + 0x14, 16);
        if (!(parent.v[0] | parent.v[1])) break;
        at_ = parent;
    }
    if (!getItem(inv, at_, &root)) return false;
    for (uint32_t i = 0; i < root.kids(); ++i) {
        if (!getChild(inv, at_, i, &node) || node.item() != 0x4F31C2D3u) continue;
        const uint32_t who = whose(inv, node);
        for (uint32_t k = 0; k < kidsOf(node); ++k) {
            if (!getChild(inv, idOf(node), k, &locker) || locker.item() != 0x7A2BBA25u) continue;
            for (uint32_t j = 0; j < kidsOf(locker); ++j) {
                uint32_t type = 0, kind = 0;
                if (!getChild(inv, idOf(locker), j, &c)) continue;
                const uintptr_t record = itemRecord(t, c.item(), &type);
                if (record && peek(record + 0x18, &kind) && kind == 0xE68A4A98u) out->push_back({idOf(c), c, who});  // a gun
            }
        }
    }
    return !out->empty();
}

// Every few seconds: each unique gun of yours with a fitted silencer has the silencer in its list, held or not. The
// weapon wheel takes a unique gun's badges from that list, so the silencer's badge comes and goes with it.
// There can be many copies of one gun (both characters', spare ones), and one list serves them all. The copy that counts:
// one of the character you are, then one carried (in the locker's gun slots), then the one last held, then one with a
// silencer: only F11 puts one on, so that is the copy you used.
#ifdef MODIFYUNIQUES_TEST  // the tests don't wait as long
constexpr int kQuickLooks = 4, kAllEvery = 1000;
#else
constexpr int kQuickLooks = 20, kAllEvery = 3000;
#endif
Id g_held;  // the gun last in the hand
struct Copy { uint32_t unique, part, who, slot; bool worn; Id id; };
template <class F> void narrow(std::vector<Copy>* v, F keep) {  // only those, unless there are none
    std::vector<Copy> some;
    for (const Copy& c : *v) if (keep(c)) some.push_back(c);
    if (!some.empty()) *v = some;
}
void keepAll() {
    static ULONGLONG due = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < due) return;
    due = now + kAllEvery;
    Call me, q, character;
    Tables t;
    if (!me.run(0x6471F11FF69D8A77ull) || !(me.c.returns[0] | me.c.returns[1])) return;
    const uint64_t ped[2] = {me.c.returns[0], me.c.returns[1]};
    if (!q.h(ped).run(0x5C09919CEC2DCB5Dull) || !readTables(&t)) return;
    const int inv = int(q.c.returns[0]);
    std::vector<Owned> guns;
    if (inv == 0 || inv == -1 || !ownedGuns(inv, t, &guns)) return;
    const uint32_t i_am = character.u(0).run(0x6BB683FC651CCE47ull) ? uint32_t(character.c.returns[0]) : 0;  // PLAYER::_GET_PLAYER_CHARACTER_HASH
    std::vector<Copy> copies;
    for (const Owned& o : guns)
        for (int n = 0; n < kGunCount; ++n) {
            if (kGuns[n].weapon != o.rec.item()) continue;
            Rec body, r;
            bool standard = false;
            const Named* u = wornUnique(inv, o.id, o.rec, kGuns[n], &body, &standard);
            if (!u || standard) continue;
            uint32_t part = 0;
            for (const Named& p : kGuns[n].parts)
                if (p.hash && child(inv, idOf(body), p.hash, kGuns[n].partSlot, &r) && r.fitted()) part = p.hash;
            copies.push_back({u->hash, part, o.who, o.rec.slot(), o.rec.fitted(), o.id});
        }
    std::string text;
    char line[160];
    for (size_t i = 0; i < copies.size(); ++i) {
        const uint32_t unique = copies[i].unique;
        bool before = false;
        for (size_t k = 0; k < i; ++k) before |= copies[k].unique == unique;
        if (before) continue;
        std::vector<Copy> v = copies;
        narrow(&v, [&](const Copy& c) { return c.unique == unique; });
        snprintf(line, sizeof(line), "%08X:", unique), text += line;
        for (const Copy& c : v)
            snprintf(line, sizeof(line), " %s/%08X%s/%08X", c.who == kJason ? "Jason" : c.who == kLucia ? "Lucia" : "?", c.slot, c.worn ? "*" : "", c.part), text += line;
        narrow(&v, [&](const Copy& c) { return c.who == i_am; });
        narrow(&v, [](const Copy& c) { return c.slot == 0x7A78C04Du || c.slot == 0xB0D77466u || c.slot == 0x1D2757A5u; });
        narrow(&v, [](const Copy& c) { return c.id.v[0] == g_held.v[0] && c.id.v[1] == g_held.v[1]; });
        narrow(&v, [](const Copy& c) { return c.part != 0; });
        const bool listed = dress(unique, v[0].part);
        snprintf(line, sizeof(line), " -> %08X%s%s\n", v[0].part, leftOut(unique) ? " (built-in one off)" : "", listed ? "" : " (its list isn't there yet)"), text += line;
    }
    static std::string last;  // logged when it changes
    if (text == last) return;
    last = text;
    say(VISE_LOG_INFO, "%u guns owned; you are %s. Copies of unique ones (whose/slot/silencer):", unsigned(guns.size()), i_am == kJason ? "Jason" : i_am == kLucia ? "Lucia" : "someone else");
    for (size_t at_ = 0, end; (end = text.find('\n', at_)) != std::string::npos; at_ = end + 1) say(VISE_LOG_INFO, "  %s", text.substr(at_, end - at_).c_str());
}

// A gun whose silencer was fitted before (a save loaded, the other character): its list gets the silencer once the gun
// is in the hand, and a gun without one gets the plain list back. Right after a save is loaded the list may not be there
// yet: then it is looked for until it is, twice a second for ten seconds and every three seconds after that.
void keepShown() {
    static ULONGLONG due = 0;
    static Id last;
    static int asked = 0, waited = 0;  // times the game was asked to dress the gun again, times its list wasn't there
    const ULONGLONG now = GetTickCount64();
    if (now < due) return;
    due = now + 500;
    Call me, q;
    if (!me.run(0x6471F11FF69D8A77ull) || !(me.c.returns[0] | me.c.returns[1])) return;
    const uint64_t ped[2] = {me.c.returns[0], me.c.returns[1]};
    Id held;
    Rec gunRec, body, r;
    if (!Call().h(ped).p(held.v).yes(0xC498B5E24B6DE1D7ull) || !q.h(ped).run(0x5C09919CEC2DCB5Dull)) return;
    const int inv = int(q.c.returns[0]);
    if (inv == 0 || inv == -1 || !getItem(inv, held, &gunRec)) return;
    if (last.v[0] != held.v[0] || last.v[1] != held.v[1]) g_held = last = held, asked = waited = 0;
    int n = 0;
    while (n < kGunCount && kGuns[n].weapon != gunRec.item()) ++n;
    if (n == kGunCount) return;
    bool standard = false;
    const Named* unique = wornUnique(inv, held, gunRec, kGuns[n], &body, &standard);
    if (!unique || standard) return;
    uint32_t part = 0;
    for (const Named& p : kGuns[n].parts)
        if (p.hash && child(inv, idOf(body), p.hash, kGuns[n].partSlot, &r) && r.fitted()) part = p.hash;
    const uint32_t out = leftOut(unique->hash);
    if (!part && !out) return undress(unique->hash);
    Object o;
    if (!gunObject(ped, &o)) return;
    if (!dress(unique->hash, part)) {
        if (++waited > kQuickLooks) due = now + 3000;
        return;
    }
    if (waited) say(VISE_LOG_INFO, "%s: its list is there now, after %d looks", unique->name, waited), asked = waited = 0;
    if (asked >= 3 || (part ? isOn(o, part) : !isOn(o, out))) return;
    ++asked;
    if (part) putOn(o, part); else bare(ped, out);
}

void endWatch() {
    g_stop = true;
    if (g_thread) WaitForSingleObject(g_thread, 2000), CloseHandle(g_thread), g_thread = nullptr;
}

// ---- plugin ----------------------------------------------------------------------------------------------------------
void VISE_CALL onKey(void*, uint32_t vk, int32_t down, uint32_t mods) {
    if (vk == kKey && down && !(mods & VISE_KEY_MOD_REPEAT)) g_pressed = true;
}

void VISE_CALL script(void*) {
    int reported = 0;
    while (!g_stop) {
        if (const int bodies = g_given.bodies; bodies != reported) {
            reported = bodies;
            say(VISE_LOG_INFO, "%d unique bodies have part slots, %s the character was there (%u ms after loading)", bodies,
                g_given.early ? "before" : "after", g_given.ms.load());
        }
        if (g_pressed.exchange(false)) {
            int32_t menu = 0;
            if (g_host->is_menu_open(g_host->ctx, &menu) != VISE_OK || !menu) useKey();
            g_pressed = false;  // presses made meanwhile don't pile up
        }
        keepAll();
        keepShown();
        wait(0);
    }
}

}  // namespace

#ifdef MODIFYUNIQUES_TEST
extern "C" __declspec(dllexport) void modifyuniques_test_add(int (*f)(int, uint32_t, const uint64_t*, uint32_t)) {
    static int (*s)(int, uint32_t, const uint64_t*, uint32_t);
    s = f;
    g_testAdd = f ? +[](int inv, uint32_t item, const Id& p, uint32_t slot) { return s(inv, item, p.v, slot); } : nullptr;
}
#endif

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    if (!info) return VISE_ERR_INVALID_ARG;
    if (g_host) return VISE_ERR_ALREADY_REGISTERED;
    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (host->target_image(host->ctx, &image) != VISE_OK || std::string(image.build.data, image.build.len) != "1.0.2.1")
        return VISE_ERR_NOT_SUPPORTED;  // the addresses above are this version's
    g_base = image.base_address;
    g_host = host;
    load();
    g_thread = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr);
    if (!g_thread) {
        g_host = nullptr;
        return VISE_ERR_INTERNAL;
    }
    vise_status_t s = host->register_script(host->ctx, script, nullptr, &g_script);
    if (s == VISE_OK) s = host->register_key(host->ctx, onKey, nullptr, &g_keyHandle);
    if (s != VISE_OK) {
        endWatch();
        if (vise_handle_valid(g_script)) host->unregister_script(host->ctx, g_script);
        g_host = nullptr;
        return s;
    }
    static const char name[] = "modify-uniques", version[] = "0.8.9", author[] = "ModifyUniques";
    *info = vise_plugin_info_v1{sizeof(*info), VISE_ABI_MAJOR, VISE_ABI_MINOR, {name, sizeof(name) - 1}, {version, sizeof(version) - 1}, {author, sizeof(author) - 1}};
    say(VISE_LOG_INFO, "0.8.9 loaded: F11 with a unique gun in hand");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (!g_host || host != g_host) return;
    endWatch();
    stepsBack();
    undressAll();
    host->unregister_key(host->ctx, g_keyHandle);
    host->unregister_script(host->ctx, g_script);
    g_host = nullptr;
}
