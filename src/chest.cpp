
#include "chest.h"
#include "globals.h"
#include "registry.h"
#include "dropitems.h"
#include "sound.h"
#include "camp.h"
#include "log.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace chest {
namespace {

using Vault = std::unordered_map<uint64_t, State>;

Vault& AllChests() {
    static Vault store;
    return store;
}

int ChestIdAt(int band, int col, int row) {
    const auto& world = band ? g_worldBg : g_world;
    auto it = world.find(CellKey(col, row));
    return (it != world.end() && it->second == kChestBlock) ? it->second : -1;
}

float RandPitch() {   
    return 0.9f + (float)(std::rand() % 1001) * 0.0001f;
}

}   

uint64_t MakeKey(int band, int col, int row) {
    return ((uint64_t)(uint32_t)(band & 1) << 63) |
           ((uint64_t)(uint32_t)col << 31) |
           ((uint64_t)(uint32_t)row & 0x7fffffffULL);
}

void DecodeKey(uint64_t key, int& band, int& col, int& row) {
    band = (int)((key >> 63) & 1ULL);
    col = (int)(int32_t)(uint32_t)((key >> 31) & 0xffffffffULL);
    row = (int)(key & 0x7fffffffULL);
}

bool IsChestBlockAt(int band, int col, int row) {
    return ChestIdAt(band, col, row) == kChestBlock;
}

State* Find(int band, int col, int row) {
    Vault& store = AllChests();
    auto it = store.find(MakeKey(band, col, row));
    return it == store.end() ? nullptr : &it->second;
}

State& GetOrCreate(int band, int col, int row) {
    return AllChests()[MakeKey(band, col, row)];
}


Pair ResolvePair(int band, int col, int row) {
    Pair p;
    if (!IsChestBlockAt(band, col, row)) return p;
    
    int start = col;
    int guard = 0;
    while (IsChestBlockAt(band, start - 1, row) && guard++ < 64) --start;
    int runLen = 1;
    guard = 0;
    while (IsChestBlockAt(band, start + runLen, row) && guard++ < 64) ++runLen;
    int pairIndex = (col - start) / 2;
    int left = start + pairIndex * 2;
    const bool two = pairIndex * 2 + 1 < runLen;
    
    if (two) GetOrCreate(band, left + 1, row);
    GetOrCreate(band, left, row);
    p.first = { band, left, row };
    p.s1 = Find(band, left, row);
    if (two) {
        p.second = { band, left + 1, row };
        p.s2 = Find(band, left + 1, row);
        p.two = true;
    }
    return p;
}

int SlotCountAt(int band, int col, int row) {
    Pair p = ResolvePair(band, col, row);
    return p.slotCount();
}

ItemStack* SlotPtr(int band, int col, int row, int index) {
    Pair p = ResolvePair(band, col, row);
    if (!p.s1 || index < 0) return nullptr;
    if (index < kSlots) return &p.s1->items[index];
    if (!p.two || !p.s2) return nullptr;
    index -= kSlots;
    if (index >= kSlots) return nullptr;
    return &p.s2->items[index];
}

void OpenAt(int band, int col, int row) {
    Pair p = ResolvePair(band, col, row);
    State* states[2] = { p.s1, p.two ? p.s2 : nullptr };
    for (State* s : states) {
        if (!s) continue;
        if (s->openers <= 0) {
            
            Sound::PlayEvent("block.chest.open", 0.5f, RandPitch());
            Glog("[chest] open cell=(%d,%d) %s\n", col, row, band ? "bg" : "fg");
        }
        ++s->openers;
        s->shouldOpen = true;
    }
}

void CloseAt(int band, int col, int row) {
    State* s = Find(band, col, row);
    if (!s) return;
    
    Pair p = ResolvePair(band, col, row);
    State* states[2] = { p.s1, p.two ? p.s2 : nullptr };
    for (State* st : states) {
        if (!st || st->openers <= 0) continue;
        --st->openers;
        if (st->openers <= 0) {
            st->openers = 0;
            st->shouldOpen = false;
            
            Sound::PlayEvent("block.chest.close", 0.5f, RandPitch());
            Glog("[chest] close cell=(%d,%d) %s\n", p.first.col, p.first.row, p.first.band ? "bg" : "fg");
        }
    }
}

void CloseAllOpened() {
    for (auto& kv : AllChests()) {
        kv.second.openers = 0;
        kv.second.shouldOpen = false;
    }
}

float RenderOpen(int band, int col, int row) {
    const State* s = Find(band, col, row);
    if (!s) return 0.0f;
    float lid = std::clamp(s->openness, 0.0f, 1.0f);
    
    float inv = 1.0f - lid;
    float eased = 1.0f - inv * inv * inv;
    return std::clamp(eased, 0.0f, 1.0f);
}

void Tick20() {
    Vault& store = AllChests();
    for (auto& kv : store) {
        State& s = kv.second;
        s.prevOpenness = s.openness;
        const float target = s.shouldOpen ? 1.0f : 0.0f;
        
        float delta = std::clamp(target - s.openness, -0.1f, 0.1f);
        s.openness = std::clamp(s.openness + delta, 0.0f, 1.0f);
    }
}

void ResetAll() { AllChests().clear(); }

void ClearBand(int band) {
    Vault& store = AllChests();
    for (auto it = store.begin(); it != store.end();) {
        int b = 0, c = 0, r = 0;
        DecodeKey(it->first, b, c, r);
        if (b == band) it = store.erase(it);
        else ++it;
    }
}

void EnsureAll() {
    Vault& store = AllChests();
    for (auto it = store.begin(); it != store.end();) {
        int b = 0, c = 0, r = 0;
        DecodeKey(it->first, b, c, r);
        if (!IsChestBlockAt(b, c, r)) it = store.erase(it);
        else ++it;
    }
    auto addMissing = [&](const std::unordered_map<long long, int>& world, int band) {
        for (const auto& cell : world) {
            if (cell.second != kChestBlock) continue;
            int col = (int)(cell.first >> 32);
            int row = (int)(unsigned)(cell.first & 0xffffffffULL);
            store.try_emplace(MakeKey(band, col, row));
        }
    };
    addMissing(g_world, 0);
    addMissing(g_worldBg, 1);
}

void OnBlockBroken(int band, int col, int row, bool dropItems) {
    Vault& store = AllChests();
    auto it = store.find(MakeKey(band, col, row));
    if (it == store.end()) return;
    State st = it->second;
    
    if (dropItems) {
        for (int i = 0; i < kSlots; ++i) {
            const ItemStack& s = st.items[i];
            if (s.isEmpty()) continue;
            DropStackAtCell(col, row, band, s.item, s.count);
        }
    }
    store.erase(it);
}

int CountItem(int itemId) {
    if (itemId < 0) return 0;
    int total = 0;
    for (const auto& kv : AllChests())
        for (const ItemStack& s : kv.second.items)
            if (!s.isEmpty() && s.item == itemId) total += s.count;
    return total;
}

bool WithdrawToPet(Pet& pt, int itemId, int count) {
    if (itemId < 0 || count <= 0) return false;
    int need = count;
    int gaveTotal = 0;
    for (auto& kv : AllChests()) {
        if (need <= 0) break;
        State& st = kv.second;
        for (int i = 0; i < kSlots && need > 0; ++i) {
            ItemStack& s = st.items[i];
            if (s.isEmpty() || s.item != itemId) continue;
            int take = std::min(need, s.count);
            ItemStack stack = MakeItemStack(itemId, take);
            InvAddItem(pt, stack);           
            int gave = take - stack.count;
            if (gave <= 0) continue;
            s.count -= gave;
            if (s.count <= 0) s.clear();
            gaveTotal += gave;
            need -= gave;
            int b = 0, c = 0, r = 0;
            DecodeKey(kv.first, b, c, r);
            Glog("[chest] pet%d withdraw item=%d gave=%d cell=(%d,%d) %s total=%d\n",
                 pt.id, itemId, gave, c, r, b ? "bg" : "fg", gaveTotal);
        }
    }
    return gaveTotal > 0;
}

bool IsEmptyAll() {
    for (const auto& kv : AllChests())
        for (const ItemStack& s : kv.second.items)
            if (!s.isEmpty()) return false;
    return true;
}

std::wstring Describe() {
    
    std::map<int, int> total;
    int boxes = 0;
    for (const auto& kv : AllChests()) {
        boxes++;
        for (const ItemStack& s : kv.second.items)
            if (!s.isEmpty()) total[s.item] += s.count;
    }
    std::wstring w = L"世界箱子：共 " + std::to_wstring(boxes) + L" 个\n";
    bool any = false;
    for (const auto& kv : total) {
        any = true;
        w += L"  ";
        w += camp::ItemZh(kv.first);
        w += L" ×";
        w += std::to_wstring(kv.second);
        w += L"\n";
    }
    if (!any) w += L"  （箱子都是空的 —— 在「玩家模式」里放置箱子，右键打开箱子放入物资）\n";
    return w;
}

void SaveRows(std::vector<std::string>& rows) {
    char buf[64];
    for (const auto& kv : AllChests()) {
        const State& st = kv.second;
        bool nonEmpty = false;
        for (const ItemStack& s : st.items) if (!s.isEmpty()) { nonEmpty = true; break; }
        if (!nonEmpty) continue;   
        int b = 0, c = 0, r = 0;
        DecodeKey(kv.first, b, c, r);
        std::string row = "ch|";
        snprintf(buf, sizeof(buf), "%d|%d|%d", b, c, r);
        row += buf;
        for (const ItemStack& s : st.items) {
            if (s.isEmpty()) continue;
            snprintf(buf, sizeof(buf), "|%d,%d,%d", s.item, s.count, s.damage);
            row += buf;
        }
        rows.push_back(row);
    }
}

bool LoadRow(const std::string& row) {
    if (row.rfind("ch|", 0) != 0) return false;
    int band = 0, col = 0, rowy = 0;
    size_t pos = 3;
    int consumed = 0;
    if (sscanf(row.c_str() + pos, "%d|%d|%d%n", &band, &col, &rowy, &consumed) != 3) return false;
    pos += (size_t)consumed;
    State& st = GetOrCreate(band, col, rowy);
    for (auto& s : st.items) s.clear();
    int slot = 0;
    while (pos < row.size()) {
        while (pos < row.size() && row[pos] == '|') ++pos;
        if (pos >= row.size() || slot >= kSlots) break;
        int item = -1, cnt = 0, dmg = 0;
        int got = 0;
        if (sscanf(row.c_str() + pos, "%d,%d,%d%n", &item, &cnt, &dmg, &got) != 3) break;
        pos += (size_t)got;
        if (item >= 0 && cnt > 0) {
            ItemStack s = MakeItemStack(item, cnt);
            s.damage = std::max(0, dmg);
            if (!s.isEmpty()) {
                st.items[slot++] = s;
            }
        }
    }
    return true;
}

}   
