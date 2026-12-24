










#pragma once
#include <windows.h>
#include <string>
#include <utility>
#include <vector>
#include "overlay.h"            

struct IUIAutomationElement;    

namespace uia {


struct QReq {
    HWND   req;                 
    wchar_t exe[128];           
    wchar_t title[128];         
};

bool Init();                    

HWND FindWindowForUiA(const wchar_t* exe, const wchar_t* title);
std::string Dump(HWND hwnd);    


IUIAutomationElement* FindElement(HWND hwnd, const char* rid, const char* hint, std::wstring& err);

bool ElementRect(IUIAutomationElement* el, RECT* rc);



bool DumpBoxes(HWND hwnd, std::vector<overlay::Box>& out);


bool Occluded(HWND target, const RECT& rc);

bool DesktopOccluded(const RECT& rc);


HWND Occluder(const RECT& rc, HWND exclude = nullptr);



bool FindCoveringBlock(const RECT& rc, bool inclBg, int* col, int* row, int* deep);
bool BlockAtRect(const RECT& rc, bool inclBg);   



bool ActOn(HWND hwnd, IUIAutomationElement* el, const char* action,
           const wchar_t* value, std::wstring& err);

bool Act(HWND hwnd, const char* rid, const char* action,
         const wchar_t* value, const char* hint, std::wstring& err);
std::string LastResult();       

}  
