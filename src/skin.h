#pragma once
#include <cstdint>
#include <vector>
#include <string>

struct Skin {
    std::vector<uint8_t> bgra; 
    int w = 64, h = 64;
    bool slim = false;         
    std::vector<uint8_t> capeBgra;     
    int capeW = 0, capeH = 0;
    std::vector<uint8_t> ofCapeBgra;   
    int ofCapeW = 0, ofCapeH = 0;
};


void SetSkinMcRoot(const std::wstring& root);   
bool ReadMcJarAssetShared(const wchar_t* root, const char* rel, std::vector<uint8_t>& out);   
Skin MakeDefaultSkin();


bool LoadSkinFromPngFile(const wchar_t* path, Skin& out);




void StartSkinFetch(const std::wstring& name);
bool TryTakeFetchedSkin(Skin& out);

void StartSkinFetchFor(int slot, const std::wstring& name);
bool TryTakeFetchedSkinFor(int slot, Skin& out);
