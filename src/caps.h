


#pragma once
#include <string>


struct DeskIconInfo {
    wchar_t label[96];          
    wchar_t path[260];          
    bool virt;                  
    float scx, scy, scw, sch;   
    float wx, wy, w, h;         
};
using DeskIconQuery = bool (*)(const wchar_t* labelLower, DeskIconInfo* out);




using PillarStepFn  = int (*)(int col, int row, int deep);  
using PillarClearFn = void (*)(int col, int rows);          
using PillarPopFn   = int (*)(int col, int row, int deep);  

struct PetCaps {
    
    int  (*blockAt)(int col, int row, int deep);       
    bool (*canPlace)(int col, int row, int deep);      
    int  (*placeAt)(int col, int row, int deep);       
    bool (*breakAt)(int col, int row, bool isBg);      
    int  (*petCol)();                                  
    int  (*pickSlot)();                                
    
    DeskIconQuery  deskIconQuery;                      
    std::string (*deskListUtf8)();                     
    
    PillarStepFn   pillarStep;
    PillarClearFn  pillarClear;
    PillarPopFn    pillarPop;                          
    
    
    bool (*bedFind)(int* headCol, int* headRow, int* deep);
    
    
    
    int  (*placeBed)(int col, int row, int deep, int facing);
    
    int  (*resolveItem)(const wchar_t* name);              
    int  (*aiCraft)(int itemId, int wantCount, int* craftedOut, int* craftsOut); 
    int  (*smeltBegin)(int itemId, int wantCount);         
    int  (*smeltPoll)();                                   
    void (*smeltCancel)();                                 
    int  (*aiEat)(int itemId);                             
    int  (*aiUseBlock)(int kind);                          
};
extern PetCaps g_caps;   
