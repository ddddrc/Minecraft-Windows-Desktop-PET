



#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <objbase.h>          
#include <UIAutomation.h>
#pragma comment(lib, "UIAutomationCore.lib")
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <thread>
#include "brain.h"
#include "globals.h"
#include "caps.h"
#include "skill.h"
#include "skills_common.h"
#include "llm.h"
#include "log.h"

namespace {


struct FindCtx { const wchar_t* exe; const wchar_t* title; HWND found = nullptr; };
BOOL CALLBACK FbEnumProc(HWND h, LPARAM lp) {
    auto* c = (FindCtx*)lp;
    if (!IsWindowVisible(h) || (IsIconic(h) && false)) return TRUE;   
    int cloaked = 0;
    if (IsIconic(h) || FAILED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked)
        if (!IsIconic(h)) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (!wcsncmp(cls, L"PET_", 4) || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd"))
        return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (ph) {
        wchar_t path[MAX_PATH]{};
        DWORD sz = MAX_PATH;
        if (QueryFullProcessImageNameW(ph, 0, path, &sz)) {
            const wchar_t* base = wcsrchr(path, L'\\');
            base = base ? base + 1 : path;
            if (!_wcsicmp(base, c->exe)) c->found = h;         
        }
        CloseHandle(ph);
    }
    if (!c->found && c->title && c->title[0]) {                 
        wchar_t t[512]{};
        wchar_t tl[512]{}, exe2[512]{};
        GetWindowTextW(h, t, 512);
        wchar_t* p = tl; for (const wchar_t* q = t; *q && p < tl + 511; ++q) *p++ = (wchar_t)towlower(*q);
        p = exe2; for (const wchar_t* q = c->title; *q && p < exe2 + 511; ++q) *p++ = (wchar_t)towlower(*q);
        if (exe2[0] && wcsstr(tl, exe2)) c->found = h;
    }
    return c->found ? FALSE : TRUE;
}
HWND FbFindWindow(const wchar_t* exe, const wchar_t* title) {
    FindCtx c{ exe, title };
    EnumWindows(FbEnumProc, (LPARAM)&c);
    return c.found;
}


DWORD FbFindPid(const wchar_t* exe) {
    DWORD pid = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{ sizeof(pe) };
        if (Process32FirstW(snap, &pe)) {
            do {
                if (!_wcsicmp(pe.szExeFile, exe)) { pid = pe.th32ProcessID; break; }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return pid;
}


bool FbProcName(DWORD pid, wchar_t* out, DWORD cch) {
    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!ph) return false;
    DWORD sz = cch;
    bool ok = QueryFullProcessImageNameW(ph, 0, out, &sz) != FALSE;
    CloseHandle(ph);
    if (ok) {                                      
        const wchar_t* b = wcsrchr(out, L'\\');
        if (b) { b++; memmove(out, b, (wcslen(b) + 1) * sizeof(wchar_t)); }
    }
    return ok;
}






DWORD FbFindTargetPid(HWND win, const wchar_t* preferExe) {
    DWORD wpid = 0;
    GetWindowThreadProcessId(win, &wpid);
    wchar_t name[MAX_PATH]{};
    if (wpid && FbProcName(wpid, name, MAX_PATH) && !_wcsicmp(name, preferExe))
        return wpid;                               
    
    
    DWORD parentPid = 0, childPid = 0;
    FILETIME childT{};
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{ sizeof(pe) };
        if (Process32FirstW(snap, &pe)) {
            do {
                if (pe.th32ProcessID == wpid) parentPid = pe.th32ParentProcessID;
                if (!_wcsicmp(pe.szExeFile, preferExe) &&
                    pe.th32ParentProcessID == wpid) {
                    
                    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                    if (ph) {
                        FILETIME c, e, k, u;
                        if (GetProcessTimes(ph, &c, &e, &k, &u) &&
                            (childPid == 0 || CompareFileTime(&c, &childT) > 0)) {
                            childT = c; childPid = pe.th32ProcessID;
                        }
                        CloseHandle(ph);
                    }
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    if (childPid) return childPid;                 
    
    
    if (wpid && FbProcName(wpid, name, MAX_PATH) && !_wcsicmp(name, L"conhost.exe") && parentPid)
        return parentPid;
    
    DWORD pid = 0;
    FILETIME best{};
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{ sizeof(pe) };
        if (Process32FirstW(snap, &pe)) {
            do {
                if (!_wcsicmp(pe.szExeFile, preferExe)) {
                    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
                    if (ph) {
                        FILETIME c, e, k, u;
                        if (GetProcessTimes(ph, &c, &e, &k, &u) &&
                            (pid == 0 || CompareFileTime(&c, &best) > 0)) {
                            best = c; pid = pe.th32ProcessID;
                        }
                        CloseHandle(ph);
                    }
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return pid;
}



HWND FbFocusTarget(HWND win) {
    GUITHREADINFO gti{ sizeof(gti) };
    DWORD tid = GetWindowThreadProcessId(win, nullptr);
    if (GetGUIThreadInfo(tid, &gti) && gti.hwndFocus && IsWindow(gti.hwndFocus))
        return gti.hwndFocus;
    return win;
}





struct FbUia {
    IUIAutomation* au = nullptr;
    IUIAutomationElement* root = nullptr;
    IUIAutomationValuePattern* vp = nullptr;

    bool attach(HWND win) {
        detach();
        HRESULT hr = CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                      __uuidof(IUIAutomation), (void**)&au);
        if (FAILED(hr) || !au) return false;
        if (FAILED(au->ElementFromHandle(win, &root)) || !root) return false;
        
        
        
        
        bool focInWin = false, focContent = false;   
        IUIAutomationElement* foc = nullptr;
        if (SUCCEEDED(au->GetFocusedElement(&foc)) && foc) {
            UIA_HWND fw = nullptr;
            foc->get_CurrentNativeWindowHandle(&fw);
            if ((HWND)fw == win) {
                focInWin = true;
                int ct = 0;   
                if (SUCCEEDED(foc->get_CurrentControlType(&ct)))
                    focContent = ct == UIA_GroupControlTypeId || ct == UIA_DocumentControlTypeId;
                IUnknown* u2 = nullptr;
                if (SUCCEEDED(foc->GetCurrentPattern(UIA_ValuePatternId, &u2)) && u2) {
                    BOOL ro = TRUE;
                    ((IUIAutomationValuePattern*)u2)->get_CurrentIsReadOnly(&ro);
                    u2->Release();
                    if (!ro) target_ = foc;               
                }
            }
            if (target_ != foc) foc->Release();
        }
        
        
        
        if (!target_ && focInWin && focContent) return false;
        
        if (!target_) target_ = FindEdit(UIA_EditControlTypeId);
        if (!target_) target_ = FindEdit(UIA_DocumentControlTypeId);
        if (!target_) return false;
        hr = target_->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&vp));
        if (SUCCEEDED(hr) && vp) {
            
            BSTR nm = nullptr;
            if (SUCCEEDED(target_->get_CurrentName(&nm)) && nm) {
                char u[128]{};
                int n = WideCharToMultiByte(CP_UTF8, 0, nm, -1, u, 128, nullptr, nullptr);
                Glog("[brain] type uia target name='%s'\n", u);
                SysFreeString(nm);
            }
            BOOL ro = FALSE;
            if (SUCCEEDED(vp->get_CurrentIsReadOnly(&ro)))
                Glog("[brain] type uia readonly=%d\n", (int)ro);
            BSTR cur0 = nullptr;
            if (SUCCEEDED(vp->get_CurrentValue(&cur0)) && cur0)
                Glog("[brain] type uia old-len=%d\n", (int)wcslen(cur0));
            else Glog("[brain] type uia old=READ FAILED\n");
            SysFreeString(cur0);
            return ro == FALSE;
        }
        return false;
    }
    void detach() {
        if (vp) { vp->Release(); vp = nullptr; }
        if (target_) { target_->Release(); target_ = nullptr; }
        if (root) { root->Release(); root = nullptr; }
        if (au) { au->Release(); au = nullptr; }
    }
    
    bool appendText(const std::wstring& add) {
        if (!vp) return false;
        BSTR cur = nullptr;
        std::wstring old;
        if (SUCCEEDED(vp->get_CurrentValue(&cur)) && cur) { old = cur; SysFreeString(cur); }
        for (wchar_t c : add)
            if (c == L'\n') old += L"\r\n"; else old += c;
        BSTR nb = SysAllocStringLen(old.c_str(), (UINT)old.size());
        if (!nb) return false;
        HRESULT hr = vp->SetValue(nb);
        SysFreeString(nb);
        return SUCCEEDED(hr);
    }
private:
    IUIAutomationElement* target_ = nullptr;
    IUIAutomationElement* FindEdit(int ctlType) {
        VARIANT v; v.vt = VT_I4; v.lVal = ctlType;
        IUIAutomationCondition* cond = nullptr;
        if (FAILED(au->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &cond))) return nullptr;
        IUIAutomationElement* el = nullptr;
        
        
        
        IUIAutomationElementArray* arr = nullptr;
        if (SUCCEEDED(root->FindAll(TreeScope_Descendants, cond, &arr)) && arr) {
            int n = 0;
            if (SUCCEEDED(arr->get_Length(&n))) {
                for (int i = n - 1; i >= 0 && !el; --i)
                    arr->GetElement(i, &el);          
            }
            arr->Release();
        }
        cond->Release();
        return el;
    }
};



bool FbIsConsoleWindow(HWND win) {
    DWORD pid = 0;
    GetWindowThreadProcessId(win, &pid);
    wchar_t name[MAX_PATH]{};
    if (!pid || !FbProcName(pid, name, MAX_PATH)) return false;
    return !_wcsicmp(name, L"conhost.exe") || !_wcsicmp(name, L"powershell.exe") ||
           !_wcsicmp(name, L"pwsh.exe") || !_wcsicmp(name, L"cmd.exe") ||
           !_wcsicmp(name, L"WindowsTerminal.exe");
}




struct FbCon {
    HANDLE h = nullptr;
    bool attach(DWORD pid) {
        detach();
        if (!pid) return false;
        FreeConsole();                                    
        if (!AttachConsole(pid)) return false;
        h = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) { h = nullptr; detach(); return false; }
        return true;
    }
    void key(wchar_t ch, WORD vk) {
        if (!h) return;
        INPUT_RECORD rec[2]{};
        rec[0].EventType = KEY_EVENT;
        rec[0].Event.KeyEvent.bKeyDown = TRUE;
        rec[0].Event.KeyEvent.wRepeatCount = 1;
        rec[0].Event.KeyEvent.uChar.UnicodeChar = ch;
        rec[0].Event.KeyEvent.wVirtualKeyCode = vk;
        rec[1] = rec[0];
        rec[1].Event.KeyEvent.bKeyDown = FALSE;
        DWORD written = 0;
        WriteConsoleInputW(h, rec, 2, &written);
    }
    void detach() {
        if (h) { CloseHandle(h); h = nullptr; }
        FreeConsole();
    }
};


void FbTypeChar(wchar_t c) {
    INPUT in[2]{};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wScan = (WORD)c;
    in[0].ki.dwFlags = KEYEVENTF_UNICODE;
    in[1] = in[0];
    in[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}
void FbTypeEnter() {
    INPUT in[2]{};
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_RETURN;
    in[1] = in[0]; in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

}  






bool FbForceForeground(HWND h) {
    HWND root = GetAncestor(h, GA_ROOT);
    if (!root) root = h;
    if (GetForegroundWindow() == root) return true;
    
    INPUT alt[2]{};
    alt[0].type = INPUT_KEYBOARD; alt[0].ki.wVk = VK_MENU;
    alt[1].type = INPUT_KEYBOARD; alt[1].ki.wVk = VK_MENU; alt[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, alt, sizeof(INPUT));
    
    DWORD foreTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    DWORD myTid = GetCurrentThreadId();
    bool attached = foreTid && foreTid != myTid;
    if (attached) AttachThreadInput(myTid, foreTid, TRUE);
    BringWindowToTop(root);
    ShowWindow(root, SW_SHOW);       
    SetForegroundWindow(root);
    SwitchToThisWindow(root, TRUE);  
    if (attached) AttachThreadInput(myTid, foreTid, FALSE);
    return GetForegroundWindow() == root;
}

namespace {


struct FbGenCtx {
    std::mutex mtx;
    std::vector<std::wstring> lines;
    std::atomic<int> state{ 0 };     
    std::wstring task;
    int petId = 1;                   
};

void FbGenProc(std::shared_ptr<FbGenCtx> ctx) {
    std::string sys =
        "你是 Windows PowerShell 命令生成器。把用户的任务翻译成可直接执行的 PowerShell 命令。\n"
        "规则：\n"
        "1. 只输出命令本身，禁止解释文字、禁止 markdown 代码块围栏\n"
        "2. 每行一条命令，最多 3 行\n"
        "3. Windows PowerShell 5.1 兼容语法\n"
        "4. 禁止交互式命令（Read-Host/pause/choice）\n"
        "5. 只做用户要求的事，不要顺手改系统配置\n"
        "6. 输出尽量简短\n";
    std::vector<llm::Msg> msgs;
    msgs.push_back({ "system", sys });
    msgs.push_back({ "user", llm::WideToUtf8(ctx->task) });
    llm::Lock();                     
    llm::UsePet(ctx->petId);
    std::string reply = llm::Complete(msgs, 400, 0.3f);
    llm::Unlock();
    if (reply.empty()) { ctx->state = 2; return; }
    
    std::vector<std::wstring> lines;
    std::string cur;
    bool inFence = false;
    for (size_t i = 0; i <= reply.size(); ++i) {
        char ch = i < reply.size() ? reply[i] : '\n';
        if (ch == '\n') {
            std::string ln = cur;
            cur.clear();
            
            size_t a = ln.find_first_not_of(" \t\r");
            size_t b = ln.find_last_not_of(" \t\r");
            if (a == std::string::npos) { continue; }
            ln = ln.substr(a, b - a + 1);
            if (ln.compare(0, 3, "```") == 0) {          
                if (inFence && ln.size() > 3) {          
                }
                inFence = !inFence;
                continue;
            }
            if (!inFence && lines.size() >= 3) continue;  
            lines.push_back(llm::Utf8ToWide(ln));
            if (lines.size() >= 3) break;
        }
        else cur += ch;
    }
    {
        std::lock_guard<std::mutex> lk(ctx->mtx);
        ctx->lines = lines;
    }
    ctx->state = lines.empty() ? 2 : 1;
}


class FallbackGoal : public Goal {
public:
    explicit FallbackGoal(std::wstring task) : task_(std::move(task)) {}
    const char* name() const override { return "fallback"; }
    void start() override {
        st_ = St::Find; t_ = 0;
        pillN_ = pillRow_ = pillPhase_ = pillTries_ = 0; pillCol_ = 0; pillDone_ = false;
        typeLine_ = typeChar_ = 0; enterT_ = -1.0f; fgMiss_ = 0; typeSw_ = 0; charT_ = 0;
        gaveBlock_ = false; useCon_ = 0;
        con_.detach();
        gen_.reset();
        win_ = nullptr; pid_ = 0;
        Glog("[brain] fallback task: %ls\n", task_.c_str());
    }
    bool tick(float dt) override {
        t_ += dt;
        switch (st_) {
        case St::Find: {          
                                  
                                  
            win_ = FbFindWindow(L"powershell.exe", L"powershell");
            if (!win_) win_ = FbFindWindow(L"WindowsTerminal.exe", L"terminal");
            if (win_) {
                BrainSay(L"这个我试试用命令搞定！");
                if (IsIconic(win_)) ShowWindow(win_, SW_RESTORE);
                st_ = St::Walk; t_ = 0; break;
            }
            if (t_ > 1.5f) {
                BrainSay(L"先开个 PowerShell…");
                ShellExecuteW(nullptr, L"open", L"powershell.exe", nullptr, nullptr, SW_SHOWNORMAL);
                Glog("[brain] fallback launch powershell\n");
                st_ = St::Wait; t_ = 0; break;
            }
            break; }
        case St::Wait: {          
            win_ = FbFindWindow(L"powershell.exe", L"powershell");
            if (!win_) win_ = FbFindWindow(L"WindowsTerminal.exe", L"terminal");
            if (win_) { st_ = St::Walk; t_ = 0; break; }
            if (t_ > 5.0f) { BrainSay(L"PowerShell 打不开…兜底失败了"); return false; }
            break; }
        case St::Walk: {          
            if (!IsWindow(win_)) { BrainSay(L"PowerShell 窗口没了…"); return finish(); }
            int cx, bot, cy;
            if (!WinRect(&cx, &bot, &cy)) { BrainSay(L"PowerShell 窗口没了…"); return false; }
            float d = (float)cx - g_p.x;
            if (std::fabs(d) <= 20.0f && !sw_.busy()) {
                if (g_p.z >= 1.2f) { st_ = St::BandFg; t_ = 0; break; }   
                st_ = St::Align; t_ = 0; break;
            }
            walkDir_ = d > 0 ? 1 : -1;
            sw_.tick(dt, walkDir_);                   
            if (t_ > 10.0f) {                                   
                st_ = g_p.z >= 1.2f ? St::BandFg : St::Align; t_ = 0; break; }   
            break; }
        case St::BandFg: {        
            if (g_p.z <= 0.8f || t_ > 4.0f) { st_ = St::Align; t_ = 0; break; }
            break; }
        case St::Align: {         
            if (!IsWindow(win_)) { BrainSay(L"PowerShell 窗口没了…"); return finish(); }
            int cx, bot, cy;
            if (!WinRect(&cx, &bot, &cy)) { BrainSay(L"PowerShell 窗口没了…"); return false; }
            g_p.AimAt((float)cx, (float)cy, g_p.z - 2.010f);
            float d = (float)cx - g_p.x;
            (void)d;                                  
            alignDir_ = 0;                            
            if ((alignDir_ == 0 && g_p.AimReady()) || t_ > 8.0f) {
                float botB = (g_worldGround - (float)bot) / PetBS();   
                pillN_ = (int)std::ceil(botB - 1.5f);                  
                if (pillN_ > 12) pillN_ = 12;
                if (pillN_ < 0) pillN_ = 0;
                Glog("[brain] fallback win center=(%d,%d) bot=%d botB=%.2f pillN=%d\n",
                     cx, cy, bot, botB, pillN_);
                if (pillN_ > 0 && g_caps.pillarStep) {
                    
                    
                    
                    pillCol_ = g_caps.petCol ? g_caps.petCol()
                             : (int)std::floor((g_p.x - g_worldOx) / PetBS());
                    g_caps.pillarClear(pillCol_, pillN_ + 2);
                    pillRow_ = 0; pillPhase_ = 0; pillTries_ = 0;
                    st_ = St::Pillar; t_ = 0;
                }
                else { pillDone_ = true; st_ = St::Swing; t_ = 0; }
            }
            break; }
        case St::Pillar: {        
            if (!IsWindow(win_)) { BrainSay(L"PowerShell 窗口没了…"); return finish(); }
            if (pillPhase_ == 0) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround || t_ > 0.4f) { pillPhase_ = 1; t_ = 0; }
                break; }
            if (pillPhase_ == 1) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                int r = g_caps.pillarStep(pillCol_, pillRow_, 0);   
                if (r == 1) { Glog("[brain] pillar row=%d placed\n", pillRow_);
                              pillPhase_ = 2; t_ = 0; break; }
                if (r == -2) {                            
                    BrainSay(L"手头没方块…直接输命令吧"); st_ = St::Swing; t_ = 0; break;
                }
                if (r == -1 && (g_p.onGround || t_ > 1.5f)) {
                    if (++pillTries_ >= 4) {
                        BrainSay(L"这里搭不起来…直接输命令吧");
                        st_ = St::Swing; t_ = 0; break;
                    }
                    pillPhase_ = 0; t_ = 0;
                }
                if (t_ > 2.0f) {
                    if (++pillTries_ >= 4) { st_ = St::Swing; t_ = 0; break; }
                    pillPhase_ = 0; t_ = 0;
                }
                break; }
            if (pillPhase_ == 2) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround) {
                    Glog("[brain] pillar row=%d landed\n", pillRow_ + 1);
                    pillRow_++; pillPhase_ = 0; t_ = 0;
                    if (pillRow_ >= pillN_) {          
                        pillDone_ = true;
                        st_ = St::Swing; t_ = 0;
                    }
                    break;
                }
                if (t_ > 2.5f) { pillPhase_ = 0; t_ = 0; }
                break; }
            break; }
        case St::Swing: {         
            int cx = winCx_, cy = winCy_;
            g_p.AimAt((float)cx, (float)cy, g_p.z - 2.010f);
            g_p.Swing();
            swT_ += 0.45f;
            if (swT_ >= 1.4f) {
                int fbPet = (g_cur && g_cur->id >= 1) ? g_cur->id : 1;
                llm::Lock();
                llm::UsePet(fbPet);
                bool fbKey = llm::HaveKey();
                llm::Unlock();
                if (!fbKey) { BrainSay(L"没配 API Key，命令我想不出来…"); return finish(); }
                gen_ = std::make_shared<FbGenCtx>();
                gen_->task = task_;
                gen_->petId = fbPet;
                std::thread(FbGenProc, gen_).detach();
                Glog("[brain] fallback gen start\n");
                st_ = St::GenCmd; t_ = 0;
            }
            break; }
        case St::GenCmd: {        
            if (!IsWindow(win_)) { BrainSay(L"PowerShell 窗口没了…"); return finish(); }
            int s = gen_ ? gen_->state.load() : 2;
            if (s == 1) {
                {
                    std::lock_guard<std::mutex> lk(gen_->mtx);
                    cmds_ = gen_->lines;
                }
                if (cmds_.empty()) { BrainSay(L"模型没想出命令…"); return finish(); }
                for (const auto& c : cmds_) {
                    int n = WideCharToMultiByte(CP_UTF8, 0, c.c_str(), -1, nullptr, 0, nullptr, nullptr);
                    std::string u((size_t)std::max(n, 1), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, c.c_str(), -1, u.data(), n, nullptr, nullptr);
                    Glog("[brain] fallback cmd: %s\n", u.c_str());
                }
                BrainSay(L"有了，看我的！");
                
                pid_ = FbFindTargetPid(win_, L"powershell.exe");
                con_.detach();
                useCon_ = con_.attach(pid_) ? 1 : -1;
                Glog("[brain] fallback input path=%s pid=%lu\n",
                     useCon_ == 1 ? "console-inject" : "sendinput", (unsigned long)pid_);
                if (useCon_ < 0) FbForceForeground(win_);   
                st_ = St::Type; typeLine_ = typeChar_ = 0; enterT_ = -1.0f; t_ = 0;
                break;
            }
            if (s == 2) { BrainSay(L"模型没响应，兜底失败了…"); return finish(); }
            if (t_ > 15.0f) { BrainSay(L"模型超时了…"); return finish(); }
            break; }
        case St::Type: {          
            if (!IsWindow(win_)) { BrainSay(L"PowerShell 窗口没了…"); return finish(); }
            if (useCon_ > 0) {                        
                if (!con_.h) { useCon_ = -1; FbForceForeground(win_); }
            }
            else if (GetForegroundWindow() != win_) { 
                FbForceForeground(win_);
                if (++fgMiss_ > 240) { BrainSay(L"抢不到前台，你点一下 PowerShell 窗口吧"); return finish(); }
                break;                                  
            }
            fgMiss_ = 0;
            int cx, bot, cy;
            if (WinRect(&cx, &bot, &cy)) g_p.AimAt((float)cx, (float)cy, g_p.z - 2.010f);
            if ((typeSw_ += dt) >= 0.18f) { g_p.Swing(); typeSw_ = 0; }   
                                                                          
                                                                          
            if (typeLine_ >= cmds_.size()) {
                BrainSay(L"命令敲完啦，你看看结果~");
                Glog("[brain] fallback done\n");
                return finish();                        
            }
            const std::wstring& line = cmds_[typeLine_];
            if ((charT_ += dt) >= 0.07f) {          
                charT_ = 0;
                if (typeChar_ < (int)line.size()) {
                    if (useCon_ > 0) con_.key(line[typeChar_], 0);         
                    else FbTypeChar(line[typeChar_]);                       
                    ++typeChar_;
                }
            }
            if (typeChar_ >= (int)line.size()) {        
                if (enterT_ < 0.0f) {
                    if (useCon_ > 0) con_.key(L'\r', VK_RETURN);
                    else FbTypeEnter();
                    enterT_ = 0.0f;
                }
                else if ((enterT_ += dt) >= 0.35f) { ++typeLine_; typeChar_ = 0; enterT_ = -1.0f; }
            }
            break; }
        case St::Dismantle: {     
            if (dism_.step(dt)) return false;
            break; }
        }
        return true;
    }
    void stop() override {
        walkDir_ = 0; alignDir_ = 0;
        con_.detach();                                
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) sw_.input(in);   
        else if (st_ == St::BandFg) in.moveOut = true;   
        if (st_ == St::Align) {
            if (alignDir_ > 0) in.right = true; else if (alignDir_ < 0) in.left = true;
            in.sneak = alignSlow_;                        
        }
        
        
        if (st_ == St::Pillar && pillPhase_ == 1) in.jump = true;
    }
private:
    
    bool finish() {
        if (pillRow_ > 0 && !dism_.active) {
            dism_.begin(pillCol_, pillRow_, 0);           
            st_ = St::Dismantle; t_ = 0;
            Glog("[brain] dismantle col=%d rows=%d deep=0\n", pillCol_, pillRow_);
            return true;                                  
        }
        return false;
    }
    enum class St { Find, Wait, Walk, BandFg, Align, Pillar, Swing, GenCmd, Type, Dismantle };
    St st_ = St::Find;
    float t_ = 0;
    std::wstring task_;
    std::wstring exe_ = L"powershell.exe";
    HWND win_ = nullptr;
    DWORD pid_ = 0;               
    FbCon con_;                   
    int useCon_ = 0;              
    bool gaveBlock_ = false;      
    int walkDir_ = 0, alignDir_ = 0;
    bool alignSlow_ = false;
    int pillN_ = 0, pillRow_ = 0, pillPhase_ = 0, pillTries_ = 0, pillCol_ = 0;
    bool pillDone_ = false;
    PillarDown dism_;
    SmartWalk sw_;
    float swT_ = 0;
    std::shared_ptr<FbGenCtx> gen_;
    std::vector<std::wstring> cmds_;
    int typeLine_ = 0, typeChar_ = 0;
    float charT_ = 0;             
    float enterT_ = -1.0f;
    int fgMiss_ = 0;
    float typeSw_ = 0;
    int winCx_ = 0, winCy_ = 0;

    
    bool WinRect(int* cx, int* bottom, int* cy) {
        RECT r{};
        if (!IsWindow(win_)) return false;
        if (FAILED(DwmGetWindowAttribute(win_, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
            if (!GetWindowRect(win_, &r)) return false;
        *cx = (r.left + r.right) / 2;
        *bottom = r.bottom;
        *cy = (r.top + r.bottom) / 2;
        winCx_ = *cx; winCy_ = *cy;
        return true;
    }
};

Goal* FallbackMake(const wchar_t* arg) {
    if (!arg || !*arg) return nullptr;                     
    return new FallbackGoal(arg);
}




class TypeGoal : public Goal {
public:
    TypeGoal(std::wstring target, std::wstring text) : target_(std::move(target)), text_(std::move(text)) {}
    const char* name() const override { return "type"; }
    void start() override {
        st_ = St::Find; t_ = 0; walkDir_ = 0; alignDir_ = 0; typeChar_ = 0; charT_ = 0;
        fgWarn_ = 0;
        uiaTried_ = false; uiaOk_ = false; uia_.detach();
        uiaRetry_ = 0;
        pillN_ = pillRow_ = pillPhase_ = pillTries_ = 0; pillCol_ = 0;
        pillDone_ = false; gaveBlock_ = false; swT_ = 0;
        console_ = false; siOk_ = false; fgWarn_ = 0; fgGiveUp_ = false; pid_ = 0;
        con_.detach();
        exe_ = target_;
        if (exe_.rfind(L'.') == std::wstring::npos && exe_.size() <= 32 && exe_.find(L' ') == std::wstring::npos)
            exe_ += L".exe";                               
        Glog("[brain] type target=%ls text=%ls\n", target_.c_str(), text_.c_str());
    }
    bool tick(float dt) override {
        t_ += dt;
        switch (st_) {
        case St::Find: {          
            win_ = FbFindWindow(exe_.c_str(), target_.c_str());
            if (win_) {
                if (IsIconic(win_)) {
                    BrainSay(L"「" + target_ + L"」最小化着呢，我先帮它还原");
                    ShowWindow(win_, SW_RESTORE);
                    st_ = St::WaitRestore; t_ = 0; break;
                }
                
                
                
                console_ = FbIsConsoleWindow(win_);
                pid_ = console_ ? FbFindTargetPid(win_, exe_.c_str()) : 0;
                siOk_ = true;   
                                
                BrainSay(L"我把内容打到「" + target_ + L"」里！");
                st_ = St::Walk; t_ = 0; break;
            }
            if (t_ > 3.0f) { BrainSay(L"没看到 " + target_ + L" 的窗口呀"); return false; }
            break; }
        case St::WaitRestore: {
            if (!IsWindow(win_)) { BrainSay(L"窗口好像没了…"); return false; }
            if (!IsIconic(win_)) { st_ = St::Walk; t_ = 0; break; }
            if (t_ > 3.0f) { BrainSay(L"还原不动…你手动还原一下吧"); return false; }
            break; }
        case St::Walk: {          
            if (!IsWindow(win_)) { BrainSay(L"窗口没了…"); return finish(); }
            int cx, bot, cy;
            if (!WinRect(&cx, &bot, &cy)) { BrainSay(L"窗口没了…"); return false; }
            float d = (float)cx - g_p.x;
            if (std::fabs(d) <= 20.0f && !sw_.busy()) {
                if (g_p.z >= 1.2f) { st_ = St::BandFg; t_ = 0; break; }   
                st_ = St::Align; t_ = 0; break;
            }
            walkDir_ = d > 0 ? 1 : -1;
            sw_.tick(dt, walkDir_);                   
            if (t_ > 10.0f) {                                   
                st_ = g_p.z >= 1.2f ? St::BandFg : St::Align; t_ = 0; break; }   
            break; }
        case St::BandFg: {        
            if (g_p.z <= 0.8f || t_ > 4.0f) { st_ = St::Align; t_ = 0; break; }
            break; }
        case St::Align: {         
            if (!IsWindow(win_)) { BrainSay(L"窗口没了…"); return finish(); }
            int cx, bot, cy;
            if (!WinRect(&cx, &bot, &cy)) { BrainSay(L"窗口没了…"); return false; }
            g_p.AimAt((float)cx, (float)cy, g_p.z - 2.010f);
            float d = (float)cx - g_p.x;
            (void)d;                                  
            alignDir_ = 0;                            
            if ((alignDir_ == 0 && g_p.AimReady()) || t_ > 8.0f) {
                float botB = (g_worldGround - (float)bot) / PetBS();   
                pillN_ = (int)std::ceil(botB - 1.5f);                  
                if (pillN_ > 12) pillN_ = 12;
                if (pillN_ < 0) pillN_ = 0;
                Glog("[brain] type win center=(%d,%d) botB=%.2f pillN=%d\n", cx, cy, botB, pillN_);
                if (pillN_ > 0 && g_caps.pillarStep) {
                    
                    pillCol_ = g_caps.petCol ? g_caps.petCol()
                             : (int)std::floor((g_p.x - g_worldOx) / PetBS());
                    g_caps.pillarClear(pillCol_, pillN_ + 2);
                    pillRow_ = 0; pillPhase_ = 0; pillTries_ = 0;
                    st_ = St::Pillar; t_ = 0;
                }
                else { pillDone_ = true; st_ = St::Swing; t_ = 0; }
            }
            break; }
        case St::Pillar: {        
            if (!IsWindow(win_)) { BrainSay(L"窗口没了…"); return finish(); }
            if (pillPhase_ == 0) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround || t_ > 0.4f) { pillPhase_ = 1; t_ = 0; }
                break; }
            if (pillPhase_ == 1) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                int r = g_caps.pillarStep(pillCol_, pillRow_, 0);
                if (r == 1) { Glog("[brain] pillar row=%d placed\n", pillRow_);
                              pillPhase_ = 2; t_ = 0; break; }
                if (r == -2) {                            
                    BrainSay(L"手头没方块…站在下面打吧"); pillDone_ = true;
                    st_ = St::Swing; t_ = 0; break;
                }
                if (r == -1 && (g_p.onGround || t_ > 1.5f)) {
                    if (++pillTries_ >= 4) {
                        BrainSay(L"这里搭不起来…站在下面打吧");
                        pillDone_ = true; st_ = St::Swing; t_ = 0; break;
                    }
                    pillPhase_ = 0; t_ = 0;
                }
                if (t_ > 2.0f) {
                    if (++pillTries_ >= 4) { pillDone_ = true; st_ = St::Swing; t_ = 0; break; }
                    pillPhase_ = 0; t_ = 0;
                }
                break; }
            if (pillPhase_ == 2) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround) {
                    Glog("[brain] pillar row=%d landed\n", pillRow_ + 1);
                    pillRow_++; pillPhase_ = 0; t_ = 0;
                    if (pillRow_ >= pillN_) {              
                        pillDone_ = true;
                        st_ = St::Swing; t_ = 0;
                    }
                    break;
                }
                if (t_ > 2.5f) { pillPhase_ = 0; t_ = 0; }
                break; }
            break; }
        case St::Swing: {         
            int cx, bot, cy;
            if (WinRect(&cx, &bot, &cy)) g_p.AimAt((float)cx, (float)cy, g_p.z - 2.010f);
            g_p.Swing();
            swT_ += 0.45f;
            if (swT_ >= 0.9f) { st_ = St::Type; t_ = 0; }
            break; }
        case St::Type: {          
            if (!IsWindow(win_)) { BrainSay(L"窗口没了…"); return finish(); }
            int cx, bot, cy;
            if (WinRect(&cx, &bot, &cy)) g_p.AimAt((float)cx, (float)cy, g_p.z - 2.010f);
            if ((typeSw_ += dt) >= 0.18f) { g_p.Swing(); typeSw_ = 0; }   
            if (typeChar_ >= (int)text_.size()) {
                
                
                if (console_) { if (siOk_) FbTypeEnter(); else con_.key(L'\r', VK_RETURN); }
                
                if (uiaOk_) {
                    BSTR cur = nullptr;
                    if (uia_.vp && SUCCEEDED(uia_.vp->get_CurrentValue(&cur)) && cur) {
                        char u[96]{};
                        int n = WideCharToMultiByte(CP_UTF8, 0, cur, (int)std::min((size_t)60, wcslen(cur)),
                                                    u, 96, nullptr, nullptr);
                        Glog("[brain] type uia final='%s'\n", u);
                        SysFreeString(cur);
                    } else Glog("[brain] type uia final=READBACK FAILED\n");
                }
                BrainSay(L"打完啦，你看看~");
                Glog("[brain] type done (%d chars path=%s)\n", (int)text_.size(),
                     console_ ? (siOk_ ? "sendinput-fg" : "console-inject")
                              : (fgGiveUp_ ? (uiaOk_ ? "uia" : "wmchar") : "sendinput-fg"));
                return finish();                        
            }
            
            
            
            
            if (!console_ && siOk_ && !fgGiveUp_) {
                DWORD fTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
                DWORD wTid = GetWindowThreadProcessId(win_, nullptr);
                if (GetForegroundWindow() != win_ && fTid != wTid) {
                    if (fgWarn_ == 0) BrainSay(L"把「" + target_ + L"」点一下，我接着打~");
                    ++fgWarn_;
                    FbForceForeground(win_);
                    if (fgWarn_ > 300) {                       
                        Glog("[brain] type fg give up → uia/wmchar\n");
                        fgGiveUp_ = true;
                    }
                    break;
                }
                fgWarn_ = 0;
                if ((charT_ += dt) < 0.07f) break;             
                charT_ = 0;
                if (typeChar_ < (int)text_.size()) {
                    wchar_t c = text_[typeChar_];
                    if (c == L'\n') FbTypeEnter(); else FbTypeChar(c);
                    ++typeChar_;
                }
                break;
            }
            if (console_ && siOk_) {
                
                
                
                
                {
                    DWORD fTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
                    DWORD wTid = GetWindowThreadProcessId(win_, nullptr);
                    if (GetForegroundWindow() != win_ && fTid != wTid) {
                        if (fgWarn_ == 0) { BrainSay(L"把那个窗口点一下，我接着打~"); }
                        ++fgWarn_;
                        FbForceForeground(win_);
                        if (fgWarn_ > 1800) { BrainSay(L"等不到焦点，先算了"); return finish(); }
                        break;
                    }
                    fgWarn_ = 0;
                }
                if ((charT_ += dt) < 0.07f) break;  
                charT_ = 0;
                if (typeChar_ < (int)text_.size()) {
                    wchar_t c = text_[typeChar_];
                    if (c == L'\n') FbTypeEnter(); else FbTypeChar(c);
                    ++typeChar_;
                }
                break;
            }
            if (console_) {                         
                if ((charT_ += dt) < 0.07f) break;
                charT_ = 0;
                if (typeChar_ < (int)text_.size()) {
                    wchar_t c = text_[typeChar_];
                    if (c == L'\n') con_.key(L'\r', VK_RETURN); else con_.key(c, 0);
                    ++typeChar_;
                }
                break;
            }
            
            
            
            
            if (!uiaTried_) {
                uiaTried_ = true;
                uiaOk_ = uia_.attach(win_);
                Glog("[brain] type uia attach=%d\n", uiaOk_ ? 1 : 0);
            }
            if (uiaOk_) {
                if ((charT_ += dt) < 0.07f) break;   
                charT_ = 0;
                if (typeChar_ >= (int)text_.size()) break;
                wchar_t c = text_[typeChar_];
                std::wstring one(1, c);
                if (uia_.appendText(one)) { uiaRetry_ = 0; ++typeChar_; break; }
                
                Glog("[brain] type uia append FAILED (retry %d)\n", uiaRetry_ + 1);
                uia_.detach();
                uiaOk_ = uia_.attach(win_) && uia_.appendText(one);
                if (uiaOk_) { uiaRetry_ = 0; ++typeChar_; break; }
                if (++uiaRetry_ >= 3) {
                    Glog("[brain] type uia give up → wmchar\n");
                    uiaOk_ = false;
                }
                break;
            }
            if ((charT_ += dt) < 0.07f) break;      
            charT_ = 0;
            HWND ft = FbFocusTarget(win_);
            if (typeChar_ < (int)text_.size()) {
                wchar_t c = text_[typeChar_];
                if (c == L'\n') PostMessageW(ft, WM_CHAR, L'\r', 0);
                else PostMessageW(ft, WM_CHAR, c, 0);
                ++typeChar_;
            }
            break; }
        case St::Dismantle: {     
            if (dism_.step(dt)) return false;
            break; }
        }
        return true;
    }
    void stop() override {
        walkDir_ = 0; alignDir_ = 0;
        con_.detach();                              
        uia_.detach();                              
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) sw_.input(in);   
        else if (st_ == St::BandFg) in.moveOut = true;   
        if (st_ == St::Align) {
            if (alignDir_ > 0) in.right = true; else if (alignDir_ < 0) in.left = true;
            in.sneak = alignSlow_;                        
        }
        
        if (st_ == St::Pillar && pillPhase_ == 1) in.jump = true;
    }
private:
    
    bool finish() {
        if (pillRow_ > 0 && !dism_.active) {
            dism_.begin(pillCol_, pillRow_, 0);           
            st_ = St::Dismantle; t_ = 0;
            Glog("[brain] dismantle col=%d rows=%d deep=0\n", pillCol_, pillRow_);
            return true;                                  
        }
        return false;
    }
    enum class St { Find, WaitRestore, Walk, BandFg, Align, Pillar, Swing, Type, Dismantle };
    St st_ = St::Find;
    float t_ = 0, typeSw_ = 0, swT_ = 0;
    std::wstring target_, text_, exe_;
    HWND win_ = nullptr;
    bool console_ = false;
    bool siOk_ = false;           
    int fgWarn_ = 0;              
    bool fgGiveUp_ = false;       
    DWORD pid_ = 0;
    FbUia uia_;                   
    bool uiaOk_ = false, uiaTried_ = false;
    int uiaRetry_ = 0;            
    FbCon con_;
    int walkDir_ = 0, alignDir_ = 0, typeChar_ = 0, winCx_ = 0, winCy_ = 0;
    bool alignSlow_ = false;
    float charT_ = 0;             
    int pillN_ = 0, pillRow_ = 0, pillPhase_ = 0, pillTries_ = 0, pillCol_ = 0;
    bool pillDone_ = false, gaveBlock_ = false;
    PillarDown dism_;
    SmartWalk sw_;
    bool WinRect(int* cx, int* bottom, int* cy) {
        RECT r{};
        if (!IsWindow(win_)) return false;
        if (FAILED(DwmGetWindowAttribute(win_, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
            if (!GetWindowRect(win_, &r)) return false;
        *cx = (r.left + r.right) / 2;
        *bottom = r.bottom;
        *cy = (r.top + r.bottom) / 2;
        winCx_ = *cx; winCy_ = *cy;
        return true;
    }
};

Goal* TypeMake(const wchar_t* arg) {
    if (!arg || !*arg) return nullptr;
    std::wstring a(arg);
    size_t sp = a.find(L' ');
    if (sp == std::wstring::npos) return nullptr;          
    std::wstring target = a.substr(0, sp);
    std::wstring text = a.substr(sp + 1);
    while (!text.empty() && (text.front() == L' ' || text.front() == L'"' || text.front() == L'「')) text.erase(text.begin());
    while (!text.empty() && (text.back() == L' ' || text.back() == L'"' || text.back() == L'」')) text.pop_back();
    if (target.empty() || text.empty()) return nullptr;
    return new TypeGoal(target, text);
}

}  

PET_SKILL(fallback, "fallback", "兜底：打开 PowerShell 用命令完成任意任务",
          "<任务描述>", "desktop", FallbackMake)
PET_SKILL(type, "type", "走到窗口前把一段文本真实打进去",
          "<目标窗(exe|标题)> <文本>", "desktop", TypeMake)
