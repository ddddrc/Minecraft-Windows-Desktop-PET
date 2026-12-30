



#pragma once
#include <vector>
#include "inventory.h"

struct Pet;

namespace menu {


void OpenInventory(Pet& pt);
bool OpenCraftingTable(Pet& pt);                       
bool OpenFurnace(Pet& pt, int band, int col, int row); 
bool OpenChest(Pet& pt, int band, int col, int row);   
void Close(Pet& pt);                                   



bool AiCraft(Pet& pt, int resultItem, int wantCount, int* craftedOut = nullptr, int* craftsOut = nullptr);


bool AiFurnaceNear(Pet& pt, int& band, int& col, int& row);
bool AiFurnaceDeposit(Pet& pt, int slot, int itemId, int count, int* movedOut = nullptr);
bool AiFurnaceTake(Pet& pt, int slot, int* takenOut = nullptr);



struct UiCraftStep {
    int menuSlot = 0;          
    int itemId = -1;           
    bool takeResult = false;
};

bool CanCraftAt(Pet& pt, int uiKind, int resultItem, int wantCount);

bool BuildUiCraftPlan(Pet& pt, int resultItem, int wantCount, std::vector<UiCraftStep>& steps,
                      int* totalOutput = nullptr);

bool ApplyUiCraftStep(Pet& pt, const UiCraftStep& step, int* producedOut = nullptr);

int MoveInventoryToMenu(Pet& pt, int menuSlot, int itemId, int count);
int TakeMenuSlotToInventory(Pet& pt, int menuSlot, int count = 64);

}   
