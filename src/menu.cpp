
#include "menu.h"
#include "globals.h"
#include "recipe.h"
#include "furnace.h"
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

void Close(Pet& pt) {
    if (!pt.invOpen) {
        pt.uiKind = 0;
        return;
    }
    if (pt.uiKind == 0 && pt.gameMode == GameMode::Creative) {
        pt.inv.carried.clear();
        pt.inv.result.clear();
    } else {
        InvReleaseMenu(pt);
    }
    pt.invOpen = false;
    pt.uiKind = 0;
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

}   
