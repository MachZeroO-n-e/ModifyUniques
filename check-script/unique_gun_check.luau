-- Unique gun check (read only), for VISE 0.9.7 on GTA VI 1.0.2.1.
-- Question: is a unique gun's body missing part slots only because its item TYPE has none?
-- It copies a few item records out of memory, compares them and writes the answer to vise.log.
-- It changes nothing: no game file, no save, no memory, no item. Delete this file to remove it.

local TAG = "[UniqueGunCheck] "
local ITEM_MANAGER = 0x0ABB75A0 -- slot in the game image that points at the item manager (VISE, 1.0.2.1)
local ITEMS = { ptr = 0x58, count = 0x60, stride = 0x68 } -- item records: +0x10 item, +0x14 type
local TYPES = { ptr = 0x08, count = 0x10, stride = 0x38 } -- type records: the slots a type fits and has
local LIST_OFFSETS = { 0x08, 0x10, 0x18, 0x20, 0x28 }
local MAX_TRIES = 60

-- slot = where the body goes on the gun, body = its standard body, silencer = that body's silencer slot (0: none made)
local GUNS = {
    { gun = "Duke 1922", slot = 0x5EA59A44, body = 0x3CA840BD, silencer = 0xF7503AE7, uniques = { 0x0094BE96, 0x5A297B68, 0xDA248785, 0xA8151FF9, 0x017F9FED, 0x95CE7B6C, 0x95587C52, 0x70C4D65D, 0xE60B1C1F } },
    { gun = "Fairview Kalinga .50", slot = 0xE21F83C8, body = 0xF953C2DB, silencer = 0x00000000, uniques = { 0x9D09B5D0, 0x51D3A2E9, 0x64572C77 } },
    { gun = "Girardi ES9", slot = 0x8FC3C407, body = 0xC4EEF685, silencer = 0x386173CC, uniques = { 0x026F10C5, 0x599A84FE, 0xF823D5F4 } },
    { gun = "Girardi ES18", slot = 0x8DD79903, body = 0xDA862409, silencer = 0x386173CC, uniques = { 0xAB657CD9 } },
    { gun = "Klose K17", slot = 0xBE0CA251, body = 0x8926A49B, silencer = 0x548C62F1, uniques = { 0x64C5A615, 0x818F19BC, 0x520E3438, 0x4E1CCD51, 0x97E22C2F, 0xC8DB537A } },
    { gun = "Klose K17 MCD", slot = 0x7E3A4EBE, body = 0xC8A93DDC, silencer = 0x548C62F1, uniques = { 0x9E7557A0, 0x0EB9AEDE } },
    { gun = "Schlamm DRX", slot = 0x8F9ED57C, body = 0xB20F551E, silencer = 0xCD6D48B3, uniques = { 0x20F85842, 0xFA45F3CF } },
    { gun = "Scorpio Nipper .38", slot = 0xF9C2DF2E, body = 0xB4728725, silencer = 0x13588BF1, uniques = { 0x3A6BBCFC, 0xB1AC303B, 0xF71DD6DE, 0xE467D276, 0x4B76ED28 } },
    { gun = "Duke Mustang .357", slot = 0x31F89F84, body = 0xBCD9891E, silencer = 0x00000000, uniques = { 0x1FFF4D15, 0x56D31B70 } },
    { gun = "Hawk & Little .38", slot = 0x27608C92, body = 0x7DDB40FE, silencer = 0x00000000, uniques = { 0xE7A27CDF, 0x24708D4A, 0xD6587A06, 0xB45B016E, 0xDD6A1FB3 } },
    { gun = "Scorpio Akulus", slot = 0x2522B031, body = 0xD964B0E1, silencer = 0x00000000, uniques = { 0xCFE4614A, 0x4B9FC780 } },
    { gun = "Wortham WCR1", slot = 0xA87EA342, body = 0xA286D3BA, silencer = 0x00000000, uniques = { 0x3761EB13 } },
    { gun = "BZI Vatra", slot = 0x7FD4B26A, body = 0xE3124708, silencer = 0x00000000, uniques = { 0x0A9F3C6B, 0x7AC01354, 0xC40F3EC4, 0x2734929A } },
    { gun = "Deever Tech DSG", slot = 0x7AC9B65D, body = 0x75C8891D, silencer = 0x64BE7F46, uniques = { 0x21C5830F, 0x0BFAB262 } },
    { gun = "Schlamm DW-9", slot = 0xDA649DB4, body = 0x22B49BD0, silencer = 0x55F8E085, uniques = { 0x53371ED1, 0x879291FC } },
    { gun = "Vom Feuer VF5", slot = 0xA67D2C84, body = 0x7CBC35A1, silencer = 0xB77890EE, uniques = { 0x9DA186B7, 0x6856D78E, 0xE0FB4976 } },
    { gun = "Vom Feuer VF5C", slot = 0xB548F796, body = 0x7D2C4648, silencer = 0xB77890EE, uniques = { 0xE2E00556 } },
    { gun = "Wortham W-10", slot = 0xFE5D2084, body = 0xD01BFE8C, silencer = 0x0AB2AC21, uniques = { 0x7334A196, 0x9B775A81, 0x38065D83, 0x555E2464, 0x71500633, 0x71CE2F14 } },
    { gun = "Zhang Wu Type 9", slot = 0x9AABA63A, body = 0x37997652, silencer = 0x3102CE2A, uniques = { 0x4C727943, 0xF7D3F9B2, 0xFFB3151D } },
    { gun = "AdB FRA", slot = 0xCE7B3DBB, body = 0x6B9F99FB, silencer = 0x8F2BFA46, uniques = { 0xE2D331AF } },
    { gun = "Duke 556", slot = 0x57D30765, body = 0xCA5732BE, silencer = 0x9D37D1A6, uniques = { 0x5F754AA1, 0x2F1C94E7, 0xD127A8DF, 0x62DD0D81, 0x00E292B5, 0x60DAF863, 0x2D4B3165, 0x8AF6ECB7 } },
    { gun = "Hillinger Heathen", slot = 0xA4DBD8CA, body = 0xF1ED4101, silencer = 0x480546E9, uniques = { 0x1CDB2CBB, 0x4CD636AC } },
    { gun = "Kozlov Hind", slot = 0x20CBEDC5, body = 0x7B0B69C1, silencer = 0xA0FF9C8C, uniques = { 0xDAE3171D } },
    { gun = "Kozlov KZ-59", slot = 0x055BAF0C, body = 0x74890579, silencer = 0x39ADFA62, uniques = { 0x619A96E0, 0xEC0BDC6A, 0xC487DB86, 0x6FF3DB61, 0x2C65966E, 0xE4E24E72 } },
    { gun = "Vom Feuer VF-G1", slot = 0x28C55020, body = 0x5C7B1989, silencer = 0xEB26E538, uniques = { 0x9F65ABB0 } },
    { gun = "Hawk & Little Mediator", slot = 0x96FAC192, body = 0xB5704D02, silencer = 0x39016E3E, uniques = { 0x0616263A } },
    { gun = "Hillinger M306 TMR", slot = 0x15CAB0CF, body = 0x14212680, silencer = 0x14E01E0C, uniques = { 0xD6856F41 } },
    { gun = "Wortham W-14", slot = 0x6AFFFCD6, body = 0x7334BA7D, silencer = 0x25FAD758, uniques = { 0x6980D289, 0x5E50E4E2 } },
    { gun = "Wortham W-22", slot = 0xCC276EE2, body = 0xCE281F65, silencer = 0x21E24A4D, uniques = { 0x0CB1AC53, 0xDBCADD80 } },
    { gun = "Fortune & Son Gorse 425", slot = 0x04603BFB, body = 0x33A00291, silencer = 0xF52CD30E, uniques = { 0x6DBBEA37, 0x1EAC0CE3, 0xF1652289 } },
    { gun = "Fortune & Son Moreland 850", slot = 0x8840974A, body = 0x5E3316E5, silencer = 0xF52CD30E, uniques = { 0xFC3C459D, 0xA9D4522F, 0xA0BB0FA6 } },
    { gun = "Girardi AZ1200", slot = 0x8272885D, body = 0xAFC4AB95, silencer = 0x7A03BC8C, uniques = { 0xFE7650AC } },
    { gun = "Girardi Super400", slot = 0x2026EBBB, body = 0x4BCA61CF, silencer = 0xCC7F06B8, uniques = { 0x4024A027, 0x0D6F81AE } },
    { gun = "Girardi Verro", slot = 0x36F489AD, body = 0x14D0F57D, silencer = 0x7A03BC8C, uniques = { 0x92AC39DC } },
    { gun = "Goodwin Comshot 12", slot = 0x6D6A06CF, body = 0xD4CA8A71, silencer = 0x86540947, uniques = { 0xEC552A26, 0xA634A68B } },
    { gun = "Kozlov KVGA-12", slot = 0x55C29E75, body = 0xE0A915AD, silencer = 0x23B49915, uniques = { 0x79E5735B } },
    { gun = "Mason & Keen Longshot", slot = 0x9F690BD6, body = 0x20E33E89, silencer = 0x944F088F, uniques = { 0xD93F5080 } },
    { gun = "Mason & Keen Shortstraw", slot = 0xAB6E01BD, body = 0x6264C1DF, silencer = 0x00000000, uniques = { 0xE6E3A4E2 } },
    { gun = "Shrewsbury Drifter", slot = 0xF21BD861, body = 0xE05085EC, silencer = 0x00000000, uniques = { 0x80CDCB78, 0x11A1B24A } },
    { gun = "Shrewsbury Hobo", slot = 0xB0516924, body = 0xD9140C1B, silencer = 0x00000000, uniques = { 0x8BE3AA44, 0xD7979F08 } },
    { gun = "Fairview FF-50", slot = 0x3339B2CD, body = 0x8B6E8985, silencer = 0xF169C2C6, uniques = { 0x811509A3 } },
    { gun = "Fairview FF-SR", slot = 0xA09E1E6F, body = 0xA10AB209, silencer = 0x100CB60C, uniques = { 0xE96513DC } },
    { gun = "Fortune & Son Laird 350", slot = 0x6A05D6BC, body = 0xD7979509, silencer = 0x3272EEDB, uniques = { 0x0369E5C7, 0x50B817D4, 0x639CA278, 0x9D587F85, 0xB042CA80 } },
    { gun = "Shrewsbury SM-69", slot = 0xE6700882, body = 0xCF5303F3, silencer = 0xA2738E95, uniques = { 0x1D0118BB, 0xD1F59B29, 0x73196453, 0xF2ABAE5D } },
    { gun = "Shrewsbury SMS-01", slot = 0xE865FAB8, body = 0x11E019AA, silencer = 0xA2738E95, uniques = { 0x9BA43839, 0xF80BFC1E } },
    { gun = "Goodwin LMG 6", slot = 0x44FDAD6B, body = 0xA1BF5C2B, silencer = 0x40844537, uniques = { 0x9C1BF672, 0x0DCC553C } },
    { gun = "Bushcraft Knife", slot = 0x4E4E82C8, body = 0xD14DE608, silencer = 0x00000000, uniques = { 0xB8C92E0F, 0x50F88A6E, 0x83C4ECC5 } },
    { gun = "Combat Knife", slot = 0xC486CE2B, body = 0xB083398B, silencer = 0x00000000, uniques = { 0x6E8770BA } },
    { gun = "Diving Knife", slot = 0xC42B23AF, body = 0xFC8CDCA8, silencer = 0x00000000, uniques = { 0x02679E44, 0x8D73E454 } },
    { gun = "Aluminum Bat", slot = 0x733BBFF2, body = 0x35403F5D, silencer = 0x00000000, uniques = { 0x65761B58, 0xDB02C2BC } },
    { gun = "Baseball Bat", slot = 0x89CBC678, body = 0x9AFD79FB, silencer = 0x00000000, uniques = { 0x6267136C } },
}

local function log(text: string)
    vise.log(TAG .. text)
end

local function u16(b: buffer, at: number): number
    return buffer.readu16(b, at)
end

local function u32(b: buffer, at: number): number
    return buffer.readu32(b, at)
end

local function pointer(b: buffer, at: number): number
    return u32(b, at) + u32(b, at + 4) * 4294967296
end

local function plausible(p: number): boolean
    return p >= 0x10000 and p < 0x800000000000
end

local function read(at: number, size: number): buffer?
    if not plausible(at) then
        return nil
    end
    return vise.memory.read(at, size)
end

local function table_of(manager: number, where: any): any
    local head = read(manager + where.ptr, where.count - where.ptr + 2)
    if head == nil then
        return nil
    end
    local first, count = pointer(head, 0), u16(head, where.count - where.ptr)
    if not plausible(first) or count == 0 then
        return nil
    end
    return { first = first, count = count, stride = where.stride }
end

-- Both tables are sorted by the u32 key at +0.
local function find(t: any, key: number): buffer?
    local lo, hi = 0, t.count
    while lo < hi do
        local mid = (lo + hi) // 2
        local b = read(t.first + mid * t.stride, 4)
        if b == nil then
            return nil
        end
        if u32(b, 0) < key then
            lo = mid + 1
        else
            hi = mid
        end
    end
    if lo >= t.count then
        return nil
    end
    local record = read(t.first + lo * t.stride, t.stride)
    if record == nil or u32(record, 0) ~= key then
        return nil
    end
    return record
end

local function type_of(items: any, item: number): number?
    local record = find(items, item)
    if record == nil or u32(record, 0x10) ~= item then
        return nil
    end
    return u32(record, 0x14)
end

-- Every { pointer, u16 count } in a type record, by offset.
local function lists_of(record: buffer): { [number]: any }
    local out = {}
    for _, at in LIST_OFFSETS do
        local p, n = pointer(record, at), u16(record, at + 8)
        if plausible(p) and n > 0 and n <= 512 then
            out[at] = { first = p, count = n }
        end
    end
    return out
end

-- The list (by offset) that names `slot`. Entry size isn't documented, so the smallest one that fits is looked for.
local function list_with(lists: any, slot: number): number?
    if slot == 0 then
        return nil
    end
    for _, at in LIST_OFFSETS do
        local list = lists[at]
        if list ~= nil then
            for _, stride in { 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64 } do
                local b = read(list.first, math.min(list.count * stride, 4096))
                if b ~= nil then
                    for i = 0, buffer.len(b) // stride - 1 do
                        if u32(b, i * stride) == slot then
                            return at
                        end
                    end
                end
            end
        end
    end
    return nil
end

local function hex(b: buffer): string
    local out = {}
    for i = 0, buffer.len(b) // 4 - 1 do
        out[i + 1] = string.format("%08X", u32(b, i * 4))
    end
    return table.concat(out, " ")
end

local function counts(lists: any): string
    local out = {}
    for _, at in LIST_OFFSETS do
        if lists[at] ~= nil then
            table.insert(out, string.format("+%02X:%d", at, lists[at].count))
        end
    end
    return if #out > 0 then table.concat(out, " ") else "none"
end

local function ready(): any
    if not vise.native.available() then
        return nil
    end
    local ok, ped = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok or not vise.native.handle_valid(ped) then
        return nil
    end
    local ok_base, base = pcall(vise.native.call, "VISE::_GAME_IMAGE_BASE", "->u64")
    local address = if ok_base then tonumber(base) else nil
    if address == nil or address == 0 then
        return nil
    end
    local slot = read(address + ITEM_MANAGER, 8)
    if slot == nil then
        return nil
    end
    local manager = pointer(slot, 0)
    local items, types = table_of(manager, ITEMS), table_of(manager, TYPES)
    if items == nil or types == nil then
        return nil
    end
    return { items = items, types = types }
end

local total = { uniques = 0, yes = 0, own = 0, unread = 0 }

local function check(game: any, gun: any, detail: boolean)
    local body_type = type_of(game.items, gun.body)
    local body_record = if body_type ~= nil then find(game.types, body_type) else nil
    if body_type == nil or body_record == nil then
        total.uniques += #gun.uniques
        total.unread += #gun.uniques
        log(string.format("%s: standard body %08X not read", gun.gun, gun.body))
        return
    end
    local body_lists = lists_of(body_record)
    local silencer_at = list_with(body_lists, gun.silencer)
    local body_fits = list_with(body_lists, gun.slot)
    log(string.format("%s: body type %08X lists [%s] silencer slot %s, fits the gun %s", gun.gun, body_type,
        counts(body_lists),
        if gun.silencer == 0 then "not made" elseif silencer_at then string.format("+%02X", silencer_at) else "NOT FOUND",
        if body_fits then string.format("+%02X", body_fits) else "NOT FOUND"))
    if detail then
        log("raw body type: " .. hex(body_record))
        for at, list in body_lists do
            local b = read(list.first, math.min(list.count * 16, 256))
            log(string.format("raw +%02X: %s", at, if b then hex(b) else "unreadable"))
        end
    end
    for _, unique in gun.uniques do
        total.uniques += 1
        local unique_type = type_of(game.items, unique)
        local record = if unique_type ~= nil then find(game.types, unique_type) else nil
        if unique_type == nil or record == nil then
            total.unread += 1
            log(string.format("  %08X: not read", unique))
            continue
        end
        local lists = lists_of(record)
        local has = list_with(lists, gun.silencer) ~= nil
        local fits = list_with(lists, gun.slot) ~= nil
        local swap = silencer_at ~= nil and body_fits ~= nil and fits and not has and unique_type ~= body_type
        if swap then
            total.yes += 1
        elseif has then
            total.own += 1
        end
        log(string.format("  %08X: type %08X lists [%s] -> %s", unique, unique_type, counts(lists),
            if swap then "TYPE SWAP WOULD ADD THE SLOT" elseif has then "has the slot already" else "no"))
    end
end

local waited, tries, next_gun = 0, 0, 1
local game: any = nil
local done = false

vise.on_tick(function(dt: number)
    if done then
        return
    end
    waited += dt
    if game == nil then
        if waited < 5 then
            return
        end
        waited = 0
        tries += 1
        game = ready()
        if game == nil then
            if tries >= MAX_TRIES then
                done = true
                log("gave up: the item tables could not be read")
            end
            return
        end
        log(string.format("start: %d items, %d types", game.items.count, game.types.count))
    end
    -- One gun a tick, so the game never waits for this.
    local ok, problem = pcall(check, game, GUNS[next_gun], next_gun == 1)
    if not ok then
        done = true
        log("stopped: " .. tostring(problem))
        return
    end
    next_gun += 1
    if next_gun > #GUNS then
        done = true
        log(string.format("DONE: %d uniques, %d would gain a silencer slot, %d have one already, %d not read",
            total.uniques, total.yes, total.own, total.unread))
    end
end)
