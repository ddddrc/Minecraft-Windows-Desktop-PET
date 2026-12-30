
#include "menu.h"
#include "globals.h"
#include "recipe.h"
#include "furnace.h"
#include "chest.h"
#include "mining.h"
#include "log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace menu {
namespace {

struct BlockHit {
    int band = 0;
    int col = 0;
    int row = 0;
    bool valid = false;
};

BlockHit ClosestBlockInReach(const Pet& pt, int blockId) {
    BlockHit hit;
    const float bs = BLOCK_PX * g_scale;
    if (bs < 1.0f) return hit;
    const float px = (pt.p.x - g_worldOx) / bs;
    const float py = (g_worldGround - pt.p.y) / bs;
    double nearest = 1e30;

    auto consider = [&](const std::unordered_map<long long, int>& world, int band) {
        for (const auto& cell : world) {
            if (cell.second != blockId) continue;
            int col = (int)(cell.first >> 32);
            int row = (int)(unsigned)(cell.first & 0xffffffffULL);
            if (!mining::InBlockInteractionRange(pt, col, row, band)) continue;
            double dx = (col + 0.5) - px;
            double dy = (row + 0.5) - py;
            double d2 = dx * dx + dy * dy;
            if (d2 < nearest) {
                nearest = d2;
                hit.band = band;
                hit.col = col;
                hit.row = row;
                hit.valid = true;
            }
        }
    };
    consider(g_world, 0);
    consider(g_worldBg, 1);
    return hit;
}

struct IngredientNeed {
    const recipe::Ingredient* accept = nullptr;
    int cell = 0;
};

struct CraftPlan {
    const recipe::Recipe* rec = nullptr;
    int times = 0;
    int gridW = 0;
    int gridH = 0;
    int totalOutput = 0;
    std::vector<std::pair<int, int>> withdrawals;   
};

bool BuildPlan(const Pet& pt, const recipe::Recipe* rec, int wantCount, int gridW, int gridH,
               CraftPlan& plan) {
    plan = CraftPlan{};
    plan.rec = rec;
    plan.gridW = gridW;
    plan.gridH = gridH;
    if (!rec || rec->resultCount <= 0) return false;

    std::vector<IngredientNeed> needs;
    if (rec->kind == recipe::Kind::Shaped) {
        const int cells = rec->width * rec->height;
        for (int ci = 0; ci < cells; ++ci) {
            if (rec->grid[ci].isEmpty()) continue;
            const int gx = (rec->width > 0) ? (ci % rec->width) : 0;
            const int gy = (rec->width > 0) ? (ci / rec->width) : 0;
            if (gx >= gridW || gy >= gridH) return false;
            needs.push_back(IngredientNeed{ &rec->grid[ci], ci });
        }
    } else if (rec->kind == recipe::Kind::Shapeless) {
        for (int k = 0; k < (int)rec->ingredients.size(); ++k) {
            const int gx = k % gridW;
            const int gy = k / gridW;
            if (gy >= gridH) return false;
            needs.push_back(IngredientNeed{ &rec->ingredients[k], k });
        }
    } else {
        return false;
    }
    if (needs.empty()) return false;

    int times = (wantCount + rec->resultCount - 1) / rec->resultCount;
    if (times < 1) times = 1;
    if (times > 512) times = 512;

    std::array<int, 36> remaining{};
    for (int i = 0; i < 36; ++i)
        remaining[i] = pt.inv.slots[i].isEmpty() ? 0 : pt.inv.slots[i].count;

    std::vector<int> sampleNeed(needs.size(), -1);   
    plan.withdrawals.reserve((size_t)times * needs.size());

    for (int round = 0; round < times; ++round) {
        for (size_t ni = 0; ni < needs.size(); ++ni) {
            int picked = -1;
            for (int slot = 0; slot < 36; ++slot) {
                if (remaining[slot] <= 0) continue;
                ItemStack unit = pt.inv.slots[slot];
                unit.count = 1;
                if (needs[ni].accept && needs[ni].accept->matches(unit)) {
                    picked = slot;
                    break;
                }
            }
            if (picked < 0) return false;
            --remaining[picked];
            plan.withdrawals.emplace_back(picked, pt.inv.slots[picked].item);
            if (round == 0) sampleNeed[ni] = pt.inv.slots[picked].item;
        }
    }

    
    ItemStack grid[9];
    for (ItemStack& st : grid) st.clear();
    for (size_t ni = 0; ni < needs.size(); ++ni) {
        int pos = 0;
        if (rec->kind == recipe::Kind::Shaped) {
            const int gx = needs[ni].cell % rec->width;
            const int gy = needs[ni].cell / rec->width;
            pos = gx + gy * gridW;
        } else {
            pos = (int)(ni % (size_t)gridW) + (int)(ni / (size_t)gridW) * gridW;
        }
        if (pos < 0 || pos >= gridW * gridH) return false;
        grid[pos] = MakeItemStack(sampleNeed[ni], 1);
    }
    const recipe::Recipe* verified = recipe::FindCrafting(grid, gridW, gridH);
    if (!verified || verified->resultItem != rec->resultItem ||
        verified->resultCount != rec->resultCount) {
        Glog("[craft] AI pet%d recipe=%s grid validation failed\n", pt.id, rec->name.c_str());
        return false;
    }

    plan.times = times;
    plan.totalOutput = times * rec->resultCount;
    return true;
}

void CommitPlan(Pet& pt, CraftPlan& plan) {
    for (const auto& take : plan.withdrawals) {
        ItemStack& slot = pt.inv.slots[take.first];
        if (slot.isEmpty() || slot.item != take.second) continue;
        slot.count -= 1;
        if (slot.count <= 0) slot.clear();
    }
    const int total = plan.totalOutput;
    ItemStack probe = MakeItemStack(plan.rec->resultItem, 1);
    const int chunk = std::max(1, std::min(64, probe.maxStack()));
    int left = total;
    while (left > 0) {
        int n = std::min(left, chunk);
        ItemStack out = MakeItemStack(plan.rec->resultItem, n);
        if (out.isEmpty()) break;
        InvPlaceBackOrDrop(pt, out);
        left -= n;
    }
}

}   

void OpenInventory(Pet& pt) {
    pt.uiKind = 0;
    pt.invOpen = true;
    if (pt.gameMode == GameMode::Survival) InvUpdateCraftResult(pt);
    else pt.inv.result.clear();
}

bool OpenCraftingTable(Pet& pt) {
    if (pt.invOpen) return false;
    pt.uiKind = 1;
    pt.invOpen = true;
    InvUpdateCraftResult(pt);
    Glog("[menu] open crafting_table pet%d\n", pt.id);
    return true;
}

bool OpenFurnace(Pet& pt, int band, int col, int row) {
    if (pt.invOpen) return false;
    furnace::GetOrCreate(band, col, row);
    pt.uiKind = 2;
    pt.uiFurnaceBand = band;
    pt.uiFurnaceCol = col;
    pt.uiFurnaceRow = row;
    pt.invOpen = true;
    Glog("[menu] open furnace pet%d cell=(%d,%d) %s\n", pt.id, col, row, band ? "bg" : "fg");
    return true;
}

bool OpenChest(Pet& pt, int band, int col, int row) {
    if (pt.invOpen) return false;
    if (!chest::IsChestBlockAt(band, col, row)) return false;
    chest::OpenAt(band, col, row);
    pt.uiKind = 3;
    pt.uiChestBand = band;
    pt.uiChestCol = col;
    pt.uiChestRow = row;
    pt.invOpen = true;
    Glog("[menu] open chest pet%d cell=(%d,%d) %s slots=%d\n",
         pt.id, col, row, band ? "bg" : "fg", chest::SlotCountAt(band, col, row));
    return true;
}

void Close(Pet& pt) {
    pt.aiUiOpen = false;
    if (!pt.invOpen) {
        pt.uiKind = 0;
        return;
    }
    const int kind = pt.uiKind;
    const int cb = pt.uiChestBand, cc = pt.uiChestCol, cr = pt.uiChestRow;
    if (kind == 0 && pt.gameMode == GameMode::Creative) {
        pt.inv.carried.clear();
        pt.inv.result.clear();
    } else {
        InvReleaseMenu(pt);
    }
    if (kind == 3) chest::CloseAt(cb, cc, cr);   
    pt.invOpen = false;
    pt.uiKind = 0;
    pt.uiChestBand = pt.uiChestCol = pt.uiChestRow = 0;
    pt.inv.result.clear();
    pt.inv.result3.clear();
}

bool AiCraft(Pet& pt, int resultItem, int wantCount, int* craftedOut, int* craftsOut) {
    if (craftedOut) *craftedOut = 0;
    if (craftsOut) *craftsOut = 0;
    if (!pt.alive || pt.surv.dead) return false;
    if (pt.invOpen) {
        Glog("[craft] AI pet%d blocked: UI open\n", pt.id);
        return false;
    }
    if (wantCount <= 0) wantCount = 1;

    std::vector<const recipe::Recipe*> candidates = recipe::FindByResult(resultItem);
    if (candidates.empty()) {
        Glog("[craft] AI pet%d fail: no recipe for item=%d\n", pt.id, resultItem);
        return false;
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const recipe::Recipe* a, const recipe::Recipe* b) {
                         return a->fits2x2() > b->fits2x2();
                     });

    bool tableNeeded = false;
    BlockHit table;
    for (const recipe::Recipe* rec : candidates) {
        if (!rec || rec->resultCount <= 0 || rec->resultItem != resultItem) continue;
        const bool smallGrid = rec->fits2x2();
        if (!smallGrid) {
            tableNeeded = true;
            if (!table.valid) {
                table = ClosestBlockInReach(pt, 123);
                if (!table.valid) continue;
            }
        }
        const int gridW = smallGrid ? 2 : 3;
        const int gridH = smallGrid ? 2 : 3;
        CraftPlan plan;
        if (!BuildPlan(pt, rec, wantCount, gridW, gridH, plan)) continue;
        CommitPlan(pt, plan);
        if (craftedOut) *craftedOut = plan.totalOutput;
        if (craftsOut) *craftsOut = plan.times;
        Glog("[craft] AI pet%d recipe=%s times=%d grid=%dx%d%s -> item=%d x%d (real materials consumed)\n",
             pt.id, rec->name.c_str(), plan.times, gridW, gridH,
             smallGrid ? "" : " @crafting_table", rec->resultItem, plan.totalOutput);
        return true;
    }
    Glog("[craft] AI pet%d fail item=%d x%d (missing materials or %s)\n",
         pt.id, resultItem, wantCount,
         tableNeeded && !table.valid ? "crafting_table not in reach" : "insufficient materials");
    return false;
}

bool AiFurnaceNear(Pet& pt, int& band, int& col, int& row) {
    furnace::Ref ref;
    if (!furnace::FindNearby(pt, ref)) return false;
    band = ref.band;
    col = ref.col;
    row = ref.row;
    return true;
}

bool AiFurnaceDeposit(Pet& pt, int slot, int itemId, int count, int* movedOut) {
    if (movedOut) *movedOut = 0;
    if (!pt.alive || pt.surv.dead) return false;
    if (pt.invOpen) {
        Glog("[furnace] AI pet%d blocked: UI open\n", pt.id);
        return false;
    }
    furnace::Ref ref;
    if (!furnace::FindNearby(pt, ref)) {
        Glog("[furnace] AI pet%d fail: no furnace within reach (4.5 blocks)\n", pt.id);
        return false;
    }
    int moved = furnace::InsertFromInventory(pt, ref, slot, itemId, count);
    if (movedOut) *movedOut = moved;
    return moved > 0;
}

bool AiFurnaceTake(Pet& pt, int slot, int* takenOut) {
    if (takenOut) *takenOut = 0;
    if (!pt.alive || pt.surv.dead) return false;
    if (pt.invOpen) {
        Glog("[furnace] AI pet%d blocked: UI open\n", pt.id);
        return false;
    }
    furnace::Ref ref;
    if (!furnace::FindNearby(pt, ref)) {
        Glog("[furnace] AI pet%d fail: no furnace within reach (4.5 blocks)\n", pt.id);
        return false;
    }
    int moved = furnace::TakeSlotToInventory(pt, ref, slot);
    if (takenOut) *takenOut = moved;
    return moved > 0;
}




namespace {

int InventoryRoomFor(const Pet& pt, const ItemStack& stack) {
    if (stack.isEmpty()) return 0;
    const int limit = std::max(1, std::min(64, stack.maxStack()));
    int room = 0;
    for (int i = 0; i < 36; ++i) {
        const ItemStack& s = pt.inv.slots[i];
        if (s.isEmpty()) room += limit;
        else if (SameItemSameComponents(s, stack)) room += std::max(0, limit - s.count);
        if (room >= 4096) break;
    }
    return room;
}

}   

bool CanCraftAt(Pet& pt, int uiKind, int resultItem, int wantCount) {
    if (wantCount <= 0) wantCount = 1;
    const int gridW = (uiKind == 1) ? 3 : 2;
    for (const recipe::Recipe* rec : recipe::FindByResult(resultItem)) {
        if (!rec || rec->resultCount <= 0 || rec->resultItem != resultItem) continue;
        if (uiKind != 1 && !rec->fits2x2()) continue;
        CraftPlan plan;
        if (BuildPlan(pt, rec, wantCount, gridW, gridW, plan)) return true;
    }
    return false;
}

bool BuildUiCraftPlan(Pet& pt, int resultItem, int wantCount, std::vector<UiCraftStep>& steps,
                      int* totalOutput) {
    steps.clear();
    if (totalOutput) *totalOutput = 0;
    if (wantCount <= 0) wantCount = 1;
    const int gridW = (pt.uiKind == 1) ? 3 : (pt.uiKind == 0 ? 2 : 0);
    if (gridW == 0) return false;
    for (const recipe::Recipe* rec : recipe::FindByResult(resultItem)) {
        if (!rec || rec->resultCount <= 0 || rec->resultItem != resultItem) continue;
        if (gridW == 2 && !rec->fits2x2()) continue;
        CraftPlan plan;
        if (!BuildPlan(pt, rec, wantCount, gridW, gridW, plan)) continue;
        std::vector<int> cells;
        if (rec->kind == recipe::Kind::Shaped) {
            for (int ci = 0; ci < rec->width * rec->height; ++ci) {
                if (rec->grid[ci].isEmpty()) continue;
                const int gx = (rec->width > 0) ? (ci % rec->width) : 0;
                const int gy = (rec->width > 0) ? (ci / rec->width) : 0;
                if (gx >= gridW || gy >= gridW) continue;
                cells.push_back(gx + gy * gridW);
            }
        } else if (rec->kind == recipe::Kind::Shapeless) {
            for (int k = 0; k < (int)rec->ingredients.size(); ++k) {
                const int gx = k % gridW, gy = k / gridW;
                if (gy >= gridW) continue;
                cells.push_back(gx + gy * gridW);
            }
        } else {
            continue;
        }
        const size_t perRound = cells.size();
        if (perRound == 0 || plan.withdrawals.size() != perRound * (size_t)plan.times) continue;
        steps.reserve(plan.withdrawals.size() + (size_t)plan.times);
        for (int round = 0; round < plan.times; ++round) {
            for (size_t ni = 0; ni < perRound; ++ni) {
                UiCraftStep st;
                st.menuSlot = 1 + cells[ni];   
                st.itemId = plan.withdrawals[(size_t)round * perRound + ni].second;
                st.takeResult = false;
                steps.push_back(st);
            }
            UiCraftStep take;
            take.menuSlot = 0;
            take.takeResult = true;
            steps.push_back(take);
        }
        if (totalOutput) *totalOutput = plan.totalOutput;
        return true;
    }
    return false;
}

bool ApplyUiCraftStep(Pet& pt, const UiCraftStep& step, int* producedOut) {
    if (producedOut) *producedOut = 0;
    if (pt.uiKind != 0 && pt.uiKind != 1) return false;
    if (step.takeResult) {
        ItemStack* res = InvMenuStack(pt, 0);
        if (!res || res->isEmpty()) return false;
        ItemStack out = *res;
        const int cnt = out.count;
        if (InventoryRoomFor(pt, out) < cnt) return false;   
        InvConsumeCraftForResult(pt);   
        InvAddItem(pt, out);
        if (!out.isEmpty()) InvPlaceBackOrDrop(pt, out);
        if (producedOut) *producedOut = cnt;
        return true;
    }
    if (step.menuSlot <= 0 || step.itemId < 0) return false;
    int src = -1;
    for (int i = 0; i < 36; ++i) {
        const ItemStack& s = pt.inv.slots[i];
        if (!s.isEmpty() && s.item == step.itemId && s.count > 0) { src = i; break; }
    }
    if (src < 0) return false;
    ItemStack* cell = InvMenuStack(pt, step.menuSlot);
    if (!cell) return false;
    if (!cell->isEmpty()) {
        if (cell->item != step.itemId) return false;
        if (cell->count >= std::max(1, std::min(64, cell->maxStack()))) return false;
    }
    ItemStack& s = pt.inv.slots[src];
    s.count -= 1;
    if (s.count <= 0) s.clear();
    if (cell->isEmpty()) *cell = MakeItemStack(step.itemId, 1);
    else cell->count += 1;
    InvUpdateCraftResult(pt);
    return true;
}

int MoveInventoryToMenu(Pet& pt, int menuSlot, int itemId, int count) {
    if (itemId < 0 || count <= 0) return 0;
    ItemStack* dst = InvMenuStack(pt, menuSlot);
    if (!dst) return 0;
    ItemStack sample = MakeItemStack(itemId, 1);
    if (sample.isEmpty() || !InvMenuMayPlace(pt, menuSlot, sample)) return 0;
    if (!dst->isEmpty() && dst->item != itemId) return 0;
    const int limit = InvMenuSlotMaxStack(pt, menuSlot, sample);
    int room = limit - (dst->isEmpty() ? 0 : dst->count);
    int demand = std::min(count, room);
    if (demand <= 0) return 0;
    const bool ovenInput = (pt.uiKind == 2 && menuSlot == 0);
    ItemStack before;
    if (ovenInput) {
        if (ItemStack* s0 = InvMenuStack(pt, 0)) before = *s0;
    }
    int moved = 0;
    for (int i = 0; i < 36 && demand > 0; ++i) {
        ItemStack& src = pt.inv.slots[i];
        if (src.isEmpty() || src.item != itemId || src.count <= 0) continue;
        if (!dst->isEmpty() && !SameItemSameComponents(*dst, src)) continue;
        const int take = std::min(demand, src.count);
        if (dst->isEmpty()) {
            ItemStack piece = src;
            piece.count = take;
            *dst = piece;
        } else {
            dst->count += take;
        }
        ShrinkStack(src, take);
        moved += take;
        demand -= take;
    }
    if (moved > 0 && ovenInput)
        furnace::NotifyInputChanged(furnace::Ref{ pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow }, before);
    return moved;
}

int TakeMenuSlotToInventory(Pet& pt, int menuSlot, int count) {
    if (count <= 0) return 0;
    ItemStack* src = InvMenuStack(pt, menuSlot);
    if (!src || src->isEmpty()) return 0;
    const bool craftResult = (menuSlot == 0 && (pt.uiKind == 0 || pt.uiKind == 1));
    ItemStack before;
    ItemStack take = *src;
    if (count < take.count) take.count = count;
    if (craftResult && take.count < src->count) return 0;   
    if (InventoryRoomFor(pt, take) < take.count) return 0;
    before = *src;
    ItemStack toAdd = take;
    InvAddItem(pt, toAdd);
    const int moved = take.count - (toAdd.isEmpty() ? 0 : toAdd.count);
    if (moved <= 0) return 0;
    if (!toAdd.isEmpty()) InvPlaceBackOrDrop(pt, toAdd);
    if (craftResult) {
        InvConsumeCraftForResult(pt);   
    } else {
        ShrinkStack(*src, moved);
        if (src->isEmpty()) src->clear();
        if (pt.uiKind == 2 && menuSlot == 0)
            furnace::NotifyInputChanged(furnace::Ref{ pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow }, before);
    }
    return moved;
}

}   
