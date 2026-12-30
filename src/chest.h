









#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "inventory.h"

struct Pet;

namespace chest {

constexpr int kChestBlock = 134;
constexpr int kSlots = 27;

struct State {
    ItemStack items[kSlots];
    float openness = 0.0f;       
    float prevOpenness = 0.0f;
    bool shouldOpen = false;     
    int openers = 0;             
};

struct Ref {
    int band = 0;
    int col = 0;
    int row = 0;
};
inline bool operator==(const Ref& a, const Ref& b) {
    return a.band == b.band && a.col == b.col && a.row == b.row;
}


struct Pair {
    Ref first{};
    Ref second{};
    State* s1 = nullptr;
    State* s2 = nullptr;
    bool two = false;
    int slotCount() const { return two ? kSlots * 2 : kSlots; }
};

uint64_t MakeKey(int band, int col, int row);
void DecodeKey(uint64_t key, int& band, int& col, int& row);

bool IsChestBlockAt(int band, int col, int row);
State* Find(int band, int col, int row);
State& GetOrCreate(int band, int col, int row);
Pair ResolvePair(int band, int col, int row);
int SlotCountAt(int band, int col, int row);
ItemStack* SlotPtr(int band, int col, int row, int index);

void Tick20();
void ResetAll();
void ClearBand(int band);
void EnsureAll();


void OpenAt(int band, int col, int row);
void CloseAt(int band, int col, int row);
void CloseAllOpened();


float RenderOpen(int band, int col, int row);

void OnBlockBroken(int band, int col, int row, bool dropItems);


int CountItem(int itemId);
bool WithdrawToPet(Pet& pt, int itemId, int count = 1);
bool IsEmptyAll();
std::wstring Describe();


void SaveRows(std::vector<std::string>& rows);
bool LoadRow(const std::string& row);

}   
