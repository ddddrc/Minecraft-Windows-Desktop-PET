
#include "mining.h"
#include "globals.h"
#include "json_text.h"
#include "mc_files.h"
#include "log.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mining {
namespace {




float WorldBlockSize() {
    float bs = BLOCK_PX * g_scale;
    return bs > 1e-3f ? bs : 1.0f;
}

struct EyePoint { double x = 0, y = 0, z = 0; };

EyePoint EyeOf(const Pet& pt) {
    const float bs = WorldBlockSize();
    const float eyeHeight = pt.p.manualIn.sneak ? 1.27f : 1.62f;
    return EyePoint{ (double)pt.p.x / bs,
                     (double)(g_worldGround - pt.p.y) / bs + eyeHeight,
                     (double)pt.p.z };
}

double PointToBoxDistSq(const EyePoint& p, double x0, double y0, double z0,
                        double x1, double y1, double z1) {
    double dx = p.x < x0 ? x0 - p.x : (p.x > x1 ? p.x - x1 : 0.0);
    double dy = p.y < y0 ? y0 - p.y : (p.y > y1 ? p.y - y1 : 0.0);
    double dz = p.z < z0 ? z0 - p.z : (p.z > z1 ? p.z - z1 : 0.0);
    return dx * dx + dy * dy + dz * dz;
}

uint8_t ToolMaskBit(ToolClass cls) {
    switch (cls) {
    case ToolClass::Pickaxe: return 1u;
    case ToolClass::Axe: return 2u;
    case ToolClass::Shovel: return 4u;
    case ToolClass::Hoe: return 8u;
    default: return 0u;
    }
}

bool IsMiningToolClass(ToolClass cls) {
    return cls == ToolClass::Pickaxe || cls == ToolClass::Axe ||
           cls == ToolClass::Shovel || cls == ToolClass::Hoe;
}


constexpr float kHarvestBreakDivisor = 30.0F;
constexpr float kNonHarvestBreakDivisor = 100.0F;




bool ToolStillMatches(const Pet& pt, const MiningState& ms, int slot, int requireAi) {
    if (!ms.active) return false;
    if (requireAi && !ms.ai) return false;
    const int sel = std::clamp(slot, 0, 8);
    const ItemStack& tool = pt.inv.slots[sel];
    return ms.toolItem == tool.item && ms.toolDamage == tool.damage;
}

void CaptureTool(Pet& pt, MiningState& ms, int slot) {
    const int sel = std::clamp(slot, 0, 8);
    const ItemStack& tool = pt.inv.slots[sel];
    ms.toolSlot = sel;
    ms.toolItem = tool.item;
    ms.toolDamage = tool.damage;
}

const char* ItemNameOrDash(int itemId) {
    if (itemId < 0) return "-";
    const mc::ItemProps* props = mc::ItemById(itemId);
    return (props && props->vanilla) ? props->vanilla : "-";
}

float AdvanceProgress(Pet& pt, const mc::BlockProps* bp, MiningState& ms,
                      const char* tag, bool allowRestart) {
    const int sel = std::clamp(pt.hotbarSel, 0, 8);
    const ItemStack& tool = pt.inv.slots[sel];
    if (allowRestart && (ms.toolSlot != sel || ms.toolItem != tool.item || ms.toolDamage != tool.damage)) {
        CaptureTool(pt, ms, sel);
        ms.progress = 0.0f;
        ms.ticks = 0;
        ms.lastQuartile = 0;
        Glog("[mine] %s restart cell=(%d,%d,%d) tool=%d\n", tag, ms.col, ms.row, ms.deep, tool.item);
    }
    float step = TickBreakProgress(pt, bp, tool, false);
    if (step <= 0.0f) return -1.0f;
    if (ms.ai) step *= 0.55f;   
    ms.progress += step;
    ++ms.ticks;
    return step;
}

void ReportQuartiles(MiningState& ms, const char* tag) {
    const int q = (int)(ms.progress * 4.0f);
    if (q > ms.lastQuartile && q < 4) {
        ms.lastQuartile = q;
        Glog("[mine] %s progress %d%% cell=(%d,%d,%d) tick=%d\n",
             tag, q * 25, ms.col, ms.row, ms.deep, ms.ticks);
    }
}




struct LootDice {
    uint64_t state;
    LootDice() : state(0xA24BAED4963EE407ULL ^ (uint64_t)GetTickCount64()) {}
    uint32_t Next32() {
        state += 0x9E3779B97F4A7C15ULL;
        uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        z ^= z >> 31;
        return (uint32_t)(z >> 32);
    }
    float Unit() { return (float)(Next32() >> 8) * (1.0f / 16777216.0f); }
    int Inclusive(int lo, int hi) {
        if (hi <= lo) return lo;
        uint32_t span = (uint32_t)((uint64_t)(int64_t)hi - (int64_t)lo + 1ULL);
        return lo + (int)(Next32() % (span ? span : 1u));
    }
};

LootDice& Dice() {
    static LootDice d;
    return d;
}

struct LootEnv {
    const char* vanilla = "";
    bool headPart = false;
    bool tntUnstable = false;
    float explosionRadius = 0.0f;
};

std::string_view NoNamespace(std::string_view s) {
    size_t p = s.find(':');
    return p == std::string_view::npos ? s : s.substr(p + 1);
}

bool TestCondition(const jsonlite::Value& cond, const LootEnv& env) {
    const jsonlite::Value* nm = cond.get("condition");
    if (!nm || !nm->isText()) return false;
    const std::string_view name = NoNamespace(nm->text);

    if (name == "survives_explosion") {
        if (env.explosionRadius > 0.0f) return Dice().Unit() <= 1.0f / env.explosionRadius;
        return true;
    }
    if (name == "match_tool") return false;
    if (name == "table_bonus") {
        const jsonlite::Value* chances = cond.get("chances");
        if (!chances || !chances->isList() || chances->list.empty() || !chances->list[0].isNumber())
            return false;
        return Dice().Unit() < (float)chances->list[0].real;
    }
    if (name == "block_state_property") {
        if (const jsonlite::Value* blk = cond.get("block")) {
            if (blk->isText()) {
                if (NoNamespace(blk->text) != env.vanilla) return false;
            }
        }
        const jsonlite::Value* props = cond.get("properties");
        if (props && props->isMap()) {
            for (const auto& kv : props->map) {
                if (!kv.second.isText()) return false;
                const std::string& want = kv.second.text;
                if (kv.first == "part") {
                    const char* have = env.headPart ? "head" : "foot";
                    if (want != have) return false;
                } else if (kv.first == "unstable") {
                    const bool wantUnstable = (want == "true");
                    if (wantUnstable != env.tntUnstable) return false;
                } else {
                    return false;
                }
            }
        }
        return true;
    }
    return false;
}

bool TestConditions(const jsonlite::Value* conds, const LootEnv& env) {
    if (!conds || !conds->isList()) return true;
    for (const jsonlite::Value& c : conds->list)
        if (!TestCondition(c, env)) return false;
    return true;
}

int NumberFromProvider(const jsonlite::Value* np, int fallback) {
    if (!np) return fallback;
    if (np->isNumber()) return (int)np->real;
    if (np->isMap()) {
        const jsonlite::Value* ty = np->get("type");
        if (ty && ty->isText()) {
            std::string_view t = NoNamespace(ty->text);
            if (t == "uniform") {
                const jsonlite::Value* mn = np->get("min");
                const jsonlite::Value* mx = np->get("max");
                int lo = (mn && mn->isNumber()) ? (int)mn->real : 0;
                int hi = (mx && mx->isNumber()) ? (int)mx->real : lo;
                return Dice().Inclusive(lo, hi);
            }
            if (t == "constant") {
                const jsonlite::Value* v = np->get("value");
                return (v && v->isNumber()) ? (int)v->real : fallback;
            }
        }
    }
    return fallback;
}

void RunItemFunctions(const jsonlite::Value* funcs, const LootEnv& env, int& count) {
    if (!funcs || !funcs->isList()) return;
    for (const jsonlite::Value& fn : funcs->list) {
        if (!TestConditions(fn.get("conditions"), env)) continue;
        const jsonlite::Value* nameNode = fn.get("function");
        if (!nameNode || !nameNode->isText()) continue;
        const std::string_view name = NoNamespace(nameNode->text);
        if (name == "set_count") {
            int v = NumberFromProvider(fn.get("count"), 1);
            const jsonlite::Value* add = fn.get("add");
            bool additive = true;
            if (add && add->kind == jsonlite::Kind::Flag) additive = add->flag;
            count = additive ? count + v : v;
        } else if (name == "apply_bonus") {
            
        } else if (name == "limit_count") {
            int lo = INT_MIN, hi = INT_MAX;
            if (const jsonlite::Value* lim = fn.get("limit")) {
                if (lim->isMap()) {
                    if (const jsonlite::Value* mn = lim->get("min"))
                        if (mn->isNumber()) lo = (int)mn->real;
                    if (const jsonlite::Value* mx = lim->get("max"))
                        if (mx->isNumber()) hi = (int)mx->real;
                }
            }
            count = std::clamp(count, lo, hi);
        } else if (name == "explosion_decay") {
            if (env.explosionRadius > 0.0f) {
                const float p = 1.0f / env.explosionRadius;
                int kept = 0;
                for (int i = 0; i < count; ++i)
                    if (Dice().Unit() <= p) ++kept;
                count = kept;
            }
        }
    }
}

bool EvaluateEntry(const jsonlite::Value& entry, const LootEnv& env, bool conditionsDone,
                   int& itemId, int& count) {
    if (!conditionsDone && !TestConditions(entry.get("conditions"), env)) return false;
    const jsonlite::Value* typeNode = entry.get("type");
    if (!typeNode || !typeNode->isText()) return false;
    const std::string_view type = NoNamespace(typeNode->text);
    if (type == "item") {
        const jsonlite::Value* nameNode = entry.get("name");
        if (!nameNode || !nameNode->isText()) return false;
        const std::string clean(NoNamespace(nameNode->text));
        const mc::ItemProps* props = mc::ItemByVanilla(clean.c_str());
        if (!props) {
            Glog("[loot] ERROR unknown item '%s' in %s table\n", clean.c_str(), env.vanilla);
            return false;
        }
        int n = 1;
        RunItemFunctions(entry.get("functions"), env, n);
        if (n <= 0) return false;
        itemId = props->id;
        count = n;
        return true;
    }
    if (type == "alternatives") {
        const jsonlite::Value* children = entry.get("children");
        if (!children || !children->isList()) return false;
        for (const jsonlite::Value& child : children->list) {
            if (EvaluateEntry(child, env, false, itemId, count)) return true;
        }
        return false;
    }
    return false;
}

struct CachedTable {
    bool usable = false;
    jsonlite::Value doc;
};

const CachedTable& FetchLootTable(const char* vanilla) {
    static std::unordered_map<std::string, CachedTable> cache;
    auto it = cache.find(vanilla);
    if (it != cache.end()) return it->second;
    CachedTable& slot = cache[vanilla];
    std::string body;
    if (mcfiles::ReadDataText(L"loot_table\\blocks", vanilla, body)) {
        if (jsonlite::Decode(body, slot.doc) && slot.doc.isMap()) slot.usable = true;
    }
    if (!slot.usable)
        Glog("[loot] ERROR missing/invalid loot table %s (data/mc/loot_table/blocks/)\n", vanilla);
    return slot;
}

}   




double BlockInteractionRange(const Pet& pt) {
    
    return pt.gameMode == GameMode::Creative ? kCreativeBlockInteractionRange : kBlockInteractionRange;
}

double EntityInteractionRange(const Pet& pt) {
    
    return pt.gameMode == GameMode::Creative ? kCreativeEntityInteractionRange : kEntityInteractionRange;
}

bool InBlockInteractionRange(const Pet& pt, int col, int row, int deep, double buffer) {
    const EyePoint eye = EyeOf(pt);
    const double ox = (double)g_worldOx / WorldBlockSize();
    const double x0 = ox + (double)col, y0 = (double)row, z0 = (double)deep;
    const double maxRange = BlockInteractionRange(pt) + buffer;
    return PointToBoxDistSq(eye, x0, y0, z0, x0 + 1.0, y0 + 1.0, z0 + 1.0) < maxRange * maxRange;
}

bool InEntityInteractionRange(const Pet& pt,
                              double x0, double y0, double z0,
                              double x1, double y1, double z1,
                              double buffer) {
    const EyePoint eye = EyeOf(pt);
    const double maxRange = EntityInteractionRange(pt) + buffer;
    return PointToBoxDistSq(eye, x0, y0, z0, x1, y1, z1) < maxRange * maxRange;
}




float ItemBreakSpeed(int itemId, const mc::BlockProps* block) {
    if (itemId < 0 || !block) return 1.0f;
    const mc::ItemProps* item = mc::ItemById(itemId);
    if (!item) return 1.0f;
    const uint8_t bit = ToolMaskBit(item->toolClass);
    if (!bit) return 1.0f;
    return (block->toolMask & bit) != 0 ? item->toolSpeed : 1.0f;
}

int ToolWearPerBlock(int itemId) {
    const mc::ItemProps* item = itemId >= 0 ? mc::ItemById(itemId) : nullptr;
    if (!item) return 0;
    if (IsMiningToolClass(item->toolClass)) return 1;
    if (item->toolClass == ToolClass::Sword) return 2;
    if (item->toolClass == ToolClass::Spear) return 0;
    if (item->vanilla && (std::strcmp(item->vanilla, "mace") == 0 ||
                          std::strcmp(item->vanilla, "trident") == 0))
        return 2;
    return 0;
}

bool ToolHarvestsBlock(const ItemStack& tool, const mc::BlockProps* block) {
    if (tool.isEmpty() || !block) return false;
    const mc::ItemProps* item = mc::ItemById(tool.item);
    if (!item) return false;
    const uint8_t bit = ToolMaskBit(item->toolClass);
    if (!bit) return false;
    if (item->toolTier < block->toolTierReq) return false;
    return (block->toolMask & bit) != 0;
}

bool CorrectToolForHarvest(const mc::BlockProps* block, const ItemStack& tool) {
    if (!block) return false;
    return !block->requiresCorrectTool || ToolHarvestsBlock(tool, block);
}

float BreakSpeed(const Pet& pt, const mc::BlockProps* block, const ItemStack& tool,
                 bool eyeInWater) {
    float speed = ItemBreakSpeed(tool.isEmpty() ? -1 : tool.item, block);
    if (speed > 1.0F) speed += kMiningEfficiency;
    speed *= kBlockBreakSpeed;
    if (eyeInWater) speed *= kSubmergedMiningSpeed;
    if (!pt.p.onGround) speed /= 5.0F;
    return speed;
}

float TickBreakProgress(const Pet& pt, const mc::BlockProps* block, const ItemStack& tool,
                        bool eyeInWater) {
    if (!block) return 0.0f;
    const float destroySpeed = block->hardness;
    if (destroySpeed == -1.0F) return 0.0F;
    const float divisor = CorrectToolForHarvest(block, tool) ? kHarvestBreakDivisor
                                                             : kNonHarvestBreakDivisor;
    const float speed = BreakSpeed(pt, block, tool, eyeInWater);
    if (destroySpeed == 0.0F)
        return speed > 0.0F ? std::numeric_limits<float>::infinity() : 0.0F;
    return speed / destroySpeed / divisor;
}

void ApplyToolWear(Pet& pt, int hotbarSlot, const mc::BlockProps* block) {
    if (pt.gameMode != GameMode::Survival) return;
    if (!block || block->hardness == 0.0F) return;
    const int sel = std::clamp(hotbarSlot, 0, 8);
    ItemStack& tool = pt.inv.slots[sel];
    if (tool.isEmpty()) return;
    const int wear = ToolWearPerBlock(tool.item);
    if (wear <= 0) return;
    const int maxD = tool.maxDamage();
    if (maxD <= 0) return;
    tool.damage += wear;
    if (tool.damage >= maxD) {
        const mc::ItemProps* props = mc::ItemById(tool.item);
        Glog("[mine] tool broke pet%d slot=%d item=%d(%s) dmg=%d/%d\n",
             pt.id, sel, tool.item, (props && props->vanilla) ? props->vanilla : "?",
             tool.damage, maxD);
        ShrinkStack(tool, 1);
    }
}




void ResetMining(Pet& pt) { pt.mining = MiningState{}; }

int ManualMineTick20(Pet& pt, int col, int row, int deep, int blockId) {
    MiningState& ms = pt.mining;
    const mc::BlockProps* bp = mc::BlockById(blockId);
    if (!bp || bp->hardness < 0.0F) {
        ResetMining(pt);
        return -1;
    }
    const int sel = std::clamp(pt.hotbarSel, 0, 8);
    const ItemStack& tool = pt.inv.slots[sel];
    const bool sameTarget = ms.active && !ms.ai && ms.col == col && ms.row == row &&
                            ms.deep == deep && ms.blockId == blockId &&
                            ms.toolItem == tool.item && ms.toolDamage == tool.damage;
    if (!sameTarget) {
        ResetMining(pt);
        const float first = TickBreakProgress(pt, bp, tool, false);
        if (first <= 0.0F) return -1;
        if (first >= 1.0F) return 1;
        ms.active = true;
        ms.ai = false;
        ms.col = col;
        ms.row = row;
        ms.deep = deep;
        ms.blockId = blockId;
        CaptureTool(pt, ms, sel);
        ms.progress = 0.0F;
        ms.ticks = 0;
        Glog("[mine] start cell=(%d,%d,%d) id=%d hard=%.2f tool=%d(%s) speed=%.2f step=%.4f est_ticks=%.1f\n",
             col, row, deep, blockId, bp->hardness, tool.item, ItemNameOrDash(tool.item),
             BreakSpeed(pt, bp, tool, false), first, 1.0F / first);
        return 0;
    }
    const float step = AdvanceProgress(pt, bp, ms, "", false);
    if (step < 0.0f) {
        ResetMining(pt);
        return -1;
    }
    if (ms.progress >= 1.0F) {
        Glog("[mine] done cell=(%d,%d,%d) id=%d ticks=%d progress=%.3f\n",
             col, row, deep, blockId, ms.ticks, ms.progress);
        ResetMining(pt);
        return 1;
    }
    ReportQuartiles(ms, "");
    return 0;
}

int AiMineRequest(Pet& pt, int col, int row, int deep, int blockId) {
    MiningState& ms = pt.mining;
    if (blockId < 0) {
        if (ms.active && ms.ai) ResetMining(pt);
        return -1;
    }
    if (!InBlockInteractionRange(pt, col, row, deep)) {
        if (ms.active && ms.ai) ResetMining(pt);
        static unsigned long long lastLog = 0;
        unsigned long long now = GetTickCount64();
        if (now - lastLog > 1500) {
            lastLog = now;
            Glog("[mine] ai out of reach cell=(%d,%d,%d) range=%.2f\n",
                 col, row, deep, BlockInteractionRange(pt));
        }
        return -1;
    }
    const mc::BlockProps* bp = mc::BlockById(blockId);
    if (!bp || bp->hardness < 0.0F) {
        if (ms.active && ms.ai) ResetMining(pt);
        return -1;
    }
    if (ms.delay > 0) {
        ms.lastReqMs = GetTickCount64();
        return 0;
    }
    const int sel = std::clamp(pt.hotbarSel, 0, 8);
    const ItemStack& tool = pt.inv.slots[sel];
    const bool sameTarget = ms.active && ms.ai && ms.col == col && ms.row == row &&
                            ms.deep == deep && ms.blockId == blockId && ms.toolSlot == sel &&
                            ms.toolItem == tool.item && ms.toolDamage == tool.damage;
    ms.lastReqMs = GetTickCount64();
    if (sameTarget) return 0;
    ResetMining(pt);
    ms.lastReqMs = GetTickCount64();
    const float first = TickBreakProgress(pt, bp, tool, false);
    if (first <= 0.0F) return -1;
    if (first >= 1.0F) {
        Glog("[mine] ai insta cell=(%d,%d,%d) id=%d hard=%.2f tool=%d\n",
             col, row, deep, blockId, bp->hardness, tool.item);
        return 1;
    }
    ms.active = true;
    ms.ai = true;
    ms.col = col;
    ms.row = row;
    ms.deep = deep;
    ms.blockId = blockId;
    CaptureTool(pt, ms, sel);
    ms.progress = 0.0F;
    ms.ticks = 0;
    Glog("[mine] ai start cell=(%d,%d,%d) id=%d hard=%.2f tool=%d(%s) speed=%.2f step=%.4f est_ticks=%.1f\n",
         col, row, deep, blockId, bp->hardness, tool.item, ItemNameOrDash(tool.item),
         BreakSpeed(pt, bp, tool, false), first, 1.0F / first);
    return 0;
}

int AiMineTick20(Pet& pt) {
    MiningState& ms = pt.mining;
    if (!ms.active || !ms.ai) return 0;
    const mc::BlockProps* bp = mc::BlockById(ms.blockId);
    if (!bp || bp->hardness < 0.0F) {
        ResetMining(pt);
        return -1;
    }
    if (!InBlockInteractionRange(pt, ms.col, ms.row, ms.deep)) {
        Glog("[mine] ai cancel out of reach cell=(%d,%d,%d)\n", ms.col, ms.row, ms.deep);
        ResetMining(pt);
        return -1;
    }
    const float step = AdvanceProgress(pt, bp, ms, "ai", true);
    if (step < 0.0f) {
        ResetMining(pt);
        return -1;
    }
    if (ms.progress >= 1.0F) {
        Glog("[mine] ai done cell=(%d,%d,%d) id=%d ticks=%d progress=%.3f\n",
             ms.col, ms.row, ms.deep, ms.blockId, ms.ticks, ms.progress);
        ResetMining(pt);
        return 1;
    }
    ReportQuartiles(ms, "ai");
    return 0;
}




int EvaluateBlockLoot(const char* vanilla, bool headPart, bool tntUnstable,
                      float explosionRadius, std::vector<LootDrop>& out) {
    out.clear();
    if (!vanilla || !vanilla[0]) return 0;
    const CachedTable& table = FetchLootTable(vanilla);
    if (!table.usable) return 0;
    const jsonlite::Value* pools = table.doc.get("pools");
    if (!pools || !pools->isList()) return 0;

    LootEnv env;
    env.vanilla = vanilla;
    env.headPart = headPart;
    env.tntUnstable = tntUnstable;
    env.explosionRadius = explosionRadius;

    for (const jsonlite::Value& pool : pools->list) {
        if (!TestConditions(pool.get("conditions"), env)) continue;
        const int rolls = NumberFromProvider(pool.get("rolls"), 1);
        const jsonlite::Value* entries = pool.get("entries");
        if (!entries || !entries->isList() || entries->list.empty()) continue;
        for (int r = 0; r < rolls; ++r) {
            const jsonlite::Value* picked = nullptr;
            if (entries->list.size() == 1) {
                const jsonlite::Value& only = entries->list[0];
                if (!TestConditions(only.get("conditions"), env)) continue;
                picked = &only;
            } else {
                std::vector<const jsonlite::Value*> cands;
                std::vector<int> weights;
                int totalWeight = 0;
                for (const jsonlite::Value& e : entries->list) {
                    if (!TestConditions(e.get("conditions"), env)) continue;
                    int w = 1;
                    if (const jsonlite::Value* wj = e.get("weight"))
                        if (wj->isNumber()) w = std::max(1, (int)wj->real);
                    cands.push_back(&e);
                    weights.push_back(w);
                    totalWeight += w;
                }
                if (cands.empty()) continue;
                int roll = (int)(Dice().Next32() % (uint32_t)std::max(1, totalWeight));
                for (size_t k = 0; k < cands.size(); ++k) {
                    if (roll < weights[k]) { picked = cands[k]; break; }
                    roll -= weights[k];
                }
                if (!picked) picked = cands.back();
            }
            if (!picked) continue;
            int itemId = -1, cnt = 0;
            LootEnv fx = env;
            if (!EvaluateEntry(*picked, fx, true, itemId, cnt)) continue;
            RunItemFunctions(pool.get("functions"), fx, cnt);
            if (itemId >= 0 && cnt > 0) out.push_back(LootDrop{ itemId, cnt });
        }
    }
    return (int)out.size();
}

void SelfCheck() {
    auto idOf = [](const char* name) -> int {
        const mc::ItemProps* p = mc::ItemByVanilla(name);
        return p ? p->id : -1;
    };
    auto verify = [&](const char* vanilla, bool head, bool unstable, float radius,
                      const char* expect, int lo, int hi) {
        std::vector<LootDrop> drops;
        const int n = EvaluateBlockLoot(vanilla, head, unstable, radius, drops);
        const int item = n > 0 ? drops[0].item : -1;
        const int cnt = n > 0 ? drops[0].count : 0;
        const int wantId = expect ? idOf(expect) : -1;
        bool ok = false;
        if (!expect) ok = (n == 0);
        else ok = (n > 0 && item == wantId && cnt >= lo && cnt <= hi);
        Glog("[mining] selfcheck %-13s head=%d -> item=%d count=%d (expect %s[%d] %d..%d) %s\n",
             vanilla, (int)head, item, cnt, expect ? expect : "none", wantId, lo, hi,
             ok ? "OK" : "FAIL");
    };
    verify("stone", false, false, 0.0f, "cobblestone", 1, 1);
    verify("grass_block", false, false, 0.0f, "dirt", 1, 1);
    verify("diamond_ore", false, false, 0.0f, "diamond", 1, 1);
    verify("redstone_ore", false, false, 0.0f, "redstone", 4, 5);
    verify("clay", false, false, 0.0f, "clay_ball", 4, 4);
    verify("sea_lantern", false, false, 0.0f, "prismarine_crystals", 2, 3);
    verify("red_bed", true, false, 0.0f, "red_bed", 1, 1);
    verify("red_bed", false, false, 0.0f, nullptr, 0, 0);
    verify("blue_ice", false, false, 0.0f, nullptr, 0, 0);
    verify("tnt", false, false, 0.0f, "tnt", 1, 1);
    verify("torch", false, false, 0.0f, "torch", 1, 1);

    Glog("[mining] spot ranges block survival=%.2f creative=%.2f entity survival=%.2f creative=%.2f (26.1 vanilla)\n",
         kBlockInteractionRange, kCreativeBlockInteractionRange, kEntityInteractionRange, kCreativeEntityInteractionRange);
    const mc::BlockProps* stone = mc::BlockByVanilla("stone");
    const mc::BlockProps* obsidian = mc::BlockByVanilla("obsidian");
    const mc::ItemProps* wp = mc::ItemByVanilla("wooden_pickaxe");
    const mc::ItemProps* sp = mc::ItemByVanilla("stone_pickaxe");
    const mc::ItemProps* ip = mc::ItemByVanilla("iron_pickaxe");
    const mc::ItemProps* dp = mc::ItemByVanilla("diamond_pickaxe");
    Glog("[mining] spot stone(hard=%.2f req=%d mask=%d tier=%d) obsidian(hard=%.2f req=%d tier=%d)\n",
         stone ? stone->hardness : -1.0f, stone ? (int)stone->requiresCorrectTool : -1,
         stone ? (int)stone->toolMask : -1, stone ? (int)stone->toolTierReq : -1,
         obsidian ? obsidian->hardness : -1.0f, obsidian ? (int)obsidian->requiresCorrectTool : -1,
         obsidian ? (int)obsidian->toolTierReq : -1);
    if (stone) {
        const float sh = stone->hardness;
        const float hand = 1.0f / sh / 100.0f;
        const float wood = (wp ? wp->toolSpeed : 1.0f) / sh / 30.0f;
        const float stn = (sp ? sp->toolSpeed : 1.0f) / sh / 30.0f;
        const float irn = (ip ? ip->toolSpeed : 1.0f) / sh / 30.0f;
        const float dia = (dp ? dp->toolSpeed : 1.0f) / sh / 30.0f;
        Glog("[mining] spot stone ticks: hand=%.0f wood=%.1f stone=%.1f iron=%.1f diamond=%.1f\n",
             hand > 0 ? 1.0f / hand : -1.0f, wood > 0 ? 1.0f / wood : -1.0f,
             stn > 0 ? 1.0f / stn : -1.0f, irn > 0 ? 1.0f / irn : -1.0f,
             dia > 0 ? 1.0f / dia : -1.0f);
    }
}

}   
