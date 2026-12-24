





#pragma once
#include <cstddef>
#include <string>

namespace skillmem {

void Load();                       

void Add(const std::wstring& app, const std::wstring& elem, const std::wstring& act,
         const std::wstring& note = L"");

std::wstring ForApp(const std::wstring& app, size_t maxLines);

}  
