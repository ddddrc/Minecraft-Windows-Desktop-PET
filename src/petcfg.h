










#pragma once
#include <string>

namespace petcfg {
constexpr int PET_MAX = 4;   

std::wstring AppDataWinCraft();          
std::wstring SettingsPath();             
std::string  SettingsPathA();
std::wstring PetDir(int id);             
std::string  PetDirA(int id);
std::wstring ConfigPath(int id);         
std::string  ConfigPathA(int id);
std::wstring ChatDir(int id);            
std::string  ChatDirA(int id);
std::wstring SessionsDir(int id);        
std::string  SessionsDirA(int id);
void EnsurePetDirs(int id);              
bool PetConfigExists(int id);
void WriteDefaultPetConfig(int id, const std::wstring& defaultName, bool active);
void SetActive(int id, bool active);     
bool IsActive(int id);                   
void MigrateLegacy();                    
}
