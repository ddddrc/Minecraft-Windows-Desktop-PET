




































#pragma once
#include <cstdint>
#include <vector>
#include "registry.h"
#include "inventory.h"

struct Pet;

namespace mining {


constexpr double kBlockInteractionRange = 4.5;             
constexpr double kCreativeBlockInteractionRange = 5.0;     
constexpr double kEntityInteractionRange = 3.0;            
constexpr double kCreativeEntityInteractionRange = 5.0;    
constexpr float  kBlockBreakSpeed = 1.0f;         
constexpr float  kMiningEfficiency = 0.0f;        
constexpr float  kSubmergedMiningSpeed = 0.2f;    


double BlockInteractionRange(const Pet& pt);
double EntityInteractionRange(const Pet& pt);



bool InBlockInteractionRange(const Pet& pt, int col, int row, int deep, double buffer = 0.0);

bool InEntityInteractionRange(const Pet& pt,
                              double x0, double y0, double z0,
                              double x1, double y1, double z1,
                              double buffer = 0.0);



float ItemBreakSpeed(int itemId, const mc::BlockProps* block);

int   ToolWearPerBlock(int itemId);


bool ToolHarvestsBlock(const ItemStack& tool, const mc::BlockProps* block);

bool CorrectToolForHarvest(const mc::BlockProps* block, const ItemStack& tool);

float BreakSpeed(const Pet& pt, const mc::BlockProps* block, const ItemStack& tool,
                 bool eyeInWater = false);


float TickBreakProgress(const Pet& pt, const mc::BlockProps* block, const ItemStack& tool,
                        bool eyeInWater = false);



void ApplyToolWear(Pet& pt, int hotbarSlot, const mc::BlockProps* block);


struct MiningState {
    bool  active = false;    
    bool  ai = false;        
    int   col = 0, row = 0, deep = 0;
    int   blockId = -1;
    int   toolSlot = -1;     
    int   toolItem = -1;
    int   toolDamage = 0;
    float progress = 0.0f;   
    int   ticks = 0;         
    int   delay = 0;         
    int   lastQuartile = 0;  
    unsigned long long lastReqMs = 0;   
};


void ResetMining(Pet& pt);






int ManualMineTick20(Pet& pt, int col, int row, int deep, int blockId);



int AiMineRequest(Pet& pt, int col, int row, int deep, int blockId);


int AiMineTick20(Pet& pt);


struct LootDrop {
    int item = -1;     
    int count = 0;
};





int EvaluateBlockLoot(const char* vanilla, bool headPart, bool tntUnstable,
                      float explosionRadius, std::vector<LootDrop>& out);


void SelfCheck();

}   
