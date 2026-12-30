
#include "furnace.h"
#include "globals.h"
#include "recipe.h"
#include "registry.h"
#include "mining.h"
#include "dropitems.h"
#include "lighting.h"
#include "log.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace furnace {
namespace {

constexpr int kFurnaceBlock = 124;

using Vault = std::unordered_map<uint64_t, State>;

Vault& AllFurnaces() {
    static Vault store;
    return store;
}

bool HasFurnaceBlock(int band, int col, int row) {
    const auto& world = band ? g_worldBg : g_world;
    auto it = world.find(CellKey(col, row));
    return it != world.end() && it->second == kFurnaceBlock;
}


bool OutputCanAccept(const State& st, const ItemStack& product) {
    const ItemStack& out = st.items[2];
    if (out.isEmpty()) return true;
    if (!SameItemSameComponents(out, product)) return false;
    int cap = std::min(64, product.maxStack());
    return out.count + product.count <= cap;
}

void ResetCookingForInput(State& st) {
    st.cookSpan = TotalCookTime(st.items[0]);
    st.cookDone = 0;
}

struct SmeltJob {
    const recipe::Recipe* rec = nullptr;
    ItemStack product;
    bool hasRecipe = false;
    bool valid = false;
};

struct TickTrace {
    bool litBefore = false;
    bool litAfter = false;
};

SmeltJob FindSmeltJob(const State& st) {
    SmeltJob job;
    if (st.items[0].isEmpty()) return job;
    job.rec = recipe::FindSmelting(st.items[0]);
    if (!job.rec) return job;
    job.hasRecipe = true;
    job.product = MakeItemStack(job.rec->resultItem, job.rec->resultCount);
    job.valid = !job.product.isEmpty() && OutputCanAccept(st, job.product);
    return job;
}


bool ConsumeFuelPhase(State& st, TickTrace& trace) {
    trace.litBefore = st.fuelLeft > 0;
    if (!trace.litBefore) return false;
    --st.fuelLeft;
    return st.fuelLeft > 0;
}


bool TryIgnitePhase(State& st, const SmeltJob& job) {
    if (!job.valid || st.items[1].isEmpty()) return false;
    const int span = BurnDuration(st.items[1]);
    st.fuelLeft = span;
    st.fuelSpan = span;
    if (span <= 0) return false;
    ShrinkStack(st.items[1], 1);
    return true;
}


void AdvanceCookPhase(State& st, const SmeltJob& job, int band, int col, int row) {
    ++st.cookDone;
    if (st.cookDone != st.cookSpan) return;
    st.cookDone = 0;
    st.cookSpan = job.rec->cookingTime;
    if (st.items[2].isEmpty()) st.items[2] = job.product;
    else GrowStack(st.items[2], job.product.count);
    ShrinkStack(st.items[0], 1);
    Glog("[furnace] smelt %s cell=(%d,%d) %s -> item=%d count=%d\n",
         job.rec->name.c_str(), col, row, band ? "bg" : "fg",
         job.rec->resultItem, job.rec->resultCount);
}


bool DecayCookPhase(State& st) {
    if (st.cookDone <= 0) return false;
    st.cookDone = std::clamp(st.cookDone - 2, 0, std::max(0, st.cookSpan));
    return true;
}

TickTrace RunFurnaceTick(State& st, int band, int col, int row) {
    TickTrace trace;
    bool lit = ConsumeFuelPhase(st, trace);
    const bool hasInput = !st.items[0].isEmpty();
    const bool hasFuel = !st.items[1].isEmpty();

    if (!lit && !(hasFuel && hasInput)) {
        DecayCookPhase(st);
        trace.litAfter = false;
        return trace;
    }
    if (!hasInput) {
        st.cookDone = 0;
        trace.litAfter = lit;
        return trace;
    }

    const SmeltJob job = FindSmeltJob(st);
    if (!job.hasRecipe) {
        
        trace.litAfter = lit;
        return trace;
    }
    if (!job.valid) {
        st.cookDone = 0;
        trace.litAfter = lit;
        return trace;
    }

    if (!lit) lit = TryIgnitePhase(st, job);
    if (!lit) {
        st.cookDone = 0;
        trace.litAfter = false;
        return trace;
    }
    AdvanceCookPhase(st, job, band, col, row);
    trace.litAfter = true;
    return trace;
}

void AdvanceOneTick(State& st, int band, int col, int row) {
    const TickTrace trace = RunFurnaceTick(st, band, col, row);
    if (trace.litBefore != trace.litAfter) {
        MarkLightDirty();
        Glog("[furnace] LIT=%d cell=(%d,%d) %s\n", trace.litAfter ? 1 : 0, col, row, band ? "bg" : "fg");
    }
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

bool IsFuelId(int itemId) {
    const mc::ItemProps* props = mc::ItemById(itemId);
    return props && props->burnTicks > 0;
}

bool IsFuelItem(const ItemStack& st) {
    return !st.isEmpty() && IsFuelId(st.item);
}

bool CanSmelt(const ItemStack& input) {
    return !input.isEmpty() && recipe::FindSmelting(input) != nullptr;
}

int BurnDuration(const ItemStack& fuel) {
    if (fuel.isEmpty()) return 0;
    const mc::ItemProps* props = mc::ItemById(fuel.item);
    return (props && props->burnTicks > 0) ? props->burnTicks : 0;
}

int TotalCookTime(const ItemStack& input) {
    if (!input.isEmpty()) {
        if (const recipe::Recipe* rec = recipe::FindSmelting(input)) return rec->cookingTime;
    }
    return 200;
}

bool CanPlaceItem(int slot, const ItemStack& stack) {
    if (slot == 2) return false;
    if (slot != 1) return true;
    return IsFuelItem(stack);
}

State* Find(int band, int col, int row) {
    Vault& store = AllFurnaces();
    auto it = store.find(MakeKey(band, col, row));
    return it == store.end() ? nullptr : &it->second;
}

State& GetOrCreate(int band, int col, int row) {
    return AllFurnaces()[MakeKey(band, col, row)];
}

bool IsLitAt(int band, int col, int row) {
    const State* st = Find(band, col, row);
    return st && st->fuelLeft > 0;
}

void SetSlot(const Ref& r, int slot, const ItemStack& stack) {
    if (slot < 0 || slot > 2) return;
    State& st = GetOrCreate(r.band, r.col, r.row);
    ItemStack old = st.items[slot];
    ItemStack next = stack;
    if (next.isEmpty()) {
        next.clear();
    } else {
        int limit = std::min(64, next.maxStack());
        if (next.count > limit) next.count = limit;
    }
    bool unchanged = !next.isEmpty() && SameItemSameComponents(old, next);
    st.items[slot] = next;
    if (slot == 0 && !unchanged) ResetCookingForInput(st);
}

void NotifyInputChanged(const Ref& r, const ItemStack& oldStack) {
    State* st = Find(r.band, r.col, r.row);
    if (!st) return;
    const ItemStack& current = st->items[0];
    if (current.isEmpty() || !SameItemSameComponents(oldStack, current)) ResetCookingForInput(*st);
}

void SetAiSlow(const Ref& r, bool slow) {
    if (State* st = Find(r.band, r.col, r.row)) st->aiSlow = slow;
}

void Tick20() {
    Vault& store = AllFurnaces();
    if (store.empty()) return;
    static unsigned long tickNo = 0;
    ++tickNo;
    for (auto& entry : store) {
        int band = 0, col = 0, row = 0;
        DecodeKey(entry.first, band, col, row);
        if (!HasFurnaceBlock(band, col, row)) continue;
        
        if (entry.second.aiSlow && (tickNo & 1UL)) continue;
        AdvanceOneTick(entry.second, band, col, row);
    }
}

void ResetAll() { AllFurnaces().clear(); }

void ClearBand(int band) {
    Vault& store = AllFurnaces();
    for (auto it = store.begin(); it != store.end();) {
        int b = 0, c = 0, r = 0;
        DecodeKey(it->first, b, c, r);
        if (b == band) it = store.erase(it);
        else ++it;
    }
}

void EnsureAll() {
    Vault& store = AllFurnaces();
    for (auto it = store.begin(); it != store.end();) {
        int b = 0, c = 0, r = 0;
        DecodeKey(it->first, b, c, r);
        if (!HasFurnaceBlock(b, c, r)) it = store.erase(it);
        else ++it;
    }
    auto addMissing = [&](const std::unordered_map<long long, int>& world, int band) {
        for (const auto& cell : world) {
            if (cell.second != kFurnaceBlock) continue;
            int col = (int)(cell.first >> 32);
            int row = (int)(unsigned)(cell.first & 0xffffffffULL);
            store.try_emplace(MakeKey(band, col, row));
        }
    };
    addMissing(g_world, 0);
    addMissing(g_worldBg, 1);
}

void OnBlockBroken(int band, int col, int row, bool dropItems) {
    Vault& store = AllFurnaces();
    auto it = store.find(MakeKey(band, col, row));
    if (it == store.end()) return;
    State snapshot = it->second;
    store.erase(it);
    if (!dropItems) return;
    for (int k = 0; k < 3; ++k) {
        if (snapshot.items[k].isEmpty()) continue;
        DropStackAtCell(col, row, band, snapshot.items[k].item, snapshot.items[k].count);
    }
    Glog("[furnace] broken cell=(%d,%d) %s -> dropped contents\n",
         col, row, band ? "bg" : "fg");
}

bool FindNearby(const Pet& pt, Ref& out) {
    const float bs = BLOCK_PX * g_scale;
    if (bs < 1.0f) return false;
    const float px = (pt.p.x - g_worldOx) / bs;
    const float py = (g_worldGround - pt.p.y) / bs;
    bool found = false;
    double bestDist = 1e30;

    auto inspect = [&](const std::unordered_map<long long, int>& world, int band) {
        for (const auto& cell : world) {
            if (cell.second != kFurnaceBlock) continue;
            int col = (int)(cell.first >> 32);
            int row = (int)(unsigned)(cell.first & 0xffffffffULL);
            if (!mining::InBlockInteractionRange(pt, col, row, band)) continue;
            double dx = (col + 0.5) - px;
            double dy = (row + 0.5) - py;
            double d2 = dx * dx + dy * dy;
            if (d2 < bestDist) {
                bestDist = d2;
                out = Ref{ band, col, row };
                found = true;
            }
        }
    };
    inspect(g_world, 0);
    inspect(g_worldBg, 1);
    return found;
}

int InsertFromInventory(Pet& pt, const Ref& r, int slot, int itemId, int count) {
    if (slot < 0 || slot > 1 || count <= 0) return 0;
    if (pt.invOpen) {
        Glog("[furnace] ai insert blocked: pet%d UI open\n", pt.id);
        return 0;
    }
    if (!mc::ItemById(itemId)) return 0;
    ItemStack sample = MakeItemStack(itemId, 1);
    if (sample.isEmpty() || !CanPlaceItem(slot, sample)) {
        Glog("[furnace] ai insert reject slot=%d item=%d (canPlaceItem=false)\n", slot, itemId);
        return 0;
    }
    State& st = GetOrCreate(r.band, r.col, r.row);
    ItemStack movedStack = st.items[slot];
    if (!movedStack.isEmpty() && movedStack.item != itemId) return 0;
    int capacity = std::min(64, movedStack.isEmpty() ? sample.maxStack() : movedStack.maxStack());
    int room = capacity - (movedStack.isEmpty() ? 0 : movedStack.count);
    int demand = std::min(count, room);
    if (demand <= 0) return 0;

    int moved = 0;
    for (int i = 0; i < 36 && demand > 0; ++i) {
        ItemStack& src = pt.inv.slots[i];
        if (src.isEmpty() || src.item != itemId) continue;
        if (movedStack.isEmpty()) {
            movedStack = src;
            movedStack.count = 0;
            capacity = std::min(64, movedStack.maxStack());
            demand = std::min(count, capacity);
        } else if (!SameItemSameComponents(src, movedStack)) {
            continue;
        }
        int take = std::min(demand, src.count);
        ShrinkStack(src, take);
        movedStack.count += take;
        moved += take;
        demand -= take;
    }
    if (moved > 0) {
        SetSlot(r, slot, movedStack);
        Glog("[furnace] ai insert pet%d cell=(%d,%d,%d) slot=%d item=%d count=%d\n",
             pt.id, r.band, r.col, r.row, slot, itemId, moved);
    } else {
        Glog("[furnace] ai insert fail pet%d: no matching inventory items item=%d\n", pt.id, itemId);
    }
    return moved;
}

int TakeSlotToInventory(Pet& pt, const Ref& r, int slot, int* takenOut) {
    if (takenOut) *takenOut = 0;
    if (slot < 0 || slot > 2) return 0;
    if (pt.invOpen) {
        Glog("[furnace] ai take blocked: pet%d UI open\n", pt.id);
        return 0;
    }
    State* st = Find(r.band, r.col, r.row);
    if (!st || st->items[slot].isEmpty()) return 0;
    const ItemStack before = st->items[slot];
    ItemStack pending = before;
    InvAddItem(pt, pending);
    int moved = before.count - (pending.isEmpty() ? 0 : pending.count);
    if (moved <= 0) {
        Glog("[furnace] ai take fail pet%d: inventory full (slot=%d item=%d)\n",
             pt.id, slot, before.item);
        return 0;
    }
    ItemStack remain = before;
    ShrinkStack(remain, moved);
    SetSlot(r, slot, remain);
    if (takenOut) *takenOut = moved;
    Glog("[furnace] ai take pet%d cell=(%d,%d,%d) slot=%d item=%d count=%d\n",
         pt.id, r.band, r.col, r.row, slot, before.item, moved);
    return moved;
}

const std::unordered_map<uint64_t, State>& All() { return AllFurnaces(); }

std::string DebugInfo() {
    const Vault& store = AllFurnaces();
    std::string text;
    char buf[512];
    snprintf(buf, sizeof(buf), "furnaces=%zu\n", store.size());
    text += buf;
    auto stackText = [](const ItemStack& s, char* dst, size_t cap) {
        if (s.isEmpty()) snprintf(dst, cap, "-");
        else snprintf(dst, cap, "%d,%d,%d", s.item, s.count, s.damage);
    };
    for (const auto& entry : store) {
        int band = 0, col = 0, row = 0;
        DecodeKey(entry.first, band, col, row);
        const State& s = entry.second;
        char inBuf[64], fuelBuf[64], outBuf[64];
        stackText(s.items[0], inBuf, sizeof(inBuf));
        stackText(s.items[1], fuelBuf, sizeof(fuelBuf));
        stackText(s.items[2], outBuf, sizeof(outBuf));
        snprintf(buf, sizeof(buf),
                 "fn %s(%d,%d) lit=%d/%d cook=%d/%d in=%s fuel=%s out=%s\n",
                 band ? "bg" : "fg", col, row, s.fuelLeft, s.fuelSpan,
                 s.cookDone, s.cookSpan, inBuf, fuelBuf, outBuf);
        text += buf;
    }
    return text;
}

}   
