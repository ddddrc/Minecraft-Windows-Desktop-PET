
#include "mc_files.h"
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>

namespace mcfiles {

namespace {

std::wstring ExeFolder() {
    wchar_t buf[2048];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return L"";
    std::wstring full(buf, n);
    size_t slash = full.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : full.substr(0, slash + 1);
}

bool IsDir(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

}   

bool ReadTextFile(const std::wstring& fullPath, std::string& out) {
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, fullPath.c_str(), L"rb") != 0 || !fp) return false;
    std::fseek(fp, 0, SEEK_END);
    long len = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (len < 0 || len > 4 * 1024 * 1024) { std::fclose(fp); return false; }
    out.resize((size_t)len);
    size_t got = len > 0 ? std::fread(out.data(), 1, (size_t)len, fp) : 0;
    std::fclose(fp);
    out.resize(got);
    return true;
}

bool LocateSubdir(const std::wstring& relativeSub, std::wstring& resolvedDir) {
    const std::wstring base = ExeFolder();
    const std::wstring tail = L"data\\mc\\" + relativeSub;
    std::vector<std::wstring> tries;
    tries.reserve(4);
    tries.push_back(base + tail);
    tries.push_back(base + L"..\\..\\bin\\" + tail);
    tries.push_back(base + L"..\\bin\\" + tail);
    tries.push_back(L"bin\\" + tail);
    for (const auto& path : tries) {
        if (!path.empty() && IsDir(path)) { resolvedDir = path; return true; }
    }
    return false;
}

bool ReadDataText(const std::wstring& relativeSub, const std::string& leaf, std::string& out) {
    std::wstring dir;
    if (!LocateSubdir(relativeSub, dir)) return false;
    std::wstring wleaf(leaf.begin(), leaf.end());
    return ReadTextFile(dir + L"\\" + wleaf + L".json", out);
}

}   
