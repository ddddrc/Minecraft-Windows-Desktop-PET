


#pragma once
#include <cstdint>


enum class GameMode : uint8_t {
    Creative = 0,   
    Survival = 1,   
};


enum class ToolClass : uint8_t {
    None = 0,
    Pickaxe = 1,
    Axe = 2,
    Shovel = 3,
    Hoe = 4,
    Sword = 5,     
    Spear = 6,     
};


enum class BlockUse : uint8_t {
    None = 0,
    CraftingTable = 1,   
    Furnace = 2,         
    Chest = 3,           
};


constexpr int MC_BLOCK_TORCH = 133;


constexpr int MC_ITEM_BASE_NEW = 2000;

namespace mc {

struct BlockProps {
    int id;                    
    const char* vanilla;       
    float hardness;            
    float explosionRes;        
    bool requiresCorrectTool;  
    uint8_t lightEmit;         
    bool lightLitOnly;         
    bool gravity;              
    bool replaceable;          
    bool noCollision;          
    bool hasLootTable;         
    BlockUse use;              
    uint8_t toolMask;          
    uint8_t toolTierReq;       
};

struct ItemProps {
    int id;                    
    const char* vanilla;       
    uint8_t maxStack;          
    int maxDamage;             
    ToolClass toolClass;       
    uint8_t toolTier;          
    float toolSpeed;           
    float attackDamage;        
    uint8_t foodNutrition;     
    float foodSaturationMod;   
    bool foodAlwaysEat;        
    uint8_t consumeTicks;      
    int burnTicks;             
};


void McRegistryInit();
bool SelfCheckOk();

const BlockProps* BlockById(int petBlockId);
const BlockProps* BlockByVanilla(const char* name);
const ItemProps* ItemById(int petItemId);
const ItemProps* ItemByVanilla(const char* name);


int ItemIdForBlock(int petBlockId);
int BlockIdForItem(int petItemId);


int MaxStackSize(int petItemId);

int NewItemId(const char* vanilla);



bool ToolMatchesBlock(const ItemProps* tool, const BlockProps* block);

}   
