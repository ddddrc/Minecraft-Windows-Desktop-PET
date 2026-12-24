




#pragma once
#include <windows.h>
#include <string>
#include <utility>
#include <vector>

namespace overlay {



struct Box {
    RECT rc;
    std::wstring label;
    bool occ = false;
};

bool On();                     
void Toggle(bool on);          
void SetUiA(HWND hwnd, const std::vector<Box>& boxes);  
                               
void SetUiAWindow(HWND hwnd);  
void SetAct(const RECT* rc);   
void Tick();                   

}  
