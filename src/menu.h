



#pragma once
#include "inventory.h"

struct Pet;

namespace menu {


void OpenInventory(Pet& pt);
bool OpenCraftingTable(Pet& pt);                       
bool OpenFurnace(Pet& pt, int band, int col, int row); 
void Close(Pet& pt);                                   



bool AiCraft(Pet& pt, int resultItem, int wantCount, int* craftedOut = nullptr, int* craftsOut = nullptr);


bool AiFurnaceNear(Pet& pt, int& band, int& col, int& row);
bool AiFurnaceDeposit(Pet& pt, int slot, int itemId, int count, int* movedOut = nullptr);
bool AiFurnaceTake(Pet& pt, int slot, int* takenOut = nullptr);

}   
