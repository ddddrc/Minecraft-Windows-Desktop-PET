
#pragma once
#include <string>

namespace camp {


void SetNeed(int slot, const std::wstring& text);
void ClearNeed(int slot);

const wchar_t* ItemZh(int itemId);                     
std::wstring Describe();                               

}   
