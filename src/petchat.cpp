








#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "llm.h"
#include "chatcore.h"
#include "petcfg.h"




static void OutUtf8(const char* s) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (!s || !*s) return;
    if (GetConsoleMode(h, &mode)) {
        std::wstring w = llm::Utf8ToWide(s);
        for (size_t p = 0; p < w.size(); p += 4000) {
            DWORD wr = 0;
            size_t n = w.size() - p < 4000 ? w.size() - p : 4000;
            WriteConsoleW(h, w.c_str() + p, (DWORD)n, &wr, nullptr);
        }
        return;
    }
    DWORD wr = 0;
    WriteFile(h, s, (DWORD)strlen(s), &wr, nullptr);
}




static std::string InLineUtf8(bool& eof) {
    eof = false;
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) {
        std::wstring w;
        wchar_t wbuf[1024];
        DWORD rd = 0;
        for (;;) {
            if (!ReadConsoleW(h, wbuf, 1024, &rd, nullptr)) { eof = true; break; }
            w.append(wbuf, rd);
            if (!w.empty() && (w.back() == L'\n' || w.back() == L'\r')) break;   
            if (rd < 1024) { if (rd == 0) eof = true; break; }                   
        }
        while (!w.empty() && (w.back() == L'\n' || w.back() == L'\r')) w.pop_back();
        return llm::WideToUtf8(w);
    }
    std::string line;
    char chunk[4096];
    for (;;) {
        if (!fgets(chunk, sizeof chunk, stdin)) { eof = true; break; }
        line += chunk;
        size_t cn = strlen(chunk);
        if (cn && (chunk[cn - 1] == '\n' || chunk[cn - 1] == '\r')) break;       
        if (cn < sizeof chunk - 1) break;                                        
    }
    return line;
}


static void ChatDisplay(chatcore::Kind k, const char* s) {
    if (k == chatcore::Kind::Reply)
        OutUtf8((std::string("  [LLM]\n  ") + s + "\n").c_str());
    else
        OutUtf8((std::string("  ") + s + "\n").c_str());
}




int main() {
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
    petcfg::MigrateLegacy();                         
    int petId = 1;
    int argc = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i + 1 < argc; ++i)
            if (!_wcsicmp(argv[i], L"-pet") || !_wcsicmp(argv[i], L"--pet")) petId = _wtoi(argv[i + 1]);
        LocalFree(argv);
    }
    if (petId < 1) petId = 1;
    if (petId > petcfg::PET_MAX) petId = petcfg::PET_MAX;
    chatcore::SetPet(petId);
    chatcore::Init();
    wchar_t nmW[128] = L"";
    GetPrivateProfileStringW(L"pet", L"name", L"Steve", nmW, 128, petcfg::ConfigPath(petId).c_str());
    std::string who = llm::WideToUtf8(nmW);
    if (who.empty()) who = "Steve";   
    if (!llm::HaveKey())
        OutUtf8(("PET Chat (规则模式, " + who + ") —— 未配置 API key。"
                 "接入 DeepSeek：%APPDATA%\\WinCraft\\pets\\" + std::to_string(petId) + "\\config.ini 里 [chat] apikey=sk-xxx"
                 "（petctl 面板也可设置），或环境变量 DEEPSEEK_API_KEY。\n").c_str());
    else
        OutUtf8((std::string("PET Chat (LLM: ") + llm::Model() + " @ " + llm::Base() + ", " + who + ") —— 对话模式，exit 退出\n").c_str());
    OutUtf8((std::string("设定/记忆：") + llm::ChatDir() + "\\ （记住X / 忘掉X / 看看记忆 / 设定X / 设定 / 新会话 / 切换宠物 N）\n").c_str());
    OutUtf8("试试：打开记事本 / 过来 / 挥手 / 自由聊天；启动参数 -pet N 指定目标\n");
    for (;;) {
        OutUtf8("> ");
        bool eof = false;
        std::string line = InLineUtf8(eof);          
        if (eof && line.empty()) break;
        size_t n = line.size();
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) --n;
        line.resize(n);
        if (!n) continue;
        if (!_stricmp(line.c_str(), "exit") || !_stricmp(line.c_str(), "quit") || !_stricmp(line.c_str(), "退出")) break;
        chatcore::NotifyUserChat(line);              
        chatcore::Turn(line, ChatDisplay);           
    }
    return 0;
}
