
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <string>
#include "petcfg.h"

namespace petcfg {

static void EnsureDirW(const std::wstring& dir) {
    if (dir.empty()) return;
    if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos && pos > 2) EnsureDirW(dir.substr(0, pos));
    CreateDirectoryW(dir.c_str(), nullptr);
}

std::wstring AppDataWinCraft() {
    wchar_t buf[MAX_PATH] = L"";
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) buf[0] = L'\0';
    }
    return std::wstring(buf) + L"\\WinCraft";
}
static std::string Narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring SettingsPath() { return AppDataWinCraft() + L"\\settings.ini"; }
std::string  SettingsPathA() { return Narrow(SettingsPath()); }
std::wstring PetDir(int id) {
    wchar_t b[32]; swprintf_s(b, L"%d", id);
    return AppDataWinCraft() + L"\\pets\\" + b;
}
std::string PetDirA(int id) { return Narrow(PetDir(id)); }
std::wstring ConfigPath(int id) { return PetDir(id) + L"\\config.ini"; }
std::string ConfigPathA(int id) { return Narrow(ConfigPath(id)); }
std::wstring ChatDir(int id) { return PetDir(id) + L"\\chat"; }
std::string ChatDirA(int id) { return Narrow(ChatDir(id)); }
std::wstring SessionsDir(int id) { return ChatDir(id) + L"\\sessions"; }
std::string SessionsDirA(int id) { return Narrow(SessionsDir(id)); }

void EnsurePetDirs(int id) {
    if (id < 1) id = 1;
    EnsureDirW(SessionsDir(id));
}

bool PetConfigExists(int id) {
    std::wstring p = ConfigPath(id);
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void WriteDefaultPetConfig(int id, const std::wstring& defaultName, bool active) {
    EnsurePetDirs(id);
    std::wstring p = ConfigPath(id);
    if (!PetConfigExists(id)) {
        WritePrivateProfileStringW(L"pet", L"name", defaultName.c_str(), p.c_str());
        WritePrivateProfileStringW(L"pet", L"active", active ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"pet", L"cape", L"0", p.c_str());
        WritePrivateProfileStringW(L"pet", L"capeOF", L"1", p.c_str());
        WritePrivateProfileStringW(L"pet", L"tagScale", L"1.0", p.c_str());
        WritePrivateProfileStringW(L"pet", L"hitbox", L"0", p.c_str());
        WritePrivateProfileStringW(L"pet", L"grab", L"1", p.c_str());
        WritePrivateProfileStringW(L"pet", L"pinTop", L"0", p.c_str());
        WritePrivateProfileStringW(L"pet", L"rbtnGlobal", L"0", p.c_str());
        WritePrivateProfileStringW(L"chat", L"thinking", L"0", p.c_str());
        WritePrivateProfileStringW(L"ai", L"mode", L"0", p.c_str());
        WritePrivateProfileStringW(L"ai", L"interval", L"60", p.c_str());
        WritePrivateProfileStringW(L"social", L"enable", L"1", p.c_str());
        WritePrivateProfileStringW(L"social", L"approach", L"1", p.c_str());
        WritePrivateProfileStringW(L"social", L"need", L"1", p.c_str());
        WritePrivateProfileStringW(L"social", L"events", L"1", p.c_str());
        WritePrivateProfileStringW(L"social", L"emote", L"1", p.c_str());
        WritePrivateProfileStringW(L"social", L"maxDepth", L"2", p.c_str());
        WritePrivateProfileStringW(L"social", L"range", L"16", p.c_str());
    } else if (active) {
        WritePrivateProfileStringW(L"pet", L"active", L"1", p.c_str());
    }
}

void SetActive(int id, bool active) {
    EnsurePetDirs(id);
    WritePrivateProfileStringW(L"pet", L"active", active ? L"1" : L"0", ConfigPath(id).c_str());
}

bool IsActive(int id) {
    return GetPrivateProfileIntW(L"pet", L"active", 0, ConfigPath(id).c_str()) != 0;
}


static void MoveTreeContents(const std::wstring& src, const std::wstring& dst) {
    EnsureDirW(dst);
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        std::wstring s = src + L"\\" + fd.cFileName;
        std::wstring d = dst + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            MoveTreeContents(s, d);
            RemoveDirectoryW(s.c_str());
        } else {
            if (!MoveFileExW(s.c_str(), d.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                if (CopyFileW(s.c_str(), d.c_str(), FALSE)) DeleteFileW(s.c_str());
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void MigrateLegacy() {
    std::wstring wc = AppDataWinCraft();
    std::wstring oldIni = SettingsPath();
    if (PetConfigExists(1)) return;                                   
    if (GetFileAttributesW(oldIni.c_str()) == INVALID_FILE_ATTRIBUTES) return;   

    EnsurePetDirs(1);
    std::wstring p1 = ConfigPath(1);

    
    std::string oldIniA(oldIni.begin(), oldIni.end());
    std::string p1A(p1.begin(), p1.end());
    auto CopyW = [&](const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
        wchar_t buf[2048] = L"";
        GetPrivateProfileStringW(sec, key, def, buf, 2048, oldIni.c_str());
        WritePrivateProfileStringW(sec, key, buf, p1.c_str());
    };
    auto CopyA = [&](const char* sec, const char* key, const char* def) {
        char buf[4096] = "";
        GetPrivateProfileStringA(sec, key, def, buf, 4096, oldIniA.c_str());
        WritePrivateProfileStringA(sec, key, buf, p1A.c_str());
    };
    CopyW(L"pet", L"name", L"Steve");
    CopyW(L"pet", L"cape", L"0");
    CopyW(L"pet", L"capeOF", L"1");
    CopyW(L"pet", L"tagScale", L"1.0");
    CopyW(L"pet", L"hitbox", L"0");
    CopyW(L"pet", L"grab", L"1");
    CopyW(L"pet", L"pinTop", L"0");
    CopyW(L"pet", L"rbtnGlobal", L"0");
    WritePrivateProfileStringW(L"pet", L"active", L"1", p1.c_str());
    CopyA("chat", "base", "");
    CopyA("chat", "model", "");
    CopyA("chat", "apikey", "");
    CopyA("chat", "thinking", "0");
    CopyA("chat", "agent", "0");
    CopyA("ai", "mode", "0");
    CopyA("ai", "interval", "60");

    
    std::wstring oldChat = wc + L"\\chat";
    if (GetFileAttributesW(oldChat.c_str()) != INVALID_FILE_ATTRIBUTES) {
        MoveTreeContents(oldChat, ChatDir(1));
        RemoveDirectoryW(oldChat.c_str());
    }

    
    static const wchar_t* kPetKeys[] = { L"name", L"cape", L"capeOF", L"tagScale", L"hitbox", L"grab", L"pinTop", L"rbtnGlobal" };
    for (const wchar_t* k : kPetKeys) WritePrivateProfileStringW(L"pet", k, nullptr, oldIni.c_str());
    WritePrivateProfileStringW(L"chat", nullptr, nullptr, oldIni.c_str());
    WritePrivateProfileStringW(L"ai", nullptr, nullptr, oldIni.c_str());
}

}
