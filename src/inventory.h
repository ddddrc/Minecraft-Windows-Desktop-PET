




















#pragma once
#include <algorithm>
#include "registry.h"


struct ItemStack {
    int item = -1;    
    int count = 0;    
    int damage = 0;   

    
    bool isEmpty() const { return item < 0 || count <= 0; }
    void clear() { item = -1; count = 0; damage = 0; }
    
    int maxStack() const { return item < 0 ? 0 : mc::MaxStackSize(item); }
    
    bool isStackable() const { return maxStack() > 1 && !isDamaged(); }
    
    int maxDamage() const {
        if (item < 0) return 0;
        const mc::ItemProps* p = mc::ItemById(item);
        return p ? p->maxDamage : 0;
    }
    
    bool isDamaged() const { return maxDamage() > 0 && damage > 0; }
};


struct PlayerInventory {
    ItemStack slots[36];   
    ItemStack craft[4];    
    ItemStack result;      
    ItemStack craft3[9];   
    ItemStack result3;     
    ItemStack carried;     
    void clearAll() {
        for (auto& s : slots) s.clear();
        for (auto& s : craft) s.clear();
        result.clear();
        for (auto& s : craft3) s.clear();
        result3.clear();
        carried.clear();
    }
};


enum class ContainerInput : int {
    Pickup = 0,
    QuickMove = 1,
    Swap = 2,
    Clone = 3,
    Throw = 4,
    QuickCraft = 5,
    PickupAll = 6,
};


struct InvMenuSlotPos {
    int menuSlot;   
    int x, y;       
};

struct Pet;


ItemStack MakeItemStack(int item, int count, int damage = 0);   
bool SameItemStack(const ItemStack& a, const ItemStack& b);     
bool SameItemSameComponents(const ItemStack& a, const ItemStack& b);   
ItemStack SplitStack(ItemStack& s, int amount);                 
void ShrinkStack(ItemStack& s, int amount);                     
void GrowStack(ItemStack& s, int amount);                       






int InvMenuSlotPositions(const Pet& pt, InvMenuSlotPos* out, int cap);

ItemStack* InvMenuStack(Pet& pt, int menuSlot);
int InvMenuSlotMaxStack(Pet& pt, int menuSlot, const ItemStack& stack);   
bool InvMenuMayPlace(Pet& pt, int menuSlot, const ItemStack& stack);      




void InvMenuClick(Pet& pt, int slotIndex, int button, ContainerInput input);
void InvQuickMove(Pet& pt, int slotIndex);                      
void InvSetMenuStack(Pet& pt, int slotIndex, const ItemStack& stack);   




bool InvAddItem(Pet& pt, ItemStack& stack);

void InvPlaceBackOrDrop(Pet& pt, ItemStack& stack);
int  InvCountItem(const Pet& pt, int item);                     
int  InvFindItemSlot(const Pet& pt, int item, bool hotbarOnly = false, int sel = -1);   


void InvUpdateCraftResult(Pet& pt);                             
void InvConsumeCraftForResult(Pet& pt);                         
void InvReleaseMenu(Pet& pt);                                   
