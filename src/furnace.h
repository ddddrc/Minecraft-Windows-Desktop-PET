










#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "inventory.h"

struct Pet;

namespace furnace {

struct Ref {
    int band = 0;   
    int col = 0;
    int row = 0;
};
inline bool operator==(const Ref& a, const Ref& b) {
    return a.band == b.band && a.col == b.col && a.row == b.row;
}


struct State {
    ItemStack items[3];   
    int fuelLeft = 0;     
    int fuelSpan = 0;     
    int cookDone = 0;     
    int cookSpan = 0;     
    bool aiSlow = false;  
};

uint64_t MakeKey(int band, int col, int row);
void DecodeKey(uint64_t key, int& band, int& col, int& row);


bool IsFuelItem(const ItemStack& st);                       
bool IsFuelId(int itemId);
bool CanSmelt(const ItemStack& input);                      
int  BurnDuration(const ItemStack& fuel);                   
int  TotalCookTime(const ItemStack& input);                 
bool CanPlaceItem(int slot, const ItemStack& stack);        


State* Find(int band, int col, int row);
State& GetOrCreate(int band, int col, int row);
bool IsLitAt(int band, int col, int row);
void SetSlot(const Ref& r, int slot, const ItemStack& stack);   
void NotifyInputChanged(const Ref& r, const ItemStack& oldStack); 
void Tick20();                                              
void ResetAll();
void ClearBand(int band);
void EnsureAll();                                           
void OnBlockBroken(int band, int col, int row, bool dropItems);  
bool FindNearby(const Pet& pt, Ref& out);                   
void SetAiSlow(const Ref& r, bool slow);                    


int InsertFromInventory(Pet& pt, const Ref& r, int slot, int itemId, int count);   
int TakeSlotToInventory(Pet& pt, const Ref& r, int slot, int* takenOut = nullptr); 


const std::unordered_map<uint64_t, State>& All();
std::string DebugInfo();

}   
