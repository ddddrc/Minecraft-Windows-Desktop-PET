








#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "inventory.h"

namespace recipe {

enum class Kind : uint8_t {
    Shaped = 0,      
    Shapeless = 1,   
    Smelting = 2,    
};


struct Ingredient {
    std::vector<int> items;   

    bool isEmpty() const { return items.empty(); }
    
    bool matches(const ItemStack& st) const;
    bool sameAs(const Ingredient& o) const { return items == o.items; }
};

struct Recipe {
    Kind kind = Kind::Shaped;
    std::string name;                 
    
    int width = 0, height = 0;
    std::vector<Ingredient> grid;     
    bool symmetrical = false;         
    
    std::vector<Ingredient> ingredients;
    
    Ingredient input;
    int cookingTime = 200;            
    float experience = 0.0f;          
    
    int resultItem = -1;              
    int resultCount = 1;

    
    bool fits2x2() const;
    int ingredientCount() const;      
};


void Init();
int Count();
const std::vector<Recipe>& All();
bool SelfCheckOk();




const Recipe* FindCrafting(const ItemStack* grid, int w, int h);

const Recipe* FindSmelting(const ItemStack& input);

std::vector<const Recipe*> FindByResult(int itemId);

}   
