

#include "registry.h"
#include "mc_registry_data.h"
#include "log.h"
#include <algorithm>
#include <string>
#include <vector>

namespace mc {
namespace {

struct Catalog {
    bool healthy = true;
    int newItemRows = 0;
    std::vector<const BlockProps*> blockById;
    std::vector<const ItemProps*> itemById;
    
    std::vector<std::pair<std::string, const BlockProps*>> blockByName;
    std::vector<std::pair<std::string, const ItemProps*>> itemByName;
};

const Catalog& BuildCatalog() {
    static const Catalog cat = [] {
        Catalog c;
        int maxBlockId = 0;
        int maxItemId = 0;
        for (const auto& b : mcdata::kBlocks) maxBlockId = std::max(maxBlockId, b.id);
        for (const auto& it : mcdata::kItems) maxItemId = std::max(maxItemId, it.id);
        c.blockById.assign((size_t)maxBlockId + 1, nullptr);
        c.itemById.assign((size_t)maxItemId + 1, nullptr);
        c.blockByName.reserve(mcdata::kBlockCount);
        c.itemByName.reserve(mcdata::kItemCount);

        for (const BlockProps& b : mcdata::kBlocks) {
            if (b.id < 0 || b.id > maxBlockId) { c.healthy = false; continue; }
            if (c.blockById[(size_t)b.id]) {
                Glog("[registry] ERROR duplicate block id=%d (%s)\n", b.id, b.vanilla);
                c.healthy = false;
            }
            if (!b.vanilla || !b.vanilla[0]) {
                Glog("[registry] ERROR block id=%d has empty vanilla name\n", b.id);
                c.healthy = false;
            }
            c.blockById[(size_t)b.id] = &b;
            if (b.vanilla && b.vanilla[0]) c.blockByName.emplace_back(b.vanilla, &b);
        }
        for (const ItemProps& it : mcdata::kItems) {
            if (it.id < 0 || it.id > maxItemId) { c.healthy = false; continue; }
            if (c.itemById[(size_t)it.id]) {
                Glog("[registry] ERROR duplicate item id=%d (%s)\n", it.id, it.vanilla);
                c.healthy = false;
            }
            if (it.maxStack == 0) {
                Glog("[registry] ERROR item id=%d (%s) maxStack=0\n", it.id, it.vanilla);
                c.healthy = false;
            }
            c.itemById[(size_t)it.id] = &it;
            if (it.vanilla && it.vanilla[0]) c.itemByName.emplace_back(it.vanilla, &it);
            if (it.id >= MC_ITEM_BASE_NEW) ++c.newItemRows;
        }
        std::sort(c.blockByName.begin(), c.blockByName.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        std::sort(c.itemByName.begin(), c.itemByName.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });

        
        for (const BlockProps& b : mcdata::kBlocks) {
            if (b.id == 132) continue;
            bool hasItem = b.id >= 0 && b.id < (int)c.itemById.size() && c.itemById[(size_t)b.id];
            if (!hasItem) {
                Glog("[registry] ERROR block id=%d (%s) missing block item row\n", b.id, b.vanilla);
                c.healthy = false;
            }
        }
        return c;
    }();
    return cat;
}

const BlockProps* LookupBlockName(const Catalog& c, const char* name) {
    if (!name) return nullptr;
    auto it = std::lower_bound(c.blockByName.begin(), c.blockByName.end(), name,
                               [](const auto& row, const char* key) { return row.first < key; });
    if (it == c.blockByName.end() || it->first != name) return nullptr;
    return it->second;
}

const ItemProps* LookupItemName(const Catalog& c, const char* name) {
    if (!name) return nullptr;
    auto it = std::lower_bound(c.itemByName.begin(), c.itemByName.end(), name,
                               [](const auto& row, const char* key) { return row.first < key; });
    if (it == c.itemByName.end() || it->first != name) return nullptr;
    return it->second;
}

}   

void McRegistryInit() {
    const Catalog& c = BuildCatalog();
    Glog("[registry] S0 blocks=%d items=%d newItems=%d selfcheck=%s\n",
         mcdata::kBlockCount, mcdata::kItemCount, c.newItemRows, c.healthy ? "OK" : "FAIL");
    const BlockProps* stone = BlockByVanilla("stone");
    const BlockProps* table = BlockByVanilla("crafting_table");
    const BlockProps* furnace = BlockByVanilla("furnace");
    const BlockProps* sand = BlockByVanilla("sand");
    const BlockProps* torch = BlockByVanilla("torch");
    Glog("[registry] spot: stone(%.2f,req=%d,tool=%d,tier=%d) table(use=%d) furnace(light=%d,lit=%d) sand(grav=%d) torch(light=%d)\n",
         stone ? stone->hardness : -99.0f, stone ? (int)stone->requiresCorrectTool : -1,
         stone ? (int)stone->toolMask : -1, stone ? (int)stone->toolTierReq : -1,
         table ? (int)table->use : -1,
         furnace ? (int)furnace->lightEmit : -1, furnace ? (int)furnace->lightLitOnly : -1,
         sand ? (int)sand->gravity : -1, torch ? (int)torch->lightEmit : -1);
}

bool SelfCheckOk() { return BuildCatalog().healthy; }

const BlockProps* BlockById(int petBlockId) {
    const Catalog& c = BuildCatalog();
    if (petBlockId < 0 || petBlockId >= (int)c.blockById.size()) return nullptr;
    return c.blockById[(size_t)petBlockId];
}

const BlockProps* BlockByVanilla(const char* name) { return LookupBlockName(BuildCatalog(), name); }

const ItemProps* ItemById(int petItemId) {
    const Catalog& c = BuildCatalog();
    if (petItemId < 0 || petItemId >= (int)c.itemById.size()) return nullptr;
    return c.itemById[(size_t)petItemId];
}

const ItemProps* ItemByVanilla(const char* name) { return LookupItemName(BuildCatalog(), name); }

int ItemIdForBlock(int petBlockId) {
    if (petBlockId == 132) return -1;
    if (!BlockById(petBlockId)) return -1;
    return ItemById(petBlockId) ? petBlockId : -1;
}

int BlockIdForItem(int petItemId) {
    if (petItemId == 132) return -1;
    if (!ItemById(petItemId)) return -1;
    return BlockById(petItemId) ? petItemId : -1;
}

int MaxStackSize(int petItemId) {
    const ItemProps* p = ItemById(petItemId);
    return p ? (int)p->maxStack : 64;
}

int NewItemId(const char* vanilla) {
    const ItemProps* p = ItemByVanilla(vanilla);
    return (p && p->id >= MC_ITEM_BASE_NEW) ? p->id : -1;
}

bool ToolMatchesBlock(const ItemProps* tool, const BlockProps* block) {
    if (!tool || !block) return false;
    uint8_t maskBit = 0;
    if (tool->toolClass == ToolClass::Pickaxe) maskBit = 1u;
    else if (tool->toolClass == ToolClass::Axe) maskBit = 2u;
    else if (tool->toolClass == ToolClass::Shovel) maskBit = 4u;
    else if (tool->toolClass == ToolClass::Hoe) maskBit = 8u;
    else return false;
    return (block->toolMask & maskBit) != 0 && tool->toolTier >= block->toolTierReq;
}

}   
