

#include "inventory.h"
#include "globals.h"
#include "furnace.h"
#include "chest.h"
#include "recipe.h"
#include "dropitems.h"
#include "log.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>




ItemStack MakeItemStack(int item, int count, int damage) {
    ItemStack st;
    if (item < 0 || count <= 0 || mc::ItemById(item) == nullptr) return st;
    st.item = item;
    st.count = count;
    const int maxD = st.maxDamage();
    st.damage = (maxD > 0) ? std::clamp(damage, 0, maxD - 1) : 0;
    const int maxS = st.maxStack();
    if (maxS > 0 && st.count > maxS) st.count = maxS;
    return st;
}

bool SameItemStack(const ItemStack& a, const ItemStack& b) {
    const bool ae = a.isEmpty(), be = b.isEmpty();
    if (ae || be) return ae && be;
    return a.item == b.item;
}

bool SameItemSameComponents(const ItemStack& a, const ItemStack& b) {
    const bool ae = a.isEmpty(), be = b.isEmpty();
    if (ae || be) return ae && be;
    return a.item == b.item && a.damage == b.damage;
}

ItemStack SplitStack(ItemStack& s, int amount) {
    if (s.isEmpty() || amount <= 0) return ItemStack{};
    const int take = std::min(amount, s.count);
    ItemStack piece = s;
    piece.count = take;
    s.count -= take;
    if (s.count <= 0) s.clear();
    return piece;
}

void ShrinkStack(ItemStack& s, int amount) {
    if (amount <= 0) return;
    s.count -= amount;
    if (s.count <= 0) s.clear();
}

void GrowStack(ItemStack& s, int amount) {
    if (s.item < 0 || amount <= 0) return;
    s.count += amount;
}




namespace {

enum class SlotRole : uint8_t {
    Result,
    Craft2,
    Craft3,
    OvenIn,
    OvenFuel,
    OvenOut,
    Chest,
    Main,
    Hotbar,
};

struct SlotSpec {
    int menuSlot = 0;
    int x = 0;
    int y = 0;
    SlotRole role = SlotRole::Main;
    int index = 0;   
};

struct MenuLayout {
    std::vector<SlotSpec> slots;
};

const MenuLayout& LayoutOf(const Pet& pt) {
    if (pt.uiKind == 3) {
        
        
        static MenuLayout chestLayout;
        MenuLayout& L = chestLayout;
        L.slots.clear();
        auto add = [&](int menuSlot, int x, int y, SlotRole role, int index) {
            L.slots.push_back(SlotSpec{ menuSlot, x, y, role, index });
        };
        const int n = std::clamp(chest::SlotCountAt(pt.uiChestBand, pt.uiChestCol, pt.uiChestRow), 9, 54);
        for (int i = 0; i < n; ++i)
            add(i, 8 + (i % 9) * 18, 18 + (i / 9) * 18, SlotRole::Chest, i);
        const int invTop = 18 + (n / 9) * 18 + 13;
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 9; ++col)
                add(n + row * 9 + col, 8 + col * 18, invTop + row * 18, SlotRole::Main, 9 + row * 9 + col);
        for (int i = 0; i < 9; ++i)
            add(n + 27 + i, 8 + i * 18, invTop + 58, SlotRole::Hotbar, i);
        return L;
    }
    static MenuLayout layouts[3];
    static bool built[3] = { false, false, false };
    const int kind = (pt.uiKind >= 0 && pt.uiKind <= 2) ? pt.uiKind : 0;
    if (built[kind]) return layouts[kind];
    built[kind] = true;
    MenuLayout& L = layouts[kind];
    auto add = [&](int menuSlot, int x, int y, SlotRole role, int index) {
        L.slots.push_back(SlotSpec{ menuSlot, x, y, role, index });
    };
    if (kind == 1) {
        add(0, 124, 35, SlotRole::Result, 0);
        for (int gy = 0; gy < 3; ++gy)
            for (int gx = 0; gx < 3; ++gx)
                add(1 + gx + gy * 3, 30 + gx * 18, 17 + gy * 18, SlotRole::Craft3, gx + gy * 3);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 9; ++col)
                add(10 + row * 9 + col, 8 + col * 18, 84 + row * 18, SlotRole::Main, 9 + row * 9 + col);
        for (int i = 0; i < 9; ++i)
            add(37 + i, 8 + i * 18, 142, SlotRole::Hotbar, i);
        return L;
    }
    if (kind == 2) {
        add(0, 56, 17, SlotRole::OvenIn, 0);
        add(1, 56, 53, SlotRole::OvenFuel, 1);
        add(2, 116, 35, SlotRole::OvenOut, 2);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 9; ++col)
                add(3 + row * 9 + col, 8 + col * 18, 84 + row * 18, SlotRole::Main, 9 + row * 9 + col);
        for (int i = 0; i < 9; ++i)
            add(30 + i, 8 + i * 18, 142, SlotRole::Hotbar, i);
        return L;
    }
    add(0, 154, 28, SlotRole::Result, 0);
    for (int gy = 0; gy < 2; ++gy)
        for (int gx = 0; gx < 2; ++gx)
            add(1 + gx + gy * 2, 98 + gx * 18, 18 + gy * 18, SlotRole::Craft2, gx + gy * 2);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            add(9 + row * 9 + col, 8 + col * 18, 84 + row * 18, SlotRole::Main, 9 + row * 9 + col);
    for (int i = 0; i < 9; ++i)
        add(36 + i, 8 + i * 18, 142, SlotRole::Hotbar, i);
    return L;
}

const SlotSpec* FindSlotSpec(const Pet& pt, int menuSlot) {
    const MenuLayout& L = LayoutOf(pt);
    for (const SlotSpec& s : L.slots)
        if (s.menuSlot == menuSlot) return &s;
    return nullptr;
}

bool IsCraftSlotRole(SlotRole r) { return r == SlotRole::Craft2 || r == SlotRole::Craft3; }

bool IsResultSlot(const Pet& pt, int menuSlot) {
    const SlotSpec* spec = FindSlotSpec(pt, menuSlot);
    return spec && (spec->role == SlotRole::Result || spec->role == SlotRole::OvenOut);
}

bool IsCraftSlot(const Pet& pt, int menuSlot) {
    const SlotSpec* spec = FindSlotSpec(pt, menuSlot);
    return spec && IsCraftSlotRole(spec->role);
}

std::vector<SlotSpec> const& SlotsOf(const Pet& pt) { return LayoutOf(pt).slots; }

}   

int InvMenuSlotPositions(const Pet& pt, InvMenuSlotPos* out, int cap) {
    const std::vector<SlotSpec>& slots = SlotsOf(pt);
    int written = 0;
    for (const SlotSpec& s : slots) {
        if (out && written < cap) {
            out[written].menuSlot = s.menuSlot;
            out[written].x = s.x;
            out[written].y = s.y;
        }
        ++written;
    }
    return written;
}

ItemStack* InvMenuStack(Pet& pt, int menuSlot) {
    const SlotSpec* spec = FindSlotSpec(pt, menuSlot);
    if (!spec) return nullptr;
    switch (spec->role) {
    case SlotRole::Chest:
        return chest::SlotPtr(pt.uiChestBand, pt.uiChestCol, pt.uiChestRow, spec->index);
    case SlotRole::Result:
        if (pt.uiKind == 1) return &pt.inv.result3;
        if (pt.uiKind == 2) {
            furnace::State* st = furnace::Find(pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow);
            return st ? &st->items[2] : nullptr;
        }
        return &pt.inv.result;
    case SlotRole::Craft2:
        return &pt.inv.craft[spec->index];
    case SlotRole::Craft3:
        return &pt.inv.craft3[spec->index];
    case SlotRole::OvenIn:
    case SlotRole::OvenFuel:
    case SlotRole::OvenOut: {
        furnace::State* st = furnace::Find(pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow);
        if (!st) return nullptr;
        int itemSlot = spec->role == SlotRole::OvenIn ? 0
                     : spec->role == SlotRole::OvenFuel ? 1 : 2;
        return &st->items[itemSlot];
    }
    case SlotRole::Main:
    case SlotRole::Hotbar:
        return (spec->index >= 0 && spec->index < 36) ? &pt.inv.slots[spec->index] : nullptr;
    }
    return nullptr;
}

int InvMenuSlotMaxStack(Pet& pt, int menuSlot, const ItemStack& stack) {
    (void)pt;
    (void)menuSlot;
    int itemLimit = stack.maxStack();
    if (itemLimit <= 0) itemLimit = 64;
    return std::min(64, itemLimit);
}

bool InvMenuMayPlace(Pet& pt, int menuSlot, const ItemStack& stack) {
    const SlotSpec* spec = FindSlotSpec(pt, menuSlot);
    if (!spec) return false;
    if (spec->role == SlotRole::Result || spec->role == SlotRole::OvenOut) return false;
    if (spec->role == SlotRole::Chest) return true;
    if (pt.uiKind == 2) {
        if (spec->role == SlotRole::OvenIn || spec->role == SlotRole::OvenFuel)
            return furnace::CanPlaceItem(spec->role == SlotRole::OvenIn ? 0 : 1, stack);
    }
    return true;
}




namespace {

int FirstEmptySlot(const PlayerInventory& inv) {
    for (int i = 0; i < 36; ++i)
        if (inv.slots[i].isEmpty()) return i;
    return -1;
}

bool CanMergeInto(const ItemStack& target, const ItemStack& incoming) {
    if (target.isEmpty()) return false;
    if (!SameItemSameComponents(target, incoming)) return false;
    if (!target.isStackable()) return false;
    return target.count < std::min(64, target.maxStack());
}

int FindMergeSlot(const Pet& pt, const ItemStack& incoming) {
    const int selected = std::clamp(pt.hotbarSel, 0, 8);
    if (CanMergeInto(pt.inv.slots[selected], incoming)) return selected;
    for (int i = 0; i < 36; ++i)
        if (CanMergeInto(pt.inv.slots[i], incoming)) return i;
    return -1;
}

void SafePlaceAmount(Pet& pt, int menuSlot, ItemStack& incoming, int amount) {
    ItemStack* dst = InvMenuStack(pt, menuSlot);
    if (!dst || incoming.isEmpty()) return;
    if (!InvMenuMayPlace(pt, menuSlot, incoming)) return;
    const int limit = InvMenuSlotMaxStack(pt, menuSlot, incoming);
    const int occupied = dst->isEmpty() ? 0 : dst->count;
    const int movable = std::min(std::min(amount, incoming.count), limit - occupied);
    if (movable <= 0) return;
    if (dst->isEmpty()) {
        *dst = SplitStack(incoming, movable);
    } else if (SameItemSameComponents(*dst, incoming)) {
        ShrinkStack(incoming, movable);
        GrowStack(*dst, movable);
    }
}

bool MoveAcrossRange(Pet& pt, ItemStack& stack, int from, int to, bool reverse) {
    bool touched = false;
    auto step = [&](int& idx) { idx += reverse ? -1 : 1; };
    auto inside = [&](int idx) { return reverse ? idx >= from : idx < to; };

    if (stack.isStackable()) {
        for (int idx = reverse ? to - 1 : from; inside(idx); step(idx)) {
            ItemStack* dst = InvMenuStack(pt, idx);
            if (!dst || dst->isEmpty() || !InvMenuMayPlace(pt, idx, stack)) continue;
            if (!SameItemSameComponents(stack, *dst)) continue;
            const int limit = InvMenuSlotMaxStack(pt, idx, *dst);
            const int merged = dst->count + stack.count;
            if (merged <= limit) {
                dst->count = merged;
                stack.clear();
                touched = true;
                break;
            }
            if (dst->count < limit) {
                const int move = limit - dst->count;
                ShrinkStack(stack, move);
                dst->count = limit;
                touched = true;
            }
        }
    }
    if (!stack.isEmpty()) {
        for (int idx = reverse ? to - 1 : from; inside(idx); step(idx)) {
            ItemStack* dst = InvMenuStack(pt, idx);
            if (!dst || !dst->isEmpty() || !InvMenuMayPlace(pt, idx, stack)) continue;
            const int limit = InvMenuSlotMaxStack(pt, idx, stack);
            *dst = SplitStack(stack, std::min(stack.count, limit));
            touched = true;
            break;
        }
    }
    return touched;
}

ItemStack QuickTransfer(Pet& pt, int slotIndex) {
    ItemStack* src = InvMenuStack(pt, slotIndex);
    if (!src || src->isEmpty()) return ItemStack{};
    const ItemStack snapshot = *src;
    bool moved = false;

    if (pt.uiKind == 1) {
        if (slotIndex == 0) {
            moved = MoveAcrossRange(pt, *src, 10, 46, true);
        } else if (slotIndex >= 10 && slotIndex < 46) {
            if (MoveAcrossRange(pt, *src, 1, 10, false)) moved = true;
            else if (slotIndex < 37) moved = MoveAcrossRange(pt, *src, 37, 46, false);
            else moved = MoveAcrossRange(pt, *src, 10, 37, false);
        } else if (slotIndex >= 1 && slotIndex < 10) {
            moved = MoveAcrossRange(pt, *src, 10, 46, false);
        } else {
            return ItemStack{};
        }
    } else if (pt.uiKind == 2) {
        if (slotIndex == 2) {
            moved = MoveAcrossRange(pt, *src, 3, 39, true);
        } else if (slotIndex != 0 && slotIndex != 1) {
            if (recipe::FindSmelting(*src)) moved = MoveAcrossRange(pt, *src, 0, 1, false);
            else if (furnace::IsFuelItem(*src)) moved = MoveAcrossRange(pt, *src, 1, 2, false);
            else if (slotIndex >= 3 && slotIndex < 30) moved = MoveAcrossRange(pt, *src, 30, 39, false);
            else if (slotIndex >= 30 && slotIndex < 39) moved = MoveAcrossRange(pt, *src, 3, 30, false);
            else return ItemStack{};
        } else {
            moved = MoveAcrossRange(pt, *src, 3, 39, false);
        }
    } else if (pt.uiKind == 3) {
        
        const int nc = std::clamp(chest::SlotCountAt(pt.uiChestBand, pt.uiChestCol, pt.uiChestRow), 9, 54);
        if (slotIndex >= 0 && slotIndex < nc) moved = MoveAcrossRange(pt, *src, nc, nc + 36, true);
        else if (slotIndex >= nc && slotIndex < nc + 36) moved = MoveAcrossRange(pt, *src, 0, nc, false);
        else return ItemStack{};
    } else {
        if (slotIndex == 0) {
            moved = MoveAcrossRange(pt, *src, 9, 45, true);
        } else if (slotIndex >= 1 && slotIndex < 5) {
            moved = MoveAcrossRange(pt, *src, 9, 45, false);
        } else if (slotIndex >= 9 && slotIndex < 36) {
            moved = MoveAcrossRange(pt, *src, 36, 45, false);
        } else if (slotIndex >= 36 && slotIndex < 45) {
            moved = MoveAcrossRange(pt, *src, 9, 36, false);
        } else {
            return ItemStack{};
        }
    }

    if (!moved) return ItemStack{};
    if (src->isEmpty()) src->clear();
    if (src->count == snapshot.count) return ItemStack{};

    if (IsResultSlot(pt, slotIndex) && pt.uiKind != 2) {
        if (!src->isEmpty()) {
            ItemStack remainder = *src;
            src->clear();
            DropStackFromPet(pt, remainder.item, remainder.count, false, true);
        }
        InvConsumeCraftForResult(pt);
    }
    return snapshot;
}

}   




bool InvAddItem(Pet& pt, ItemStack& stack) {
    if (stack.isEmpty()) return false;
    PlayerInventory& inv = pt.inv;
    if (stack.isDamaged()) {
        int slot = FirstEmptySlot(inv);
        if (slot < 0) return false;
        inv.slots[slot] = stack;
        stack.clear();
        return true;
    }
    int lastCount = -1;
    do {
        lastCount = stack.count;
        int slot = FindMergeSlot(pt, stack);
        if (slot < 0) slot = FirstEmptySlot(inv);
        if (slot < 0) break;
        ItemStack& dst = inv.slots[slot];
        if (dst.isEmpty()) {
            dst = stack;
            dst.count = 0;
        }
        int room = std::min(64, dst.maxStack()) - dst.count;
        int add = std::min(stack.count, room);
        if (add <= 0) break;
        stack.count -= add;
        dst.count += add;
        if (stack.count <= 0) stack.clear();
    } while (!stack.isEmpty() && stack.count < lastCount);
    return lastCount >= 0 && stack.count < lastCount;
}

void InvPlaceBackOrDrop(Pet& pt, ItemStack& stack) {
    while (!stack.isEmpty()) {
        int slot = FindMergeSlot(pt, stack);
        if (slot < 0) slot = FirstEmptySlot(pt.inv);
        if (slot < 0) {
            DropStackFromPet(pt, stack.item, stack.count, false, true);
            stack.clear();
            return;
        }
        ItemStack& dst = pt.inv.slots[slot];
        int space = std::min(64, stack.maxStack()) - (dst.isEmpty() ? 0 : dst.count);
        if (space <= 0) space = stack.count;
        ItemStack part = SplitStack(stack, space);
        if (!InvAddItem(pt, part) && !part.isEmpty())
            DropStackFromPet(pt, part.item, part.count, false, true);
    }
}

int InvCountItem(const Pet& pt, int item) {
    if (item < 0) return 0;
    int total = 0;
    for (int i = 0; i < 36; ++i)
        if (!pt.inv.slots[i].isEmpty() && pt.inv.slots[i].item == item) total += pt.inv.slots[i].count;
    return total;
}

int InvFindItemSlot(const Pet& pt, int item, bool hotbarOnly, int sel) {
    if (item < 0) return -1;
    if (hotbarOnly) {
        int start = (sel >= 0 && sel < 9) ? sel : std::clamp(pt.hotbarSel, 0, 8);
        if (!pt.inv.slots[start].isEmpty() && pt.inv.slots[start].item == item) return start;
        for (int i = 0; i < 9; ++i)
            if (!pt.inv.slots[i].isEmpty() && pt.inv.slots[i].item == item) return i;
        return -1;
    }
    for (int i = 0; i < 36; ++i)
        if (!pt.inv.slots[i].isEmpty() && pt.inv.slots[i].item == item) return i;
    return -1;
}




void InvUpdateCraftResult(Pet& pt) {
    if (pt.uiKind == 2 || pt.uiKind == 3) return;
    if (pt.uiKind == 1) {
        const recipe::Recipe* rec = recipe::FindCrafting(pt.inv.craft3, 3, 3);
        pt.inv.result3 = rec ? MakeItemStack(rec->resultItem, rec->resultCount) : ItemStack{};
        return;
    }
    const recipe::Recipe* rec = recipe::FindCrafting(pt.inv.craft, 2, 2);
    pt.inv.result = rec ? MakeItemStack(rec->resultItem, rec->resultCount) : ItemStack{};
}

void InvConsumeCraftForResult(Pet& pt) {
    if (pt.uiKind == 2 || pt.uiKind == 3) return;
    ItemStack* grid = (pt.uiKind == 1) ? pt.inv.craft3 : pt.inv.craft;
    const int n = (pt.uiKind == 1) ? 9 : 4;
    for (int i = 0; i < n; ++i) {
        if (grid[i].isEmpty()) continue;
        grid[i].count -= 1;
        if (grid[i].count <= 0) grid[i].clear();
    }
    InvUpdateCraftResult(pt);
}

void InvReleaseMenu(Pet& pt) {
    auto flushCarried = [&]() {
        if (pt.inv.carried.isEmpty()) return;
        ItemStack c = pt.inv.carried;
        pt.inv.carried.clear();
        InvPlaceBackOrDrop(pt, c);
    };
    if (pt.uiKind == 2 || pt.uiKind == 3) {
        flushCarried();
        return;
    }
    ItemStack* grid = (pt.uiKind == 1) ? pt.inv.craft3 : pt.inv.craft;
    const int n = (pt.uiKind == 1) ? 9 : 4;
    if (pt.uiKind == 1) pt.inv.result3.clear();
    else pt.inv.result.clear();
    flushCarried();
    for (int i = 0; i < n; ++i) {
        if (grid[i].isEmpty()) continue;
        ItemStack c = grid[i];
        grid[i].clear();
        InvPlaceBackOrDrop(pt, c);
    }
}




void InvSetMenuStack(Pet& pt, int slotIndex, const ItemStack& stack) {
    if (pt.uiKind == 2 && slotIndex >= 0 && slotIndex <= 2) {
        furnace::SetSlot(furnace::Ref{ pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow },
                         slotIndex, stack);
        return;
    }
    ItemStack* dst = InvMenuStack(pt, slotIndex);
    if (!dst) return;
    if (stack.isEmpty()) {
        dst->clear();
    } else {
        ItemStack v = stack;
        int limit = InvMenuSlotMaxStack(pt, slotIndex, v);
        if (v.count > limit) v.count = limit;
        *dst = v;
    }
    if (IsCraftSlot(pt, slotIndex)) InvUpdateCraftResult(pt);
}

namespace {

void DropCarriedFromCursor(Pet& pt, bool wholeStack) {
    ItemStack& held = pt.inv.carried;
    if (held.isEmpty()) return;
    if (wholeStack) {
        DropStackFromPet(pt, held.item, held.count, true, true);
        held.clear();
        return;
    }
    ItemStack one = SplitStack(held, 1);
    DropStackFromPet(pt, one.item, one.count, true, true);
}

void ClickPickup(Pet& pt, int slotIndex, bool primary) {
    if (slotIndex < 0) return;
    ItemStack* slot = InvMenuStack(pt, slotIndex);
    if (!slot) return;
    ItemStack& held = pt.inv.carried;
    const bool resultSlot = IsResultSlot(pt, slotIndex);

    if (slot->isEmpty()) {
        if (!held.isEmpty()) {
            const int want = primary ? held.count : 1;
            SafePlaceAmount(pt, slotIndex, held, want);
        }
        return;
    }
    if (held.isEmpty()) {
        const int take = primary ? slot->count : (slot->count + 1) / 2;
        ItemStack grabbed = SplitStack(*slot, take);
        if (!grabbed.isEmpty()) {
            held = grabbed;
            if (resultSlot) InvConsumeCraftForResult(pt);
        }
        return;
    }
    if (!resultSlot && InvMenuMayPlace(pt, slotIndex, held)) {
        if (SameItemSameComponents(*slot, held)) {
            const int want = primary ? held.count : 1;
            SafePlaceAmount(pt, slotIndex, held, want);
        } else if (held.count <= InvMenuSlotMaxStack(pt, slotIndex, held)) {
            std::swap(*slot, held);
        }
        return;
    }
    if (SameItemSameComponents(*slot, held)) {
        const int freeSpace = held.maxStack() - held.count;
        if (freeSpace > 0) {
            const int move = std::min(slot->count, freeSpace);
            ItemStack piece = SplitStack(*slot, move);
            if (!piece.isEmpty()) {
                GrowStack(held, piece.count);
                InvConsumeCraftForResult(pt);
            }
        }
    }
}

void ClickQuickMove(Pet& pt, int slotIndex) {
    if (slotIndex < 0) return;
    if (!InvMenuStack(pt, slotIndex)) return;
    ItemStack moving = QuickTransfer(pt, slotIndex);
    while (!moving.isEmpty()) {
        ItemStack* cur = InvMenuStack(pt, slotIndex);
        if (!cur || !SameItemStack(*cur, moving)) break;
        moving = QuickTransfer(pt, slotIndex);
    }
}

void ClickSwap(Pet& pt, int slotIndex, int hotkey) {
    ItemStack& hot = pt.inv.slots[hotkey];
    ItemStack* target = InvMenuStack(pt, slotIndex);
    if (!target) return;
    if (hot.isEmpty() && target->isEmpty()) return;
    if (hot.isEmpty()) {
        hot = *target;
        target->clear();
        if (IsResultSlot(pt, slotIndex)) InvConsumeCraftForResult(pt);
        return;
    }
    if (target->isEmpty()) {
        if (!InvMenuMayPlace(pt, slotIndex, hot)) return;
        const int limit = InvMenuSlotMaxStack(pt, slotIndex, hot);
        if (hot.count > limit) *target = SplitStack(hot, limit);
        else {
            *target = hot;
            hot.clear();
        }
        return;
    }
    if (IsResultSlot(pt, slotIndex) || !InvMenuMayPlace(pt, slotIndex, hot)) return;
    const int limit = InvMenuSlotMaxStack(pt, slotIndex, hot);
    if (hot.count <= limit) {
        std::swap(*target, hot);
        return;
    }
    ItemStack evicted = *target;
    *target = SplitStack(hot, limit);
    if (!InvAddItem(pt, evicted) && !evicted.isEmpty())
        DropStackFromPet(pt, evicted.item, evicted.count, true, true);
}

void ClickClone(Pet& pt, int slotIndex) {
    if (!pt.inv.carried.isEmpty() || slotIndex < 0) return;
    ItemStack* slot = InvMenuStack(pt, slotIndex);
    if (!slot || slot->isEmpty()) return;
    ItemStack copy = *slot;
    copy.count = std::max(1, copy.maxStack());
    pt.inv.carried = copy;
}

void ClickThrow(Pet& pt, int slotIndex, bool wholeStack) {
    if (!pt.inv.carried.isEmpty() || slotIndex < 0) return;
    ItemStack* slot = InvMenuStack(pt, slotIndex);
    if (!slot || slot->isEmpty()) return;
    ItemStack piece = SplitStack(*slot, wholeStack ? slot->count : 1);
    if (piece.isEmpty()) return;
    DropStackFromPet(pt, piece.item, piece.count, true, true);
    if (IsResultSlot(pt, slotIndex)) InvConsumeCraftForResult(pt);
}

void SyncOvenInput(Pet& pt, const ItemStack& before) {
    ItemStack current;
    if (furnace::State* st = furnace::Find(pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow))
        current = st->items[0];
    const bool had = !before.isEmpty();
    const bool has = !current.isEmpty();
    const bool same = (had == has) && (!had || SameItemSameComponents(before, current));
    if (!same)
        furnace::NotifyInputChanged(furnace::Ref{ pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow }, before);
}

}   

void InvMenuClick(Pet& pt, int slotIndex, int button, ContainerInput input) {
    const bool ovenMenu = (pt.uiKind == 2);
    ItemStack ovenInputBefore;
    if (ovenMenu) {
        if (furnace::State* st = furnace::Find(pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow))
            ovenInputBefore = st->items[0];
    }

    switch (input) {
    case ContainerInput::Pickup:
    case ContainerInput::QuickMove:
        if (button != 0 && button != 1) break;
        if (slotIndex == -999) {
            DropCarriedFromCursor(pt, button == 0);
        } else if (input == ContainerInput::QuickMove) {
            ClickQuickMove(pt, slotIndex);
        } else {
            ClickPickup(pt, slotIndex, button == 0);
        }
        break;
    case ContainerInput::Swap:
        if (button >= 0 && button < 9) ClickSwap(pt, slotIndex, button);
        break;
    case ContainerInput::Clone:
        if (pt.gameMode == GameMode::Creative) ClickClone(pt, slotIndex);
        break;
    case ContainerInput::Throw:
        ClickThrow(pt, slotIndex, button != 0);
        break;
    default:
        break;
    }

    if (IsCraftSlot(pt, slotIndex)) InvUpdateCraftResult(pt);
    if (ovenMenu) SyncOvenInput(pt, ovenInputBefore);
}

void InvQuickMove(Pet& pt, int slotIndex) {
    InvMenuClick(pt, slotIndex, 0, ContainerInput::QuickMove);
}
