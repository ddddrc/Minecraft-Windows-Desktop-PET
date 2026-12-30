






#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cwchar>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include "skill.h"
#include "skills_common.h"
#include "survival.h"
#include "menu.h"
#include "chest.h"
#include "furnace.h"
#include "recipe.h"

namespace {

std::wstring TrimArg(const std::wstring& in) {
    size_t a = 0, b = in.size();
    auto isTrim = [](wchar_t c) {
        return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' ||
               c == L'"' || c == L'\'' || c == L'「' || c == L'」' || c == L'『' || c == L'』';
    };
    while (a < b && isTrim(in[a])) ++a;
    while (b > a && isTrim(in[b - 1])) --b;
    return in.substr(a, b - a);
}

bool AllDigits(const std::wstring& s) {
    if (s.empty()) return false;
    for (wchar_t c : s) if (c < L'0' || c > L'9') return false;
    return true;
}


bool SplitNameCount(const wchar_t* arg, std::wstring& name, int& count) {
    std::wstring s = TrimArg(arg ? arg : L"");
    count = 1;
    if (s.empty()) return false;
    
    size_t p = s.find_last_of(L" ,，\t");
    if (p != std::wstring::npos) {
        std::wstring tail = TrimArg(s.substr(p + 1));
        if (AllDigits(tail)) {
            count = _wtoi(tail.c_str());
            s = TrimArg(s.substr(0, p));
            if (count <= 0 || s.empty()) return false;
            name = s;
            return true;
        }
    }
    
    size_t i = 0;
    while (i < s.size() && (s[i] == L' ' || s[i] == L'\t')) ++i;
    size_t d0 = i;
    while (i < s.size() && s[i] >= L'0' && s[i] <= L'9') ++i;
    if (i > d0 && i < s.size() && (s[i] == L' ' || s[i] == L'\t')) {
        std::wstring head = s.substr(d0, i - d0);
        std::wstring rest = TrimArg(s.substr(i));
        if (!rest.empty() && AllDigits(head)) {
            count = _wtoi(head.c_str());
            if (count <= 0) return false;
            name = rest;
            return true;
        }
    }
    name = s;
    return true;
}


int CountBagItem(const Pet& pt, int itemId) {
    int n = 0;
    for (int k = 0; k < 36; ++k) {
        const ItemStack& s = pt.inv.slots[k];
        if (!s.isEmpty() && s.item == itemId) n += s.count;
    }
    return n;
}

float PetColWorld(const Pet& pt) {
    const float bs = PetBS();
    if (bs < 0.01f) return 0.0f;
    return (pt.p.x - g_worldOx) / bs;
}

struct BlockCell {
    int col = 0, row = 0, deep = 0;
    bool valid = false;
};

struct BadUseCell { int band = 0, col = 0, row = 0; unsigned long long until = 0; };
std::vector<BadUseCell> g_badUseCells;

bool IsBadUseCell(int band, int col, int row) {
    const unsigned long long now = GetTickCount64();
    for (auto it = g_badUseCells.begin(); it != g_badUseCells.end();) {
        if (it->until <= now) it = g_badUseCells.erase(it);
        else {
            if (it->band == band && it->col == col && it->row == row) return true;
            ++it;
        }
    }
    return false;
}
void MarkBadUseCell(int band, int col, int row, unsigned long long ms) {
    const unsigned long long until = GetTickCount64() + ms;
    for (BadUseCell& b : g_badUseCells) {
        if (b.band == band && b.col == col && b.row == row) { b.until = until; return; }
    }
    if (g_badUseCells.size() > 16) g_badUseCells.erase(g_badUseCells.begin());
    g_badUseCells.push_back(BadUseCell{ band, col, row, until });
}


BlockCell FindNearestBlockCell(int blockId, float pcol) {
    BlockCell out;
    const float bs = PetBS();
    if (bs < 0.01f) return out;
    float best = 1e30f;
    for (int d = 0; d < 2; ++d) {
        const auto& w = d ? g_worldBg : g_world;
        for (const auto& kv : w) {
            if (kv.second != blockId) continue;
            const int c = (int)(kv.first >> 32);
            const int r = (int)(unsigned)(kv.first & 0xffffffffULL);
            if (IsBadUseCell(d, c, r)) continue;
            const float dist = std::fabs((c + 0.5f) - pcol) + std::fabs((float)r - 0.5f) * 0.2f + (d ? 0.1f : 0.0f);
            if (dist < best) {
                best = dist;
                out = BlockCell{ c, r, d, true };
            }
        }
    }
    return out;
}


void AimBlockCenter(int col, int row, int deep) {
    g_p.AimAt(BlockX0(col) + PetBS() * 0.5f,
              BlockTopY(row) + PetBS() * 0.5f,
              g_p.z - (deep ? 1.5f : 0.5f));
}





class CraftGoal : public Goal {
public:
    CraftGoal(std::wstring name, int count, bool internal)
        : name_(std::move(name)), count_(std::max(1, count)), internal_(internal) {}
    const char* name() const override { return "craft"; }
    void start() override {
        owner_ = g_cur;
        active_ = false; uiOpen_ = false;
        st_ = St::Walk; t_ = 0; stepT_ = 0; stepIdx_ = 0; totalOut_ = 0;
        steps_.clear();
        if (!owner_ || !owner_->alive || owner_->surv.dead) return;
        int itemId = g_caps.resolveItem ? g_caps.resolveItem(name_.c_str()) : -1;
        if (itemId < 0) {
            Glog("[ai][craft] unknown item name\n");
            BrainSay(L"没听过这个物品…");
            return;
        }
        itemId_ = itemId;
        want_ = count_;
        if (owner_->gameMode == GameMode::Creative) {
            
            creative_ = true;
            active_ = true;
            t_ = 0; nextSwing_ = 0;
            g_p.Swing();
            st_ = St::CreativeWork;
            Glog("[ai][craft] pet%d begin item=%d x%d (creative)\n", owner_->id, itemId_, want_);
            return;
        }
        
        if (menu::CanCraftAt(*owner_, 0, itemId_, want_)) {
            table_ = false;
            active_ = true;
            t_ = 0;
            g_p.Swing();
            st_ = St::Opening;
            Glog("[ai][craft] pet%d begin item=%d x%d (hand 2x2)\n", owner_->id, itemId_, want_);
            return;
        }
        if (!menu::CanCraftAt(*owner_, 1, itemId_, want_)) {
            BrainSay(L"材料不够，合成不了…");
            Glog("[ai][craft] pet%d cannot craft item=%d x%d (missing materials)\n", owner_->id, itemId_, want_);
            return;
        }
        BlockCell tb = FindNearestBlockCell(123, PetColWorld(*owner_));
        if (!tb.valid) {
            BrainSay(L"附近没有工作台…");
            Glog("[ai][craft] pet%d need 3x3 table but none in world\n", owner_->id);
            return;
        }
        table_ = true;
        col_ = tb.col; row_ = tb.row; deep_ = tb.deep;
        active_ = true;
        t_ = 0;
        nav_.BeginOperate(col_, row_, deep_);
        st_ = St::Walk;
        Glog("[ai][craft] pet%d begin item=%d x%d (3x3 walk to table cell=(%d,%d,band=%d))\n",
             owner_->id, itemId_, want_, col_, row_, deep_);
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        switch (st_) {
        case St::CreativeWork: {
            if (t_ >= nextSwing_) {
                g_p.Swing();
                nextSwing_ = t_ + 0.42f;
            }
            if (t_ < 2.0f) break;
            int crafted = 0, crafts = 0;
            if (!g_caps.aiCraft || !g_caps.aiCraft(itemId_, want_, &crafted, &crafts) || crafted <= 0) {
                return Fail(L"材料不够，合成不了…");
            }
            Glog("[ai][craft] pet%d done item=%d x%d (creative silent)\n", owner_->id, itemId_, crafted);
            if (!internal_) {
                wchar_t msg[64];
                swprintf_s(msg, L"合成好了 %d 个", crafted);
                BrainSay(msg);
            }
            active_ = false;
            creative_ = false;
            return false; }
        case St::Walk: {
            if (nav_.Tick(dt)) break;
            if (nav_.Failed()) {
                MarkBadUseCell(deep_, col_, row_, 12000);
                BrainSay(L"工作台那边过不去…");
                Glog("[ai][craft] pet%d no path to table (%d,%d,%d)\n", owner_->id, col_, row_, deep_);
                active_ = false;
                return false;
            }
            st_ = St::Aim;
            t_ = 0;
            break; }
        case St::Aim: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.AimReady() || t_ > 2.5f) {
                g_p.Swing();
                t_ = 0;
                st_ = St::Opening;
            }
            break; }
        case St::Opening: {
            if (table_) AimBlockCenter(col_, row_, deep_);
            if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.4f) {
                bool opened = false;
                if (table_) {
                    if (g_caps.blockAt(col_, row_, deep_) == 123)
                        opened = menu::OpenCraftingTable(*owner_);
                } else {
                    menu::OpenInventory(*owner_);
                    opened = owner_->invOpen;
                }
                if (!opened) {
                    BrainSay(L"工作台打不开…");
                    active_ = false;
                    return false;
                }
                owner_->aiUiOpen = true;
                uiOpen_ = true;
                if (!menu::BuildUiCraftPlan(*owner_, itemId_, want_, steps_, &totalOut_) || steps_.empty()) {
                    return Fail(L"材料不够，合成不了…");
                }
                stepIdx_ = 0;
                stepT_ = 0;
                st_ = St::Steps;
                Glog("[ai][craft] pet%d UI open, plan steps=%d output=%d\n",
                     owner_->id, (int)steps_.size(), totalOut_);
            }
            break; }
        case St::Steps: {
            if (!owner_->invOpen || owner_->uiKind != (table_ ? 1 : 0)) {
                return Fail(L"合成界面被关掉了…");
            }
            if (table_) AimBlockCenter(col_, row_, deep_);
            const menu::UiCraftStep& step = steps_[stepIdx_];
            const float need = step.takeResult ? 0.60f : 0.40f;
            stepT_ += dt;
            if (stepT_ < need) break;
            stepT_ = 0;
            int produced = 0;
            if (!menu::ApplyUiCraftStep(*owner_, step, &produced)) {
                return Fail(L"合成失败：材料或工作台不够…");
            }
            g_p.Swing();
            Glog("[ai][craft] pet%d step=%d/%d %s slot=%d item=%d%s\n",
                 owner_->id, stepIdx_ + 1, (int)steps_.size(),
                 step.takeResult ? "take_result" : "place", step.menuSlot,
                 step.takeResult ? produced : step.itemId,
                 step.takeResult ? "" : " +1");
            ++stepIdx_;
            if (stepIdx_ >= (int)steps_.size()) {
                st_ = St::Close;
                t_ = 0;
            }
            break; }
        case St::Close: {
            if (table_) AimBlockCenter(col_, row_, deep_);
            if (t_ < 0.40f) break;
            if (uiOpen_) {
                menu::Close(*owner_);
                uiOpen_ = false;
            }
            if (totalOut_ > 0) {
                Glog("[ai][craft] pet%d done item=%d x%d %s\n", owner_->id, itemId_, totalOut_,
                     table_ ? "(3x3 table)" : "(2x2 hand)");
                if (!internal_) {
                    wchar_t msg[64];
                    swprintf_s(msg, L"合成好了 %d 个", totalOut_);
                    BrainSay(msg);
                }
            }
            active_ = false;
            return false; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) nav_.Input(in);
    }
    void stop() override {
        if (uiOpen_ && owner_ && owner_->invOpen) menu::Close(*owner_);
        uiOpen_ = false;
        active_ = false;
    }
private:
    bool Fail(const wchar_t* say) {
        if (uiOpen_ && owner_ && owner_->invOpen) menu::Close(*owner_);
        uiOpen_ = false;
        active_ = false;
        if (say && say[0]) BrainSay(say);
        Glog("[ai][craft] pet%d abort item=%d\n", owner_ ? owner_->id : 0, itemId_);
        return false;
    }
    enum class St { CreativeWork, Walk, Aim, Opening, Steps, Close };
    std::wstring name_;
    int count_;
    bool internal_ = false;
    bool creative_ = false;
    float nextSwing_ = 0.0f;
    Pet* owner_ = nullptr;
    int itemId_ = -1, want_ = 0, totalOut_ = 0;
    bool table_ = false, active_ = false, uiOpen_ = false;
    int col_ = 0, row_ = 0, deep_ = 0;
    St st_ = St::Walk;
    float t_ = 0.0f, stepT_ = 0.0f;
    int stepIdx_ = 0;
    std::vector<menu::UiCraftStep> steps_;
    NavPath nav_;
};


class ChestTakeGoal : public Goal {
public:
    ChestTakeGoal(int itemId, int count) : item_(itemId), count_(std::max(1, count)) {}
    const char* name() const override { return "chest_take"; }
    void start() override {
        owner_ = g_cur;
        active_ = false; uiOpen_ = false;
        st_ = St::Walk; t_ = 0; stepT_ = 0; need_ = 0; taken_ = 0;
        if (!owner_ || !owner_->alive || owner_->surv.dead || item_ < 0) return;
        if (!PickChest()) {
            Glog("[ai][chest] pet%d no chest with item=%d\n", owner_->id, item_);
            return;
        }
        active_ = true;
        t_ = 0;
        nav_.BeginOperate(col_, row_, deep_);
        st_ = St::Walk;
        Glog("[ai][chest] pet%d go chest=(%d,%d,band=%d) item=%d x%d\n",
             owner_->id, col_, row_, deep_, item_, count_);
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        switch (st_) {
        case St::Walk: {
            if (nav_.Tick(dt)) break;
            if (nav_.Failed()) {
                MarkBadUseCell(deep_, col_, row_, 12000);
                BrainSay(L"箱子那边过不去…");
                Glog("[ai][chest] pet%d no path to chest (%d,%d,%d)\n", owner_->id, col_, row_, deep_);
                active_ = false;
                return false;
            }
            st_ = St::Aim;
            t_ = 0;
            break; }
        case St::Aim: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.AimReady() || t_ > 2.5f) {
                g_p.Swing();
                t_ = 0;
                st_ = St::Opening;
            }
            break; }
        case St::Opening: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.4f) {
                if (!chest::IsChestBlockAt(deep_, col_, row_)) {
                    return Fail(nullptr);
                }
                if (!menu::OpenChest(*owner_, deep_, col_, row_)) {
                    return Fail(nullptr);
                }
                owner_->aiUiOpen = true;
                uiOpen_ = true;
                const int n = std::min(54, chest::SlotCountAt(deep_, col_, row_));
                need_ = std::min(count_, ChestItemCount(n));
                if (need_ <= 0) return Fail(nullptr);
                stepT_ = 0;
                st_ = St::Take;
                Glog("[ai][chest] pet%d chest UI open slots=%d need=%d\n", owner_->id, n, need_);
            }
            break; }
        case St::Take: {
            if (!owner_->invOpen || owner_->uiKind != 3 ||
                owner_->uiChestBand != deep_ || owner_->uiChestCol != col_ || owner_->uiChestRow != row_) {
                return Fail(nullptr);
            }
            AimBlockCenter(col_, row_, deep_);
            stepT_ += dt;
            if (stepT_ < 0.42f) break;
            stepT_ = 0;
            const int n = std::min(54, chest::SlotCountAt(deep_, col_, row_));
            if (need_ <= 0) { st_ = St::Close; t_ = 0; break; }
            int slot = -1;
            for (int i = 0; i < n; ++i) {
                ItemStack* s = chest::SlotPtr(deep_, col_, row_, i);
                if (s && !s->isEmpty() && s->item == item_) { slot = i; break; }
            }
            if (slot < 0) { st_ = St::Close; t_ = 0; break; }
            const int moved = menu::TakeMenuSlotToInventory(*owner_, slot, need_);
            if (moved <= 0) { st_ = St::Close; t_ = 0; break; }
            g_p.Swing();
            need_ -= moved;
            taken_ += moved;
            Glog("[ai][chest] pet%d take slot=%d item=%d x%d (order)\n", owner_->id, slot, item_, moved);
            break; }
        case St::Close: {
            AimBlockCenter(col_, row_, deep_);
            if (stepT_ < 0.30f) { stepT_ += dt; break; }
            menu::Close(*owner_);
            uiOpen_ = false;
            active_ = false;
            Glog("[ai][chest] pet%d done item=%d taken=%d\n", owner_->id, item_, taken_);
            return false; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) nav_.Input(in);
    }
    void stop() override {
        if (uiOpen_ && owner_ && owner_->invOpen && owner_->uiKind == 3) menu::Close(*owner_);
        uiOpen_ = false;
        active_ = false;
    }
private:
    bool Fail(const wchar_t* say) {
        if (uiOpen_ && owner_ && owner_->invOpen) menu::Close(*owner_);
        uiOpen_ = false;
        active_ = false;
        if (say && say[0]) BrainSay(say);
        return false;
    }
    int ChestItemCount(int n) const {
        int c = 0;
        for (int i = 0; i < n; ++i) {
            ItemStack* s = chest::SlotPtr(deep_, col_, row_, i);
            if (s && !s->isEmpty() && s->item == item_) c += s->count;
        }
        return c;
    }
    bool PickChest() {
        const float bs = PetBS();
        if (bs < 0.01f) return false;
        const float pc = PetColWorld(*owner_);
        bool found = false;
        float best = 1e30f;
        for (int d = 0; d < 2; ++d) {
            const auto& w = d ? g_worldBg : g_world;
            for (const auto& kv : w) {
                if (kv.second != chest::kChestBlock) continue;
                const int c = (int)(kv.first >> 32);
                const int r = (int)(unsigned)(kv.first & 0xffffffffULL);
                if (IsBadUseCell(d, c, r)) continue;
                int have = 0;
                const int n = std::min(54, chest::SlotCountAt(d, c, r));
                for (int i = 0; i < n; ++i) {
                    ItemStack* s = chest::SlotPtr(d, c, r, i);
                    if (s && !s->isEmpty() && s->item == item_) have += s->count;
                }
                if (have <= 0) continue;
                const float dist = std::fabs((c + 0.5f) - pc) + std::fabs((float)r - 0.5f) * 0.2f + (d ? 0.1f : 0.0f);
                if (dist < best) { best = dist; found = true; col_ = c; row_ = r; deep_ = d; }
            }
        }
        return found;
    }
    enum class St { Walk, Aim, Opening, Take, Close };
    Pet* owner_ = nullptr;
    int item_ = -1, count_ = 1, need_ = 0, taken_ = 0;
    int col_ = 0, row_ = 0, deep_ = 0;
    bool active_ = false, uiOpen_ = false;
    St st_ = St::Walk;
    float t_ = 0.0f, stepT_ = 0.0f;
    NavPath nav_;
};


class SmeltGoal : public Goal {
public:
    SmeltGoal(std::wstring name, int count) : name_(std::move(name)), count_(std::max(1, count)) {}
    const char* name() const override { return "smelt"; }
    void start() override {
        owner_ = g_cur;
        active_ = false; uiOpen_ = false; finishedOk_ = false;
        st_ = St::Walk; t_ = 0; stepT_ = 0; cookT_ = 0; totalT_ = 0;
        nextTend_ = 0; nextCheck_ = 0; depStage_ = 0; fuelGuard_ = 0;
        want_ = 0; putIn_ = 0; takeDone_ = false; timeoutSec_ = 300.0f;
        if (!owner_ || !owner_->alive || owner_->surv.dead) return;
        int itemId = g_caps.resolveItem ? g_caps.resolveItem(name_.c_str()) : -1;
        if (itemId < 0) {
            Glog("[ai][smelt] unknown item name\n");
            BrainSay(L"没听过这个物品…");
            return;
        }
        itemId_ = itemId;
        const recipe::Recipe* srec = recipe::FindSmelting(MakeItemStack(itemId_, 1));
        if (!srec || !furnace::CanSmelt(MakeItemStack(itemId_, 1))) {
            Glog("[ai][smelt] pet%d item=%d cannot smelt\n", owner_->id, itemId_);
            BrainSay(L"这个物品不能烧炼…");
            return;
        }
        resultId_ = srec->resultItem;
        if (CountBagItem(*owner_, itemId_) <= 0) {
            Glog("[ai][smelt] pet%d missing input item=%d\n", owner_->id, itemId_);
            BrainSay(L"背包里没有要烧的物品…");
            return;
        }
        BlockCell f = FindNearestBlockCell(124, PetColWorld(*owner_));
        if (!f.valid) {
            BrainSay(L"附近没有熔炉…");
            Glog("[ai][smelt] pet%d no furnace\n", owner_->id);
            return;
        }
        col_ = f.col; row_ = f.row; deep_ = f.deep;
        if (furnace::State* fs = furnace::Find(deep_, col_, row_)) {
            if (!fs->items[0].isEmpty() && fs->items[0].item != itemId_) {
                BrainSay(L"熔炉里还有别的东西…");
                Glog("[ai][smelt] pet%d furnace input occupied by item=%d\n", owner_->id, fs->items[0].item);
                return;
            }
        }
        active_ = true;
        t_ = 0;
        nav_.BeginOperate(col_, row_, deep_);
        st_ = St::Walk;
        Glog("[ai][smelt] pet%d begin input=%d x%d furnace=(%d,%d,band=%d) walk=1\n",
             owner_->id, itemId_, count_, col_, row_, deep_);
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        switch (st_) {
        case St::Walk: {
            if (nav_.Tick(dt)) break;
            if (nav_.Failed()) {
                MarkBadUseCell(deep_, col_, row_, 12000);
                BrainSay(L"熔炉那边过不去…");
                Glog("[ai][smelt] pet%d no path to furnace (%d,%d,%d)\n", owner_->id, col_, row_, deep_);
                active_ = false;
                return false;
            }
            st_ = St::Aim;
            t_ = 0;
            break; }
        case St::Aim: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.AimReady() || t_ > 2.5f) {
                g_p.Swing();
                t_ = 0;
                st_ = St::Opening;
            }
            break; }
        case St::Opening: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.4f) {
                if (g_caps.blockAt(col_, row_, deep_) != 124) return Fail(L"熔炉不见了…");
                if (!menu::OpenFurnace(*owner_, deep_, col_, row_)) return Fail(L"熔炉打不开…");
                owner_->aiUiOpen = true;
                uiOpen_ = true;
                furnace::State* fs = furnace::Find(deep_, col_, row_);
                if (!fs) return Fail(L"熔炉不见了…");
                if (!fs->items[0].isEmpty() && fs->items[0].item != itemId_)
                    return Fail(L"熔炉里还有别的东西…");
                const int avail = CountBagItem(*owner_, itemId_);
                const int room = 64 - (fs->items[0].isEmpty() ? 0 : std::min(64, fs->items[0].count));
                want_ = std::min({ count_, avail, room });
                if (want_ <= 0) return Fail(L"背包里没有要烧的物品…");
                cookTicks_ = (long long)furnace::TotalCookTime(MakeItemStack(itemId_, 1)) * want_;
                const long long furnaceTicks = FuelTicksInFurnace(fs);
                const int slotFuelId = fs->items[1].isEmpty() ? -1 : fs->items[1].item;
                const long long bagBest = BestBagFuelTicks(*owner_, slotFuelId, itemId_, want_);
                if (furnaceTicks + bagBest < cookTicks_) {
                    Glog("[ai][smelt] pet%d insufficient fuel: have=%lld need=%lld\n",
                         owner_->id, furnaceTicks + bagBest, cookTicks_);
                    return Fail(L"燃料不够…");
                }
                furnace::SetAiSlow(furnace::Ref{ deep_, col_, row_ }, true);
                depStage_ = 0; stepT_ = 0; fuelGuard_ = 0; putIn_ = 0;
                timeoutSec_ = 60.0f + (float)cookTicks_ * 0.12f;
                st_ = St::Deposit;
                Glog("[ai][smelt] pet%d furnace UI open want=%d cook=%lld fuelHave=%lld\n",
                     owner_->id, want_, cookTicks_, furnaceTicks + bagBest);
            }
            break; }
        case St::Deposit: {
            AimBlockCenter(col_, row_, deep_);
            const float needT = (depStage_ == 0) ? 0.55f : 0.42f;
            if (stepT_ < needT) { stepT_ += dt; break; }
            stepT_ = 0;
            furnace::State* fs = furnace::Find(deep_, col_, row_);
            if (!fs) return Fail(L"熔炉不见了…");
            if (depStage_ == 0) {
                const int moved = menu::MoveInventoryToMenu(*owner_, 0, itemId_, want_);
                if (moved <= 0) return Fail(L"背包里没有要烧的物品…");
                putIn_ = moved;
                cookTicks_ = (long long)furnace::TotalCookTime(MakeItemStack(itemId_, 1)) * putIn_;
                g_p.Swing();
                Glog("[ai][smelt] pet%d deposit input item=%d x%d (UI)\n", owner_->id, itemId_, moved);
                depStage_ = 1;
                break;
            }
            const long long cur = FuelTicksInFurnace(fs);
            if (cur >= cookTicks_ || ++fuelGuard_ > 64) {
                st_ = St::Leave;
                t_ = 0;
                break;
            }
            int pickId = -1;
            if (!fs->items[1].isEmpty()) {
                pickId = fs->items[1].item;
            } else {
                struct FT { int id; long long total; };
                FT types[16];
                int nt = 0;
                for (int k = 0; k < 36; ++k) {
                    const ItemStack& s = owner_->inv.slots[k];
                    if (s.isEmpty() || !furnace::IsFuelId(s.item)) continue;
                    int idx = -1;
                    for (int i = 0; i < nt; ++i) if (types[i].id == s.item) { idx = i; break; }
                    if (idx < 0 && nt < 16) { idx = nt++; types[idx] = { s.item, 0 }; }
                    if (idx >= 0) types[idx].total += (long long)s.count * furnace::BurnDuration(s);
                }
                const long long remain = cookTicks_ - cur;
                int best = -1;
                for (int i = 0; i < nt; ++i) {
                    if (types[i].total < remain) continue;
                    if (best < 0 || types[i].total < types[best].total) best = i;
                }
                if (best < 0)
                    for (int i = 0; i < nt; ++i)
                        if (best < 0 || types[i].total > types[best].total) best = i;
                if (best >= 0) pickId = types[best].id;
            }
            if (pickId < 0) return Fail(L"燃料不够…");
            const int moved = menu::MoveInventoryToMenu(*owner_, 1, pickId, 1);
            if (moved <= 0) return Fail(L"燃料不够…");
            g_p.Swing();
            Glog("[ai][smelt] pet%d deposit fuel item=%d +1 (UI)\n", owner_->id, pickId);
            break; }
        case St::Leave: {
            AimBlockCenter(col_, row_, deep_);
            if (t_ < 0.50f) break;
            if (uiOpen_) { menu::Close(*owner_); uiOpen_ = false; }
            st_ = St::Cook;
            t_ = 0; cookT_ = 0; totalT_ = 0;
            nextTend_ = 2.4f; nextCheck_ = 6.5f;
            BrainSay(L"开始烧炼啦…");
            Glog("[ai][smelt] pet%d UI closed, wait by furnace (aiSlow=1)\n", owner_->id);
            break; }
        case St::Cook: {
            cookT_ += dt; totalT_ += dt;
            AimBlockCenter(col_, row_, deep_);
            if (cookT_ >= nextTend_) {   
                nextTend_ = cookT_ + 3.8f;
                g_p.Swing();
            }
            furnace::State* fs = furnace::Find(deep_, col_, row_);
            if (!fs) return Fail(L"熔炉不见了…");
            if (ResultReady(fs)) {
                takeDone_ = false;
                st_ = St::TakeAim;
                t_ = 0;
                break;
            }
            if (cookT_ >= nextCheck_) { st_ = St::CheckAim; t_ = 0; break; }
            if (totalT_ > timeoutSec_) return Fail(L"等太久啦，先不烧了…");
            break; }
        case St::CheckAim: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.AimReady() || t_ > 2.0f) { g_p.Swing(); t_ = 0; st_ = St::CheckOpen; }
            break; }
        case St::CheckOpen: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.4f) {
                if (menu::OpenFurnace(*owner_, deep_, col_, row_)) {
                    owner_->aiUiOpen = true;
                    uiOpen_ = true;
                    Glog("[ai][smelt] pet%d check furnace UI\n", owner_->id);
                }
                t_ = 0;
                st_ = St::CheckStay;
            }
            break; }
        case St::CheckStay: {
            AimBlockCenter(col_, row_, deep_);
            furnace::State* fs = furnace::Find(deep_, col_, row_);
            if (fs && ResultReady(fs)) {
                takeDone_ = false;
                st_ = St::Take;   
                t_ = 0;
                break;
            }
            if (t_ >= 1.15f) {
                if (uiOpen_) { menu::Close(*owner_); uiOpen_ = false; }
                nextCheck_ = cookT_ + 8.5f;
                st_ = St::Cook;
                t_ = 0;
            }
            break; }
        case St::TakeAim: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.AimReady() || t_ > 2.0f) { g_p.Swing(); t_ = 0; st_ = St::TakeOpen; }
            break; }
        case St::TakeOpen: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.4f) {
                if (menu::OpenFurnace(*owner_, deep_, col_, row_)) {
                    owner_->aiUiOpen = true;
                    uiOpen_ = true;
                }
                t_ = 0;
                st_ = St::Take;
            }
            break; }
        case St::Take: {
            if (!owner_->invOpen || owner_->uiKind != 2 ||
                owner_->uiFurnaceBand != deep_ || owner_->uiFurnaceCol != col_ || owner_->uiFurnaceRow != row_) {
                return Fail(L"熔炉界面被关掉了…");
            }
            AimBlockCenter(col_, row_, deep_);
            if (!takeDone_) {
                if (t_ < 0.35f) break;
                const int moved = menu::TakeMenuSlotToInventory(*owner_, 2);
                g_p.Swing();
                takeDone_ = true;
                t_ = 0;
                if (moved <= 0) return Fail(L"烧炼失败了…");
                Glog("[ai][smelt] pet%d take result item=%d x%d (UI)\n", owner_->id, itemId_, moved);
                break;
            }
            if (t_ < 0.45f) break;
            if (uiOpen_) { menu::Close(*owner_); uiOpen_ = false; }
            furnace::SetAiSlow(furnace::Ref{ deep_, col_, row_ }, false);
            finishedOk_ = true;
            active_ = false;
            BrainSay(L"烧好啦！");
            Glog("[ai][smelt] pet%d done result=%d (source=AI)\n", owner_->id, resultId_);
            return false; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) nav_.Input(in);
    }
    void stop() override {
        if (uiOpen_ && owner_ && owner_->invOpen && owner_->uiKind == 2) menu::Close(*owner_);
        uiOpen_ = false;
        if (active_ && !finishedOk_) {
            furnace::SetAiSlow(furnace::Ref{ deep_, col_, row_ }, false);   
            Glog("[ai][smelt] pet%d cancelled (fire left burning)\n", owner_ ? owner_->id : 0);
        }
        active_ = false;
    }
private:
    static long long FuelTicksInFurnace(const furnace::State* s) {
        if (!s) return 0;
        long long t = s->fuelLeft;
        if (furnace::IsFuelItem(s->items[1]))
            t += (long long)s->items[1].count * furnace::BurnDuration(s->items[1]);
        return t;
    }
    
    
    static long long BestBagFuelTicks(const Pet& pt, int slotFuelId, int inputItem, int inputCount) {
        long long best = 0;
        for (int k = 0; k < 36; ++k) {
            const ItemStack& s = pt.inv.slots[k];
            if (s.isEmpty() || !furnace::IsFuelId(s.item)) continue;
            if (slotFuelId >= 0 && s.item != slotFuelId) continue;
            const int id = s.item;
            long long total = 0;
            int skip = (id == inputItem) ? std::max(0, inputCount) : 0;
            for (int j = 0; j < 36; ++j) {
                const ItemStack& t = pt.inv.slots[j];
                if (t.isEmpty() || t.item != id) continue;
                int cnt = t.count;
                if (skip > 0) {
                    const int use = std::min(cnt, skip);
                    cnt -= use;
                    skip -= use;
                }
                if (cnt > 0) total += (long long)cnt * furnace::BurnDuration(t);
            }
            if (total > best) best = total;
        }
        return best;
    }
    bool ResultReady(const furnace::State* st) const {
        if (!st || st->items[2].isEmpty() || st->items[2].item != resultId_) return false;
        if (putIn_ > 0 && st->items[2].count >= putIn_) return true;
        return st->items[0].isEmpty() && st->fuelLeft <= 0 && st->cookDone == 0;
    }
    bool Fail(const wchar_t* say) {
        if (uiOpen_ && owner_ && owner_->invOpen) menu::Close(*owner_);
        uiOpen_ = false;
        if (active_) {
            furnace::SetAiSlow(furnace::Ref{ deep_, col_, row_ }, false);
            active_ = false;
        }
        if (say && say[0]) BrainSay(say);
        Glog("[ai][smelt] pet%d abort\n", owner_ ? owner_->id : 0);
        return false;
    }
    enum class St { Walk, Aim, Opening, Deposit, Leave, Cook, CheckAim, CheckOpen, CheckStay, TakeAim, TakeOpen, Take };
    std::wstring name_;
    int count_;
    Pet* owner_ = nullptr;
    int itemId_ = -1, resultId_ = -1, want_ = 0, putIn_ = 0;
    int col_ = 0, row_ = 0, deep_ = 0;
    bool active_ = false, uiOpen_ = false, finishedOk_ = false, takeDone_ = false;
    int depStage_ = 0, fuelGuard_ = 0;
    long long cookTicks_ = 0;
    St st_ = St::Walk;
    float t_ = 0.0f, stepT_ = 0.0f, cookT_ = 0.0f, totalT_ = 0.0f;
    float nextTend_ = 0.0f, nextCheck_ = 0.0f, timeoutSec_ = 300.0f;
    NavPath nav_;
};


class EatGoal : public Goal {
public:
    explicit EatGoal(int itemId) : itemId_(itemId) {}
    const char* name() const override { return "eat"; }
    void start() override {
        int r = g_caps.aiEat ? g_caps.aiEat(itemId_) : -1;
        if (r == 1) {
            active_ = true;
            t_ = 0.0f;
            return;
        }
        if (r == -2) BrainSay(L"背包里没有能吃的食物…");
        else if (r == -3) BrainSay(L"现在还不饿呢");
        else BrainSay(L"吃不了东西…");
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        if (g_cur && g_cur->surv.eating && t_ < 10.0f) return true;
        active_ = false;
        if (t_ >= 10.0f) {
            if (g_cur && g_cur->surv.eating) survival::StopEating(*g_cur);
            BrainSay(L"吃得有点慢…");
        } else {
            BrainSay(L"吃饱啦！");
        }
        return false;
    }
    void stop() override {
        if (active_) {
            if (g_cur && g_cur->surv.eating) survival::StopEating(*g_cur);
            active_ = false;
        }
    }
private:
    int itemId_;
    bool active_ = false;
    float t_ = 0.0f;
};


class UseGoal : public Goal {
public:
    explicit UseGoal(int kind) : kind_(kind) {}
    const char* name() const override { return "use"; }
    void start() override {
        owner_ = g_cur;
        active_ = false; uiOpen_ = false;
        st_ = St::Walk; t_ = 0;
        if (!owner_ || !owner_->alive || owner_->surv.dead) return;
        const int blockId = kind_ == 1 ? 124 : 123;
        BlockCell b = FindNearestBlockCell(blockId, PetColWorld(*owner_));
        if (!b.valid) {
            BrainSay(kind_ == 1 ? L"附近够不到熔炉…" : L"附近够不到工作台…");
            Glog("[ai][use] pet%d %s not found in world\n", owner_->id, kind_ == 1 ? "furnace" : "crafting_table");
            return;
        }
        col_ = b.col; row_ = b.row; deep_ = b.deep;
        active_ = true;
        t_ = 0;
        nav_.BeginOperate(col_, row_, deep_);
        st_ = St::Walk;
        Glog("[ai][use] pet%d go %s cell=(%d,%d,band=%d)\n",
             owner_->id, kind_ == 1 ? "furnace" : "crafting_table", col_, row_, deep_);
    }
    bool tick(float dt) override {
        if (!active_) return false;
        t_ += dt;
        switch (st_) {
        case St::Walk: {
            if (nav_.Tick(dt)) break;
            if (nav_.Failed()) {
                MarkBadUseCell(deep_, col_, row_, 10000);
                BrainSay(kind_ == 1 ? L"熔炉那边过不去…" : L"工作台那边过不去…");
                active_ = false;
                return false;
            }
            st_ = St::Aim;
            t_ = 0;
            break; }
        case St::Aim: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.AimReady() || t_ > 2.5f) { g_p.Swing(); t_ = 0; st_ = St::Opening; }
            break; }
        case St::Opening: {
            AimBlockCenter(col_, row_, deep_);
            if (g_p.GetPose().attackTime >= 0.5f || t_ > 0.4f) {
                bool ok = false;
                const int wantId = kind_ == 1 ? 124 : 123;
                if (g_caps.blockAt(col_, row_, deep_) == wantId) {
                    ok = (kind_ == 1) ? menu::OpenFurnace(*owner_, deep_, col_, row_)
                                      : menu::OpenCraftingTable(*owner_);
                }
                if (!ok) {
                    BrainSay(kind_ == 1 ? L"熔炉打不开…" : L"工作台打不开…");
                    active_ = false;
                    return false;
                }
                owner_->aiUiOpen = true;
                uiOpen_ = true;
                t_ = 0;
                st_ = St::Opened;
                Glog("[ai][use] pet%d %s at (%d,%d,band=%d) UI open\n",
                     owner_->id, kind_ == 1 ? "furnace" : "crafting_table", col_, row_, deep_);
            }
            break; }
        case St::Opened: {
            AimBlockCenter(col_, row_, deep_);
            if (t_ >= 1.8f) {
                if (uiOpen_) { menu::Close(*owner_); uiOpen_ = false; }
                BrainSay(kind_ == 1 ? L"熔炉就在手边，可以烧东西了" : L"工作台就在手边，可以合成啦");
                active_ = false;
                return false;
            }
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) nav_.Input(in);
    }
    void stop() override {
        if (uiOpen_ && owner_ && owner_->invOpen) menu::Close(*owner_);
        uiOpen_ = false;
        active_ = false;
    }
private:
    enum class St { Walk, Aim, Opening, Opened };
    Pet* owner_ = nullptr;
    int kind_ = 0;
    int col_ = 0, row_ = 0, deep_ = 0;
    bool active_ = false, uiOpen_ = false;
    St st_ = St::Walk;
    float t_ = 0.0f;
    NavPath nav_;
};

int ParseUseKind(const wchar_t* arg) {
    std::wstring s = TrimArg(arg ? arg : L"");
    for (wchar_t& c : s) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    if (s.find(L"熔炉") != std::wstring::npos || s.find(L"furnace") != std::wstring::npos) return 1;
    if (s.find(L"工作台") != std::wstring::npos || s.find(L"craft") != std::wstring::npos ||
        s.find(L"table") != std::wstring::npos) return 0;
    return -1;
}

Goal* CraftMake(const wchar_t* arg) {
    std::wstring name; int cnt = 1;
    if (!SplitNameCount(arg, name, cnt)) return nullptr;
    return new CraftGoal(name, cnt, AllDigits(name));   
}
Goal* SmeltMake(const wchar_t* arg) {
    std::wstring name; int cnt = 1;
    if (!SplitNameCount(arg, name, cnt)) return nullptr;
    return new SmeltGoal(name, cnt);
}
Goal* EatMake(const wchar_t* arg) {
    std::wstring name = TrimArg(arg ? arg : L"");
    int itemId = -1;
    if (!name.empty()) {
        itemId = g_caps.resolveItem ? g_caps.resolveItem(name.c_str()) : -1;
        if (itemId < 0) {
            BrainSay(L"没听过这种食物…");
            return nullptr;
        }
    }
    return new EatGoal(itemId);
}
Goal* UseMake(const wchar_t* arg) {
    int kind = ParseUseKind(arg);
    if (kind < 0) {
        BrainSay(L"要用工作台还是熔炉呀？");
        return nullptr;
    }
    return new UseGoal(kind);
}
Goal* ChestTakeMake(const wchar_t* arg) {
    std::wstring s = TrimArg(arg ? arg : L"");
    if (s.empty()) return nullptr;
    size_t sp = s.find_first_of(L" ,，\t");
    std::wstring a = sp == std::wstring::npos ? s : s.substr(0, sp);
    std::wstring b = sp == std::wstring::npos ? L"1" : TrimArg(s.substr(sp + 1));
    if (!AllDigits(a)) return nullptr;
    const int itemId = _wtoi(a.c_str());
    const int cnt = AllDigits(b) ? std::max(1, _wtoi(b.c_str())) : 1;
    if (itemId < 0) return nullptr;
    return new ChestTakeGoal(itemId, cnt);
}

} 

PET_SKILL(craft, "craft", "走到工作台/打开背包界面合成物品（真实扣材料、界面可看、动作拟人；例：craft 铁锭 2）", "物品名 [数量]", "survival", CraftMake)
PET_SKILL(smelt, "smelt", "走到熔炉旁开炉投料加燃料、守着烧、开炉取产物（真实耗时；例：smelt 生铁 1）", "物品名 [数量]", "survival", SmeltMake)
PET_SKILL(eat,   "eat",   "从背包选食物吃下恢复饱食（不写食物名自动挑一份能吃的）", "[食物名]", "survival", EatMake)
PET_SKILL(use,   "use",   "走到最近工作台/熔炉旁打开界面使用一下", "工作台|熔炉", "survival", UseMake)
PET_SKILL(chest_take, "chest_take", "走到最近装有指定物品的箱子旁开箱取入背包（AI 生存领料用；参数：物品id 数量）", "物品id [数量]", "survival", ChestTakeMake)
