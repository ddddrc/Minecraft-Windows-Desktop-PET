
#pragma once
#include <string>

namespace mcfiles {


bool LocateSubdir(const std::wstring& relativeSub, std::wstring& resolvedDir);


bool ReadDataText(const std::wstring& relativeSub, const std::string& leaf, std::string& out);


bool ReadTextFile(const std::wstring& fullPath, std::string& out);

}   
