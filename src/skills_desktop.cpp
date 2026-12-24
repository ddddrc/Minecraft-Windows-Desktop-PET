







#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <cmath>
#include <cstring>
#include <vector>
#include <algorithm>
#include "skill.h"
#include "skills_common.h"
#include "uia.h"       
#include "log.h"

namespace {


struct FindCtx { const wchar_t* exe; HWND found = nullptr; };
BOOL CALLBACK EnumFindProc(HWND h, LPARAM lp) {
    auto* c = (FindCtx*)lp;
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    int cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) return TRUE;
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
    return c->found ? FALSE : TRUE;   
}
HWND FindAppWindow(const wchar_t* exe) {
    FindCtx c{ exe };
    EnumWindows(EnumFindProc, (LPARAM)&c);
    return c.found;
}


static const wchar_t* StrIStr(const wchar_t* hay, const wchar_t* needle) {
    if (!*needle) return hay;
    for (; *hay; ++hay) {
        const wchar_t* a = hay;
        const wchar_t* b = needle;
        while (*a && *b && towlower(*a) == towlower(*b)) { ++a; ++b; }
        if (!*b) return hay;
    }
    return nullptr;
}





struct FindBtnCtx { const wchar_t* exe; const wchar_t* title; HWND exeHit = nullptr; HWND titleHit = nullptr; };
BOOL CALLBACK EnumFindBtnProc(HWND h, LPARAM lp) {
    auto* c = (FindBtnCtx*)lp;
    if (!IsWindowVisible(h)) return TRUE;
    if (!IsIconic(h)) {                       
        int cloaked = 0;
        if (FAILED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) return TRUE;
    }
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (!wcsncmp(cls, L"PET_", 4) || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd"))
        return TRUE;
    if (!c->exeHit) {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (ph) {
            wchar_t path[MAX_PATH]{};
            DWORD sz = MAX_PATH;
            if (QueryFullProcessImageNameW(ph, 0, path, &sz)) {
                const wchar_t* base = wcsrchr(path, L'\\');
                base = base ? base + 1 : path;
                if (!_wcsicmp(base, c->exe)) c->exeHit = h;
            }
            CloseHandle(ph);
        }
    }
    if (!c->titleHit && c->title[0]) {        
        wchar_t t[256]{};
        GetWindowTextW(h, t, 256);
        if (t[0] && StrIStr(t, c->title)) c->titleHit = h;
    }
    return (c->exeHit && c->titleHit) ? FALSE : TRUE;
}
HWND FindBtnWindow(const wchar_t* exe, const wchar_t* title) {
    FindBtnCtx c{ exe, title };
    EnumWindows(EnumFindBtnProc, (LPARAM)&c);
    return c.exeHit ? c.exeHit : c.titleHit;
}


class LaunchAppGoal : public Goal {
public:
    explicit LaunchAppGoal(const std::wstring& payload) {   
        size_t t = payload.find(L'\t');
        app_ = t == std::wstring::npos ? payload : payload.substr(0, t);
        args_ = t == std::wstring::npos ? L"" : payload.substr(t + 1);
    }
    const char* name() const override { return "launch_app"; }
    void start() override {
        st_ = St::Find;
        exe_ = app_;
        if (exe_.rfind(L'.') == std::wstring::npos) exe_ += L".exe";   
        t_ = 0;
    }
    bool tick(float dt) override {
        t_ += dt;
        switch (st_) {
        case St::Find: {
            HWND h = FindAppWindow(exe_.c_str());
            if (h) {
                win_ = h;
                if (args_.empty()) { st_ = St::Walk; t_ = 0; break; }   
                ShellStart();        
                st_ = St::Walk; t_ = 0; break;
            }
            ShellStart();
            st_ = St::Wait; t_ = 0;
            break; }
        case St::Wait: {
            HWND h = FindAppWindow(exe_.c_str());
            if (h) { win_ = h; st_ = St::Walk; t_ = 0; break; }
            if (t_ > 3.0f) return false;              
            break; }
        case St::Walk: {
            RECT r{};
            if (FAILED(DwmGetWindowAttribute(win_, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
                GetWindowRect(win_, &r);
            tx_ = (r.left + r.right) * 0.5f;          
            float d = tx_ - g_p.x;
            if (std::fabs(d) <= 28.0f && !sw_.busy()) { st_ = St::Wave; t_ = 0; nextSwing_ = 0; break; }
            walkDir_ = d > 0 ? 1 : -1;
            sw_.tick(dt, walkDir_);                   
            if (t_ > 12.0f) return false;             
            break; }
        case St::Wave: {
            t_ += dt;
            if (t_ >= nextSwing_) { g_p.Swing(); nextSwing_ += 0.45f; }   
            if (t_ >= 1.4f) {
                SetForegroundWindow(win_);            
                Glog("[brain] activated %ls\n", app_.c_str());
                return false;                         
            }
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) sw_.input(in);   
    }
private:
    
    void ShellStart() {
        HINSTANCE r = ShellExecuteW(nullptr, L"open", app_.c_str(),
                                    args_.empty() ? nullptr : args_.c_str(), nullptr, SW_SHOWNORMAL);
        Glog("[brain] launch %ls args=%ls (%d)\n", app_.c_str(), args_.c_str(), (int)(INT_PTR)r);
    }
    enum class St { Find, Wait, Walk, Wave };
    St st_ = St::Find;
    std::wstring app_, exe_, args_;
    HWND win_ = nullptr;
    float tx_ = 0, t_ = 0, nextSwing_ = 0;
    int walkDir_ = 0;
    SmartWalk sw_;
};



static void EnumVisibleWindows(std::vector<HWND>& out) {
    out.clear();
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        if (IsWindowVisible(h) && !IsIconic(h)) ((std::vector<HWND>*)lp)->push_back(h);
        return TRUE;
    }, (LPARAM)&out);
}


static void ShellOpenIcon(const DeskIconInfo& ic, const wchar_t* args = nullptr) {
    if (ic.path[0]) {
        HINSTANCE r = ShellExecuteW(nullptr, L"open", ic.path,
                                    args && *args ? args : nullptr, nullptr, SW_SHOWNORMAL);
        if ((INT_PTR)r <= 32)
            Glog("[brain] shell open FAILED (%d) path=%ls\n", (int)(INT_PTR)r, ic.path);
        return;
    }
    static const struct { const wchar_t* name; const wchar_t* open; } kKnown[] = {
        { L"回收站", L"shell:RecycleBinFolder" }, { L"Recycle Bin", L"shell:RecycleBinFolder" },
        { L"此电脑", L"shell:MyComputerFolder" }, { L"计算机", L"shell:MyComputerFolder" },
        { L"This PC", L"shell:MyComputerFolder" },
        { L"控制面板", L"shell:::{26EE0668-A00A-44D7-9371-BEB064C98683}" },
        { L"Control Panel", L"shell:::{26EE0668-A00A-44D7-9371-BEB064C98683}" },
        { L"网络", L"shell:NetworkPlacesFolder" }, { L"Network", L"shell:NetworkPlacesFolder" },
    };
    for (const auto& k : kKnown)
        if (wcscmp(ic.label, k.name) == 0) {
            HINSTANCE r = ShellExecuteW(nullptr, L"open", k.open, nullptr, nullptr, SW_SHOWNORMAL);
            if ((INT_PTR)r <= 32)
                Glog("[brain] shell open FAILED (%d) '%ls'\n", (int)(INT_PTR)r, ic.label);
            return;
        }
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (SUCCEEDED(SHParseDisplayName(ic.label, nullptr, &pidl, 0, nullptr)) && pidl) {
        SHELLEXECUTEINFOW sei{ sizeof(sei) };
        sei.fMask = SEE_MASK_IDLIST | SEE_MASK_NOASYNC;
        sei.lpIDList = pidl;
        sei.nShow = SW_SHOWNORMAL;
        sei.lpParameters = args && *args ? args : nullptr;
        if (!ShellExecuteExW(&sei))
            Glog("[brain] shell exec pidl FAILED err=%lu '%ls'\n", GetLastError(), ic.label);
        ILFree(pidl);
        return;
    }
    Glog("[brain] virt '%ls' unresolvable\n", ic.label);
}


struct PillState {
    int   col       = 0;      
    int   n         = 0;      
    int   band      = 1;      
    bool  valid     = false;  
    float dismTimer = -1;     
    int   retry     = 0;      
};
static PillState s_pillState[PET_MAX];
static PillState& PillCur() {
    int i = (int)(g_cur - g_pets);
    if (i < 0 || i >= PET_MAX) i = 0;
    return s_pillState[i];
}
#define s_pillCol_   (PillCur().col)
#define s_pillN_     (PillCur().n)
#define s_pillBand_  (PillCur().band)
#define s_pillValid_ (PillCur().valid)
#define s_dismTimer_ (PillCur().dismTimer)
class OpenIconGoal : public Goal {
public:
    explicit OpenIconGoal(std::wstring payload) {   
        size_t t = payload.find(L'\t');
        label_ = t == std::wstring::npos ? std::move(payload) : payload.substr(0, t);
        args_ = t == std::wstring::npos ? L"" : payload.substr(t + 1);
    }
    const char* name() const override { return "open_icon"; }
    void start() override {
        st_ = St::Find; t_ = 0; tries_ = 0; clickT_ = -1.0f;
        pillN_ = pillRow_ = pillPhase_ = pillTries_ = 0; pillDone_ = false;
        clearTries_ = 0; needN_ = 0;
        memset(&ic_, 0, sizeof ic_);
    }
    void BeginBridge() {            
        bridgeDir_ = (ic_.scx + ic_.scw * 0.5f) > g_p.x ? 1 : -1;
        brSt_ = 0; brT_ = 0; bNcol_ = 0; bAimed_ = false; bLastX_ = g_p.x;
        brNext_ = (g_caps.petCol ? g_caps.petCol() : 0) + bridgeDir_;
        g_p.facing = -bridgeDir_;          
        g_p.BreakIdleLook();
    }
    bool tick(float dt) override {
        t_ += dt; bridgeT_ += dt;
        switch (st_) {
        case St::Find: {          
            wchar_t low[96]{};
            wcsncpy_s(low, label_.c_str(), 95);
            _wcslwr_s(low);
            if (g_caps.deskIconQuery && g_caps.deskIconQuery(low, &ic_)) {
                RECT irc{ (LONG)ic_.scx, (LONG)ic_.scy,
                          (LONG)(ic_.scx + ic_.scw), (LONG)(ic_.scy + ic_.sch) };
                
                irc_ = irc;
                HWND blocker = uia::Occluder(irc);
                if (blocker) {
                    wchar_t bt[64]{};
                    GetWindowTextW(blocker, bt, 64);
                    std::wstring bn = bt;
                    if (bn.size() > 12) bn = bn.substr(0, 12) + L"…";
                    if (bn.empty()) bn = L"一个窗口";
                    BrainSay(L"「" + bn + L"」挡住图标了，我把它收起来再点！");
                    Glog("[brain] icon '%ls' occluded by %p, minimize it\n", ic_.label, (void*)blocker);
                    ShowWindow(blocker, SW_MINIMIZE);
                    st_ = St::Clear; t_ = 0; break;    
                }
                if (uia::BlockAtRect(irc, true))       
                    BrainSay(L"有方块挡住图标了，我去拆掉它！");
                else
                    BrainSay(std::wstring(L"看到了，我去点「") + ic_.label + L"」！");
                
                
                
                
                float iconCy = ic_.wy + ic_.h * 0.5f;
                int needN = (int)std::ceil(iconCy - 2.1f);
                needN_ = needN;
                if (s_pillValid_ && g_p.onGround && PetFootRow() == s_pillN_ - 1) {
                    s_dismTimer_ = -1;               
                    if (needN == s_pillN_) {         
                        Glog("[brain] bridge reuse col=%d row=%d\n", s_pillCol_, s_pillN_);
                        BeginBridge();
                        BrainSay(L"同高的，走我搭的桥过去！");
                        st_ = St::Bridge; t_ = 0; bridgeT_ = 0; break;
                    }
                    if (needN < s_pillN_ && g_caps.pillarPop) {   
                        dism_.begin(s_pillCol_, s_pillN_, 1, needN);
                        if (dism_.active) {
                            BrainSay(L"矮一点的，拆掉上面几层就够用～");
                            Glog("[brain] shrink pillar col=%d %d->%d\n", s_pillCol_, s_pillN_, needN);
                            st_ = St::PreDismantle; t_ = 0; break;
                        }
                    }
                    if (needN > s_pillN_) {          
                        Glog("[brain] bridge grow reuse col=%d %d->%d\n", s_pillCol_, s_pillN_, needN);
                        BeginBridge();
                        BrainSay(L"高一点的，我先走过去再接着往上搭！");
                        st_ = St::Bridge; t_ = 0; bridgeT_ = 0; break;
                    }
                }
                st_ = St::Walk; t_ = 0; break;
            }
            if (t_ > 3.0f) {
                BrainSay(L"我这看不到桌面图标（视图可能没开），直接帮你打开吧");
                Glog("[brain] icon '%ls' not found (view off?) -> fallback\n", label_.c_str());
                return false;   
            }
            break; }
        case St::Clear: {         
            if (t_ >= 1.2f) {
                if (!uia::Occluder(irc_)) { st_ = St::Find; t_ = 0; break; }   
                if (++clearTries_ < 2) { st_ = St::Find; t_ = 0; break; }   
                BrainSay(L"搬开一扇还有一扇挡着…点不了这个图标");
                Glog("[brain] icon '%ls' still occluded after clear, fail\n", ic_.label);
                return false;                            
            }
            break; }
        case St::Break: {         
            int c, r, d;
            if (!uia::FindCoveringBlock(irc_, true, &c, &r, &d)) { st_ = St::Align; t_ = 0; break; }   
            if (d == 0) { BrainSay(L"前面有方块挡着，隔着带拆不到…点不了这个图标"); return false; }
            if (!AiInReach(c, r, d)) {   
                Glog("[brain] icon block out of reach c=%d r=%d, skip clear\n", c, r);
                st_ = St::Align; t_ = 0; break;
            }
            g_p.AimAt(BlockX0(c) + PetBS() * 0.5f, BlockTopY(r) + PetBS() * 0.5f, 0.0f);
            if ((g_p.AimReady() || t_ > 0.8f) && g_caps.breakAt(c, r, true)) {
                Glog("[brain] icon block broken c=%d r=%d\n", c, r);
                t_ = 0;                              
            }
            if (t_ > 12.0f || bridgeT_ > 60.0f) { BrainSay(L"方块拆不动…点不了这个图标"); return false; }
            break; }
        case St::PreDismantle: {  
            if (dism_.step(dt)) {
                s_pillN_ = needN_;                    
                Glog("[brain] shrink done col=%d n=%d\n", s_pillCol_, s_pillN_);
                BeginBridge();
                BrainSay(L"好了，走过去点！");
                st_ = St::Bridge; t_ = 0; bridgeT_ = 0;
            }
            break; }
        case St::Walk: {          
            float d = (ic_.scx + ic_.scw * 0.5f) - g_p.x;
            if (std::fabs(d) <= 30.0f && !sw_.busy()) { st_ = St::Band; t_ = 0; break; }
            walkDir_ = d > 0 ? 1 : -1;
            sw_.tick(dt, walkDir_, 1);                
            if (t_ > 12.0f) { st_ = St::Band; t_ = 0; break; }
            break; }
        case St::Band: {          
            if (g_p.z >= 1.2f || t_ > 4.0f) { st_ = St::Align; t_ = 0; break; }   
            break; }
        case St::Align: {         
            float cx = ic_.scx + ic_.scw * 0.5f, cy = ic_.scy + ic_.sch * 0.5f;
            g_p.AimAt(cx, cy, g_p.z - 2.010f);
            if (swLog_++ % 30 == 0)
                Glog("[brain] align t=%.1f ready=%d dx=%.0f z=%.2f\n",
                     t_, (int)g_p.AimReady(), (double)(cx - g_p.x), (double)g_p.z);
            float d = cx - g_p.x;
            (void)d;                                  
            alignDir_ = 0;                            
            if ((alignDir_ == 0 && g_p.AimReady()) || t_ > 8.0f) {
                if (uia::BlockAtRect(irc_, true)) { st_ = St::Break; t_ = 0; break; }   
                float iconCy = ic_.wy + ic_.h * 0.5f;             
                pillN_ = (int)std::ceil(iconCy - 2.1f);           
                if (pillN_ > 20) pillN_ = 20;                     
                if (pillN_ < 0) pillN_ = 0;
                Glog("[brain] align done iconCy=%.2f pillN=%d done=%d\n", iconCy, pillN_, pillDone_);
                if (pillN_ > 0 && g_caps.pillarStep && !pillDone_) {   
                    pillCol_ = g_caps.petCol ? g_caps.petCol() : 0;   
                    Glog("[brain] pillar enter col=%d\n", pillCol_);
                    if (g_caps.pillarClear) g_caps.pillarClear(pillCol_, pillN_);   
                    s_dismTimer_ = -1;                       
                    pillRow_ = 0; pillPhase_ = 0; pillTries_ = 0;
                    st_ = St::Pillar; t_ = 0; break;
                }
                st_ = St::Swing; t_ = 0; break;                   
            }
            break; }
        case St::Pillar: {        
            if (!g_caps.pillarStep) { st_ = St::Swing; t_ = 0; break; }
            if (pillRow_ >= pillN_) {
                pillDone_ = true;
                s_pillCol_ = pillCol_; s_pillN_ = pillN_; s_pillValid_ = true;   
                s_pillBand_ = 1;                                                 
                st_ = St::Align; t_ = 0; break; }   
            if (pillPhase_ == 0) {    
                                      
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                pillPhase_ = 1; t_ = 0;
                break;
            }
            if (pillPhase_ == 1) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);   
                int r = g_caps.pillarStep(pillCol_, pillRow_, 1);   
                if (r == 1) { Glog("[brain] pillar row=%d placed\n", pillRow_);
                              pillPhase_ = 2; t_ = 0; break; }     
                if (r == -2) { Glog("[brain] pillar no block in hotbar\n");
                               BrainSay(L"手头没方块…直接帮你打开吧"); st_ = St::Swing; t_ = 0; break; }
                if (r == -1 && (g_p.onGround || t_ > 1.5f)) {         
                    Glog("[brain] pillar row=%d rejected\n", pillRow_);
                    
                    if (g_caps.blockAt && g_caps.breakAt &&
                        g_caps.blockAt(pillCol_, pillRow_, 1) >= 0 &&
                        g_caps.breakAt(pillCol_, pillRow_, true)) {
                        Glog("[brain] pillar row=%d occupied, broke & retry\n", pillRow_);
                        pillPhase_ = 0; t_ = 0; break;
                    }
                    if (++pillTries_ >= 4) {
                        BrainSay(L"这里搭不起来…我还是直接打开吧");
                        st_ = St::Swing; t_ = 0; break;               
                    }
                    pillPhase_ = 0; t_ = 0; break;
                }
                if (t_ > 2.0f) {                                      
                    if (++pillTries_ >= 4) {
                        BrainSay(L"这里搭不起来…我还是直接打开吧");
                        st_ = St::Swing; t_ = 0; break;
                    }
                    pillPhase_ = 0; t_ = 0;
                }
                break;
            }
            if (pillPhase_ == 2) {    
                                      
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround) {
                    Glog("[brain] pillar row=%d landed\n", pillRow_ + 1);
                    pillRow_++; pillPhase_ = 0; t_ = 0; break;
                }
                if (t_ > 2.5f) { pillPhase_ = 0; t_ = 0; }            
                break;
            }
            break; }
        case St::Bridge: {        
                                  
            float cx = ic_.scx + ic_.scw * 0.5f;
            constexpr float PI = 3.14159265f;
            
            g_p.bodyYawBias = (float)bridgeDir_ * (PI * 0.25f);
            g_p.headOnlyAim = true;
            g_p.SnapBodyYaw(-PI * 0.5f * g_p.facing + (float)bridgeDir_ * (PI * 0.25f));
            g_p.SnapHeadYaw(-PI * 0.5f * g_p.facing + (float)bridgeDir_ * (PI * 0.25f));
            if (!bAimed_ && g_caps.petCol) {
                int fc = g_caps.petCol();
                g_p.AimAt(BlockX0(brNext_) + (bridgeDir_ > 0 ? 0.0f : PetBS()),
                          BlockTopY(s_pillN_ - 1) + PetBS() * 0.5f, 0.0f);   
                (void)fc;
                bAimed_ = true;
            }
            
            
            if ((bridgeDir_ > 0 && g_p.x > cx) || (bridgeDir_ < 0 && g_p.x < cx)) {
                g_p.bodyYawBias = 0;
                g_p.headOnlyAim = true;
                g_p.facing = bridgeDir_;
                float ty = -PI * 0.5f * bridgeDir_;
                g_p.SnapBodyYaw(ty);
                g_p.SnapHeadYaw(ty);
                if (needN_ > s_pillN_) {              
                    pillN_ = needN_;
                    pillRow_ = s_pillN_;              
                    pillPhase_ = 0; pillTries_ = 0; pillDone_ = false;
                    pillCol_ = g_caps.petCol ? g_caps.petCol() : 0;
                    Glog("[brain] pillar continue col=%d %d->%d\n", pillCol_, s_pillN_, needN_);
                    st_ = St::Pillar; t_ = 0; break;
                }
                st_ = St::Swing; t_ = 0; break;
            }
            
            if ((g_p.x - bLastX_) * bridgeDir_ > PetBS() * 0.5f) { bLastX_ = g_p.x; brT_ = 0; }
            else if ((brT_ += dt) > 8.0f) {
                Glog("[brain] bridge stuck x=%.0f next=%d\n", (double)g_p.x, brNext_);
                g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                st_ = St::Swing; t_ = 0; break;                     
            }
            
            if (!g_p.onGround && g_caps.petCol && g_caps.pillarStep &&
                g_caps.blockAt && g_caps.blockAt(brNext_, s_pillN_ - 1, 1) < 0)
                g_caps.pillarStep(brNext_, s_pillN_ - 1, 1);
            if (g_caps.petCol && g_caps.pillarStep) {
                
                
                int fr = PetFootRow();
                if (g_p.onGround && fr < s_pillN_ - 1 && fr < 0) {
                    BrainSay(L"哎呀掉下来了，那我直接帮你打开吧");
                    g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                    st_ = St::Swing; t_ = 0; break;
                }
                if (g_p.onGround && fr >= 0 && fr < s_pillN_ - 1)
                    Glog("[brain] bridge fell x=%.0f fr=%d next=%d\n", (double)g_p.x, fr, brNext_);
            }
            switch (brSt_) {
            case 0: {                     
                if (g_p.onGround && PetFootRow() == s_pillN_ - 1) {
                    
                    
                    if (g_caps.petCol && g_caps.pillarStep && g_caps.blockAt) {
                        int pc = g_caps.petCol();
                        if (std::abs((pc + bridgeDir_) - brNext_) > 1) {
                            Glog("[brain] bridge realign next %d->%d\n", brNext_, pc + bridgeDir_);
                            brNext_ = pc + bridgeDir_;               
                        }
                        bool placed = g_caps.blockAt(brNext_, s_pillN_ - 1, 1) >= 0;
                        if (!placed) {
                            int r = g_caps.pillarStep(brNext_, s_pillN_ - 1, 1);
                            if (r == 1) { brT2_ = 0; Glog("[brain] bridge placed col=%d\n", brNext_); }
                            else if ((logT2_ += 0.016f) > 0.5f) {     
                                logT2_ = 0;
                                Glog("[brain] bridge place refuse r=%d next=%d\n", r, brNext_);
                            }
                        }
                        
                        
                        if (g_caps.blockAt(brNext_, s_pillN_ - 1, 1) >= 0) {
                            if (brT2_ >= 0.35f) { brSt_ = 1; brT2_ = 0; }
                        } else if (brT2_ > 2.0f) {
                            BrainSay(L"这块搭不上去，我直接帮你打开吧");
                            g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                            st_ = St::Swing; t_ = 0; break;
                        }
                    }
                    brT2_ += dt;
                }
                break; }
            case 1: {                     
                                          
                if (g_caps.blockAt && g_caps.blockAt(brNext_, s_pillN_ - 1, 1) < 0) {
                    brSt_ = 0; brT2_ = 0; break;
                }
                
                if (g_p.onGround && PetFootRow() == s_pillN_ - 1 && g_caps.petCol) {
                    float out = (bridgeDir_ > 0 ? g_p.x - (BlockX0(brNext_) + PetBS())
                                                : BlockX0(brNext_) - g_p.x) / PetBS();
                    if (out >= 0.26f) { brSt_ = 0; brT2_ = 0; break; }
                }
                float edge = BlockX0(brNext_) + (bridgeDir_ > 0 ? PetBS() * 1.12f : PetBS() * -0.12f);
                if (g_p.onGround && PetFootRow() == s_pillN_ - 1 &&
                    ((bridgeDir_ > 0 && g_p.x >= edge) || (bridgeDir_ < 0 && g_p.x <= edge))) {
                    brNext_ += bridgeDir_;      
                    ++bNcol_; bAimed_ = false;  
                    brSt_ = 0; brT2_ = 0;
                } else if (brT2_ > 0.8f) { brSt_ = 0; brT2_ = 0; }   
                brT2_ += dt;
                break; }
            }
            if (bridgeT_ > 15.0f) {             
                g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                st_ = St::Swing; t_ = 0; break;
            }
            break; }
        case St::Swing: {         
            
            
            
            g_p.headOnlyAim = true;
            g_p.AimAt(ic_.scx + ic_.scw * 0.5f, ic_.scy + ic_.sch * 0.5f, g_p.z - 2.010f);
            if (clickT_ < 0) {
                EnumVisibleWindows(pre_);                 
                g_p.Swing(); clickT_ = 0.0f; swLog_ = 0; break;
            }
            float at = g_p.GetPose().attackTime;
            
            
            if (clickT_ == 0.0f && t_ > 0.05f && (at >= 0.5f || t_ > 0.55f)) {   
                clickT_ = 0.01f;
                ShellOpenIcon(ic_, args_.c_str());
                Glog("[brain] silent open '%ls' path=%ls (at=%.2f)\n", ic_.label, ic_.path, at);
            }
            if (t_ > 0.6f) { st_ = St::Verify; t_ = 0; break; }
            break; }
        case St::Verify: {        
            g_p.headOnlyAim = true;   
            g_p.AimAt(ic_.scx + ic_.scw * 0.5f, ic_.scy + ic_.sch * 0.5f, g_p.z - 2.010f);
            std::vector<HWND> now;
            EnumVisibleWindows(now);
            bool opened = false;
            for (HWND h : now)
                if (std::find(pre_.begin(), pre_.end(), h) == pre_.end()) { opened = true; break; }
            if (t_ > 1.0f && opened) {
                BrainSay(std::wstring(L"「") + ic_.label + L"」帮你打开啦！");
                return finish();
            }
            if (t_ > 3.0f) {
                if (++tries_ < 2) { st_ = St::Swing; t_ = 0; clickT_ = -1.0f; break; }   
                BrainSay(L"我点了但没开…你手点一下吧");
                return finish();
            }
            break; }
        case St::Dismantle: {     
            if (dism_.step(dt)) return false;
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) sw_.input(in);   
        else if (st_ == St::Band) in.moveIn = true;

        else if (st_ == St::Align && alignDir_) { if (alignDir_ > 0) in.right = true; else in.left = true; in.sneak = alignSlow_; }   
        else if (st_ == St::Pillar) in.jump = true;   
        else if (st_ == St::Bridge) {                 
            in.back = true;                           
            in.sneak = brSt_ == 0 && PetFootRow() >= 0;   
            in.jump = PetFootRow() >= 0 && PetFootRow() < s_pillN_ - 1;
            if (bridgeDir_ > 0) in.right = true; else in.left = true;
        }
    }
private:
    
    
    bool finish() {
        g_p.headOnlyAim = false;
        g_p.bodyYawBias = 0;
        if (s_pillValid_) {
            s_dismTimer_ = 12.0f;
            Glog("[brain] dism arm col=%d rows=%d\n", s_pillCol_, s_pillN_);
        }
        return false;
    }
    enum class St { Find, Clear, Break, PreDismantle, Walk, Band, Align, Pillar, Bridge, Swing, Verify, Dismantle };
    St st_ = St::Find;
    std::wstring label_;
    std::wstring args_;
    DeskIconInfo ic_{};
    RECT irc_{};              
    int clearTries_ = 0;      
    int needN_ = 0;           
    float t_ = 0, clickT_ = -1.0f;
    int walkDir_ = 0, alignDir_ = 0, tries_ = 0, swLog_ = 0;
    bool alignSlow_ = false;
    int pillN_ = 0, pillRow_ = 0, pillPhase_ = 0, pillTries_ = 0, pillCol_ = 0;
    bool pillDone_ = false;
    int bridgeDir_ = 0;
    float bridgeT_ = 0;
    int brSt_ = 0, brNext_ = 0, bNcol_ = 0;   
    float brT_ = 0, brT2_ = 0, bLastX_ = 0, logT2_ = 0;
    bool bAimed_ = false;
    PillarDown dism_;
    SmartWalk sw_;
    std::vector<HWND> pre_;
};




class DismantleGoal : public Goal {
public:
    const char* name() const override { return "dismantle"; }
    void start() override {
        dism_.begin(s_pillCol_, s_pillN_, s_pillBand_);
        if (!dism_.active) { done_ = true; return; }        
        BrainSay(L"柱子没人用，我拆掉收拾一下～");
        Glog("[brain] dismantle idle col=%d rows=%d\n", s_pillCol_, s_pillN_);
    }
    bool tick(float dt) override {
        if (done_) return false;
        if (dism_.step(dt)) {
            BrainSay(L"收拾干净啦！");
            return false;                                    
        }
        return true;
    }
    void input(ManualInput& in) const override { (void)in; }   
private:
    PillarDown dism_;
    bool done_ = false;
};









class WinBtnGoal : public Goal {
public:
    WinBtnGoal(const std::wstring& app, int btn) : app_(app), btn_(btn) {}
    const char* name() const override {
        return btn_ == 0 ? "close_app" : btn_ == 1 ? "max_app" : "min_app";
    }
    void start() override {
        st_ = St::Find; t_ = 0; tries_ = 0; clickT_ = -1.0f; swLog_ = 0;
        exe_ = app_;
        if (exe_.rfind(L'.') == std::wstring::npos) exe_ += L".exe";
        pillN_ = pillRow_ = pillPhase_ = pillTries_ = 0; pillCol_ = 0; pillDone_ = false;
        wasZoomed_ = false; alignDir_ = 0; walkDir_ = 0;
    }
    bool tick(float dt) override {
        t_ += dt;
        switch (st_) {
        case St::Find: {
            win_ = FindBtnWindow(exe_.c_str(), app_.c_str());
            if (!win_) {
                if (t_ > 3.0f) { BrainSay(L"没看到 " + app_ + L" 的窗口呀"); return false; }
                break;
            }
            wasZoomed_ = IsZoomed(win_) != FALSE;
            if (IsIconic(win_)) {          
                BrainSay(std::wstring(L"「") + app_ + L"」最小化着呢，我先帮它还原");
                ShowWindow(win_, SW_RESTORE);
                st_ = St::WaitRestore; t_ = 0; break;
            }
            RECT wrc{};
            bool occ = GetWindowRect(win_, &wrc) != 0 && uia::Occluded(win_, wrc);
            if (occ) {                     
                bool raised = FbForceForeground(win_);
                BrainSay(raised ? std::wstring(L"「") + app_ + L"」被挡住了，我先把它搬到最前面再" + btnVerb() + L"！"
                                : std::wstring(L"「") + app_ + L"」被挡住了，我还搬不动它…点不了");
                Glog("[brain] winbtn raise %ls ok=%d\n", app_.c_str(), raised ? 1 : 0);
                if (!raised) return false;             
            } else {
                BrainSay(std::wstring(btnVerb()) + L"「" + app_ + L"」，交给我！");
            }
            st_ = St::Walk; t_ = 0; break; }
        case St::WaitRestore: {   
            if (!IsWindow(win_)) { BrainSay(L"窗口好像没了…"); return false; }
            if (!IsIconic(win_)) { st_ = St::Walk; t_ = 0; break; }
            if (t_ > 3.0f) { BrainSay(L"还原不动…你手动还原一下吧"); return false; }
            break; }
        case St::Walk: {          
            int bx, by;
            if (!BtnScreen(&bx, &by)) { BrainSay(L"窗口好像没了…"); return false; }
            float d = (float)bx - g_p.x;
            if (std::fabs(d) <= 20.0f && !sw_.busy()) {
                if (g_p.z >= 1.2f) { st_ = St::BandFg; t_ = 0; break; }   
                st_ = St::Align; t_ = 0; break;
            }
            walkDir_ = d > 0 ? 1 : -1;
            sw_.tick(dt, walkDir_);                   
            if (t_ > 12.0f) {                                   
                st_ = g_p.z >= 1.2f ? St::BandFg : St::Align; t_ = 0; break; }   
            break; }
        case St::BandFg: {        
            if (g_p.z <= 0.8f || t_ > 4.0f) { st_ = St::Align; t_ = 0; break; }
            break; }
        case St::Align: {         
            int bx, by;
            if (!BtnScreen(&bx, &by)) { BrainSay(L"窗口好像没了…"); return false; }
            g_p.AimAt((float)bx, (float)by, g_p.z - 2.010f);
            float d = (float)bx - g_p.x;
            (void)d;                                  
            alignDir_ = 0;                            
            if ((alignDir_ == 0 && g_p.AimReady()) || t_ > 8.0f) {
                if (uia::BlockAtRect(RECT{ bx - 10, by - 10, bx + 10, by + 10 }, false)) {
                    st_ = St::Break; t_ = 0; break;    
                }
                btnX_ = bx; btnY_ = by;                            
                float btnCyB = (g_worldGround - by) / PetBS();     
                pillN_ = (int)std::ceil(btnCyB - 2.1f);            
                if (pillN_ > 20) pillN_ = 20;                      
                                                                   
                if (pillN_ < 0) pillN_ = 0;
                Glog("[brain] winbtn %s btn=(%d,%d) cyB=%.2f pillN=%d\n",
                     name(), bx, by, btnCyB, pillN_);
                if (pillN_ > 0 && g_caps.pillarStep && !pillDone_) {
                    pillCol_ = g_caps.petCol ? g_caps.petCol() : 0;   
                    if (g_caps.pillarClear) g_caps.pillarClear(pillCol_, pillN_);   
                    pillRow_ = 0; pillPhase_ = 0; pillTries_ = 0;
                    st_ = St::Pillar; t_ = 0; break;
                }
                st_ = St::Swing; t_ = 0; break;
            }
            break; }
        case St::Break: {         
            int bx, by, c, r, d;
            if (!BtnScreen(&bx, &by)) { BrainSay(L"窗口好像没了…"); return false; }
            RECT br{ bx - 10, by - 10, bx + 10, by + 10 };
            if (!uia::FindCoveringBlock(br, false, &c, &r, &d)) { st_ = St::Align; t_ = 0; break; }   
            if (!AiInReach(c, r, d)) {   
                Glog("[brain] winbtn block out of reach c=%d r=%d, skip clear\n", c, r);
                st_ = St::Align; t_ = 0; break;
            }
            g_p.AimAt(BlockX0(c) + PetBS() * 0.5f, BlockTopY(r) + PetBS() * 0.5f, 0.0f);
            if ((g_p.AimReady() || t_ > 0.8f) && g_caps.breakAt(c, r, false)) {
                Glog("[brain] winbtn block broken c=%d r=%d\n", c, r);
                t_ = 0;                              
            }
            if (t_ > 12.0f) { BrainSay(L"挡着的方块拆不动…点不了按钮"); return false; }
            break; }
        case St::Pillar: {        
            if (!g_caps.pillarStep) { st_ = St::Swing; t_ = 0; break; }
            if (pillRow_ >= pillN_) { pillDone_ = true; st_ = St::Align; t_ = 0; break; }
            if (pillPhase_ == 0) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                pillPhase_ = 1; t_ = 0; break;
            }
            if (pillPhase_ == 1) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                int r = g_caps.pillarStep(pillCol_, pillRow_, 0);   
                if (r == 1) { Glog("[brain] pillar row=%d placed\n", pillRow_);
                              pillPhase_ = 2; t_ = 0; break; }
                if (r == -2) { BrainSay(L"手头没方块…踮脚帮你点吧"); st_ = St::Swing; t_ = 0; break; }
                if (r == -1 && (g_p.onGround || t_ > 1.5f)) {
                    
                    if (g_caps.blockAt && g_caps.breakAt &&
                        g_caps.blockAt(pillCol_, pillRow_, 0) >= 0 &&
                        g_caps.breakAt(pillCol_, pillRow_, false)) {
                        Glog("[brain] pillar row=%d occupied, broke & retry\n", pillRow_);
                        pillPhase_ = 0; t_ = 0; break;
                    }
                    if (++pillTries_ >= 4) {
                        BrainSay(L"这里搭不起来…直接帮你点吧");
                        st_ = St::Swing; t_ = 0; break;
                    }
                    pillPhase_ = 0; t_ = 0; break;
                }
                if (t_ > 2.0f) {
                    if (++pillTries_ >= 4) {
                        BrainSay(L"这里搭不起来…直接帮你点吧");
                        st_ = St::Swing; t_ = 0; break;
                    }
                    pillPhase_ = 0; t_ = 0;
                }
                break; }
            if (pillPhase_ == 2) {    
                                      
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround) {
                    Glog("[brain] pillar row=%d landed\n", pillRow_ + 1);
                    pillRow_++; pillPhase_ = 0; t_ = 0; break;
                }
                if (t_ > 2.5f) { pillPhase_ = 0; t_ = 0; }            
                break; }
            break; }
        case St::Swing: {         
                                  
            if (clickT_ < 0) {
                int bx, by;
                if (!BtnScreen(&bx, &by)) { BrainSay(L"窗口好像没了…"); return false; }
                g_p.Swing(); clickT_ = 0.0f; swLog_ = 0; break;
            }
            float at = g_p.GetPose().attackTime;
            if (swLog_++ < 8) Glog("[brain] swing t=%.2f at=%.3f\n", t_, at);
            if (clickT_ == 0.0f && (at >= 0.5f || t_ > 0.55f)) {   
                clickT_ = 0.01f;
                
                
                
                UINT m = btn_ == 0 ? WM_CLOSE : WM_SYSCOMMAND;
                WPARAM wp = btn_ == 0 ? 0
                          : btn_ == 1 ? (wasZoomed_ ? SC_RESTORE : SC_MAXIMIZE)
                                      : SC_MINIMIZE;
                PostMessageW(win_, m, wp, 0);
                Glog("[brain] %s msg=%s sent at=%.2f\n", name(),
                     btn_ == 0 ? "WM_CLOSE" : (btn_ == 1 ? (wasZoomed_ ? "SC_RESTORE" : "SC_MAXIMIZE")
                                                         : "SC_MINIMIZE"), at);
            }
            if (t_ > 0.6f) { st_ = St::Verify; t_ = 0; break; }
            break; }
        case St::Verify: {        
            if (t_ > 1.5f) {
                bool ok = btn_ == 0 ? (!IsWindow(win_) || !IsWindowVisible(win_))
                        : btn_ == 1 ? (IsZoomed(win_) != wasZoomed_)
                                    : (IsIconic(win_) != FALSE);
                if (ok) {
                    BrainSay(btn_ == 0 ? L"窗口帮你关掉啦！"
                            : btn_ == 1 ? (wasZoomed_ ? L"窗口帮你还原啦！" : L"窗口帮你放大啦！")
                                        : L"窗口帮你收起来啦！");
                    return finish();
                }
                if (++tries_ < 2) { st_ = St::Swing; t_ = 0; clickT_ = -1.0f; break; }   
                BrainSay(L"点了没反应…你手点一下吧");
                return finish();
            }
            break; }
        case St::Dismantle: {     
            if (dism_.step(dt)) return false;
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) sw_.input(in);   
        else if (st_ == St::BandFg) in.moveOut = true;   
        else if (st_ == St::Align && alignDir_) { if (alignDir_ > 0) in.right = true; else in.left = true; in.sneak = alignSlow_; }   
        else if (st_ == St::Pillar) in.jump = true;   
    }
private:
    
    bool BtnScreen(int* bx, int* by) {
        if (!IsWindow(win_)) return false;
        RECT r{};
        if (FAILED(DwmGetWindowAttribute(win_, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
            GetWindowRect(win_, &r);
        float s = (float)GetDpiForWindow(win_) / 96.0f;
        int bw = (int)std::lround(46.0f * s), bh = (int)std::lround(33.0f * s);
        *bx = r.right - (int)std::lround(bw * (0.5f + btn_));
        *by = r.top + bh / 2;
        return true;
    }
    const wchar_t* btnVerb() const {
        return btn_ == 0 ? L"去关掉" : btn_ == 1 ? L"去放大" : L"去收起";
    }
    
    bool finish() {
        if (pillRow_ > 0 && !dism_.active) {
            dism_.begin(pillCol_, pillRow_, 0);           
            st_ = St::Dismantle; t_ = 0;
            Glog("[brain] dismantle col=%d rows=%d deep=0\n", pillCol_, pillRow_);
            return true;                                  
        }
        return false;
    }
    enum class St { Find, WaitRestore, Walk, BandFg, Align, Break, Pillar, Swing, Verify, Dismantle };
    St st_ = St::Find;
    std::wstring app_, exe_;
    HWND win_ = nullptr;
    float t_ = 0, clickT_ = -1.0f;
    int btn_ = 0, walkDir_ = 0, alignDir_ = 0, tries_ = 0, swLog_ = 0;
    bool alignSlow_ = false;
    int btnX_ = 0, btnY_ = 0;
    int pillN_ = 0, pillRow_ = 0, pillPhase_ = 0, pillTries_ = 0, pillCol_ = 0;
    bool pillDone_ = false, wasZoomed_ = false;
    PillarDown dism_;
    SmartWalk sw_;
};

} 



namespace pillarreg {
int  Col() { return s_pillCol_; }
int  N() { return s_pillN_; }
int  Band() { return s_pillBand_; }
bool Valid() { return s_pillValid_; }
void Set(int col, int n, int band) { s_pillCol_ = col; s_pillN_ = n; s_pillBand_ = band; s_pillValid_ = n > 0; }
void Touch() { s_dismTimer_ = -1; }
void Invalidate() { s_pillValid_ = false; s_dismTimer_ = -1; }
void ArmRecycle() { if (s_pillValid_) s_dismTimer_ = 12.0f; }
}



void OpenIconIdleTick(float dt) {
    int& retry = PillCur().retry;   
    if (s_dismTimer_ < 0) return;
    s_dismTimer_ -= dt;
    if (s_dismTimer_ > 0) return;
    s_dismTimer_ = -1;
    int pc = g_caps.petCol ? g_caps.petCol() : -999, fr = PetFootRow();
    if (pc == s_pillCol_ && fr == s_pillN_ - 1) {
        retry = 0;
        Glog("[brain] dism fire pc=%d/%d fr=%d/%d\n", pc, s_pillCol_, fr, s_pillN_ - 1);
        g_brain.enqueue(new DismantleGoal());
        return;
    }
    
    
    
    if (++retry < 3) s_dismTimer_ = 4.0f;
    else {
        retry = 0;
        Glog("[brain] dism give up pc=%d/%d fr=%d/%d (柱留场)\n",
             pc, s_pillCol_, fr, s_pillN_ - 1);
        s_pillValid_ = false;
    }
}


static Goal* LaunchAppMake(const wchar_t* arg) {
    if (!arg[0]) return nullptr;
    return new LaunchAppGoal(arg);
}
static Goal* OpenIconMake(const wchar_t* arg) {
    if (!arg[0]) return nullptr;
    return new OpenIconGoal(arg);
}
static Goal* WinBtnMake(const wchar_t* arg, int btn) {
    if (!arg[0]) return nullptr;
    return new WinBtnGoal(arg, btn);
}
static Goal* CloseAppMake(const wchar_t* arg) { return WinBtnMake(arg, 0); }
static Goal* MaxAppMake(const wchar_t* arg)   { return WinBtnMake(arg, 1); }
static Goal* MinAppMake(const wchar_t* arg)   { return WinBtnMake(arg, 2); }
PET_SKILL(launch_app, "launch_app", "走到应用窗前挥手并激活（未运行则启动）", "应用名", "desktop", LaunchAppMake)
PET_SKILL(open_icon,  "open_icon",  "走到桌面图标前点开它", "图标名", "desktop", OpenIconMake)
PET_SKILL(close_app,  "close_app",  "走到窗口右上角，搭上去点 X 关掉它", "应用名", "desktop", CloseAppMake)
PET_SKILL(max_app,    "max_app",    "走到窗口右上角，搭上去点放大/还原", "应用名", "desktop", MaxAppMake)
PET_SKILL(min_app,    "min_app",    "走到窗口右上角，搭上去点最小化", "应用名", "desktop", MinAppMake)
