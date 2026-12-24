




#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>          
#include <dwmapi.h>
#include <uiautomation.h>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "uia.h"
#include "skill.h"
#include "skills_common.h"
#include "globals.h"
#include "brain.h"
#include "llm.h"
#include "log.h"
#include "overlay.h"
#include "skillmem.h"

namespace uia {




static IUIAutomation* g_uia = nullptr;

bool Init() {
    if (g_uia) return true;
    
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HRESULT hr = CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IUIAutomation, (void**)&g_uia);
    if (FAILED(hr)) { g_uia = nullptr; Glog("[uia] CoCreateInstance fail 0x%08lX\n", (unsigned long)hr); }
    return !!g_uia;
}





static const wchar_t* StrIStr(const wchar_t* hay, const wchar_t* needle) {
    if (!*needle) return hay;
    for (; *hay; ++hay) {
        const wchar_t* a = hay, * b = needle;
        while (*a && *b && towlower(*a) == towlower(*b)) { ++a; ++b; }
        if (!*b) return hay;
    }
    return nullptr;
}
struct FindCtx { const wchar_t* exe; const wchar_t* title; HWND exeHit = nullptr, titleHit = nullptr; };
static BOOL CALLBACK EnumFindProc(HWND h, LPARAM lp) {
    auto* c = (FindCtx*)lp;
    if (!IsWindowVisible(h)) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (!wcsncmp(cls, L"PET_", 4) || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd"))
        return TRUE;
    if (!c->exeHit && c->exe[0]) {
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
HWND FindWindowForUiA(const wchar_t* exe, const wchar_t* title) {
    if (!exe && !title) return nullptr;
    FindCtx c{ exe ? exe : L"", title ? title : L"" };
    EnumWindows(EnumFindProc, (LPARAM)&c);
    return c.exeHit ? c.exeHit : c.titleHit;
}








static bool RootIsPet(HWND r) {
    wchar_t cls[32]{};
    GetClassNameW(r, cls, 32);
    return !wcsncmp(cls, L"PET_", 4);
}
static bool IsDesktopRoot(HWND r) {           
    wchar_t cls[32]{};
    GetClassNameW(r, cls, 32);
    return !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW");
}


static RECT VirtualRect() {
    return RECT{ GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                 GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                 GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) };
}
static bool SampleOccluded(HWND root, bool (*isVisRoot)(HWND), const RECT& rc) {
    RECT vs = VirtualRect(), vrc{};
    if (!IntersectRect(&vrc, &rc, &vs)) return false;
    int hit = 0;
    for (int iy = 0; iy < 5; ++iy) {
        for (int ix = 0; ix < 5; ++ix) {
            POINT pt{ vrc.left + (vrc.right - vrc.left) * (ix * 2 + 1) / 10,
                      vrc.top + (vrc.bottom - vrc.top) * (iy * 2 + 1) / 10 };
            HWND h = WindowFromPoint(pt);
            if (!h) continue;
            HWND r = GetAncestor(h, GA_ROOT);
            if (RootIsPet(r)) continue;                 
            if (r == root || (isVisRoot && isVisRoot(r))) ++hit;
        }
    }
    return hit * 2 < 25;                                
}




bool FindCoveringBlock(const RECT& rc, bool inclBg, int* col, int* row, int* deep) {
    if (!g_caps.blockAt) return false;
    float bs = PetBS();
    int c0 = (int)std::floor((rc.left - g_worldOx) / bs - 1.0f) + 1;    
    int c1 = (int)std::ceil((rc.right - g_worldOx) / bs) - 1;           
    int r0 = (int)std::floor((g_worldGround - rc.bottom) / bs - 1.0f) + 1;
    int r1 = (int)std::ceil((g_worldGround - rc.top) / bs) - 1;
    for (int bd = 0; bd < (inclBg ? 2 : 1); ++bd)                   
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c)
                if (g_caps.blockAt(c, r, bd) >= 0) {
                    if (col) *col = c;
                    if (row) *row = r;
                    if (deep) *deep = bd;
                    return true;
                }
    return false;
}
bool BlockAtRect(const RECT& rc, bool inclBg) {
    return FindCoveringBlock(rc, inclBg, nullptr, nullptr, nullptr);
}


HWND Occluder(const RECT& rc, HWND exclude) {
    RECT vs = VirtualRect(), vrc{};
    if (!IntersectRect(&vrc, &rc, &vs)) return nullptr;
    for (int iy = 0; iy < 5; ++iy) {
        for (int ix = 0; ix < 5; ++ix) {
            POINT pt{ vrc.left + (vrc.right - vrc.left) * (ix * 2 + 1) / 10,
                      vrc.top + (vrc.bottom - vrc.top) * (iy * 2 + 1) / 10 };
            HWND h = WindowFromPoint(pt);
            if (!h) continue;
            HWND r = GetAncestor(h, GA_ROOT);
            if (r == exclude || RootIsPet(r) || IsDesktopRoot(r)) continue;
            return r;
        }
    }
    return nullptr;
}
bool Occluded(HWND target, const RECT& rc) {
    if (!target || !IsWindow(target) || IsIconic(target)) return false;
    return SampleOccluded(GetAncestor(target, GA_ROOT), nullptr, rc)
        || BlockAtRect(rc, false);                    
}

bool DesktopOccluded(const RECT& rc) {
    return SampleOccluded(nullptr, IsDesktopRoot, rc)
        || BlockAtRect(rc, true);                     
}



static bool WindowFullyVisible(HWND hwnd) {
    RECT rc{}, vs = VirtualRect(), vrc{};
    if (!GetWindowRect(hwnd, &rc) || !IntersectRect(&vrc, &rc, &vs)) return true;
    HWND root = GetAncestor(hwnd, GA_ROOT);
    for (int iy = 0; iy < 5; ++iy) {
        for (int ix = 0; ix < 5; ++ix) {
            POINT pt{ vrc.left + (vrc.right - vrc.left) * (ix * 2 + 1) / 10,
                      vrc.top + (vrc.bottom - vrc.top) * (iy * 2 + 1) / 10 };
            HWND h = WindowFromPoint(pt);
            if (!h || GetAncestor(h, GA_ROOT) != root) return false;
        }
    }
    return true;
}
static bool WindowOccluded(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    return !WindowFullyVisible(hwnd);
}





static std::string BstrToUtf8(BSTR b, size_t cap) {   
    if (!b || !*b) return "";
    int wl = (int)SysStringLen(b);
    int need = WideCharToMultiByte(CP_UTF8, 0, b, wl, nullptr, 0, nullptr, nullptr);
    if (need <= 0) return "";
    std::string s((size_t)need, 0);
    WideCharToMultiByte(CP_UTF8, 0, b, wl, s.data(), need, nullptr, nullptr);
    if (s.size() > cap) { s.resize(cap); s += "…"; }
    for (char& ch : s) if (ch == '\t' || ch == '\n' || ch == '[' || ch == ']') ch = ' ';
    return s;
}
static std::string TypeShort(int ct) {
    switch (ct) {
    case UIA_ButtonControlTypeId:        return "Button";
    case UIA_CheckBoxControlTypeId:      return "CheckBox";
    case UIA_ComboBoxControlTypeId:      return "ComboBox";
    case UIA_EditControlTypeId:          return "Edit";
    case UIA_HyperlinkControlTypeId:     return "Link";
    case UIA_ListItemControlTypeId:      return "ListItem";
    case UIA_ListControlTypeId:          return "List";
    case UIA_MenuControlTypeId:          return "Menu";
    case UIA_MenuBarControlTypeId:       return "MenuBar";
    case UIA_MenuItemControlTypeId:      return "MenuItem";
    case UIA_RadioButtonControlTypeId:   return "Radio";
    case UIA_SliderControlTypeId:        return "Slider";
    case UIA_SpinnerControlTypeId:       return "Spinner";
    case UIA_TabControlTypeId:           return "Tab";
    case UIA_TabItemControlTypeId:       return "TabItem";
    case UIA_TextControlTypeId:          return "Text";
    case UIA_TreeControlTypeId:          return "Tree";
    case UIA_TreeItemControlTypeId:      return "TreeItem";
    case UIA_GroupControlTypeId:         return "Group";
    case UIA_DocumentControlTypeId:      return "Document";
    case UIA_SplitButtonControlTypeId:   return "SplitBtn";
    case UIA_WindowControlTypeId:        return "Window";
    case UIA_PaneControlTypeId:          return "Pane";
    case UIA_TableControlTypeId:         return "Table";
    case UIA_TitleBarControlTypeId:      return "TitleBar";
    case UIA_ScrollBarControlTypeId:     return "ScrollBar";
    case UIA_ImageControlTypeId:         return "Image";
    default:                           return "Obj";
    }
}

static std::string RidOf(IUIAutomationElement* el) {
    SAFEARRAY* psa = nullptr;
    std::string s;
    if (SUCCEEDED(el->GetRuntimeId(&psa)) && psa) {
        LONG ub = -1;
        SafeArrayGetUBound(psa, 1, &ub);
        char buf[16];
        for (LONG i = 0; i <= ub; ++i) {
            LONG idx[1] = { i }; int val = 0;
            if (FAILED(SafeArrayGetElement(psa, idx, &val))) continue;
            if (i) s += '.';
            snprintf(buf, 16, "%d", val);
            s += buf;
        }
        SafeArrayDestroy(psa);
    }
    return s;
}

static std::string ActionsOf(IUIAutomationElement* el) {
    std::string s;
    IUnknown* unk = nullptr;
    if (SUCCEEDED(el->GetCurrentPattern(UIA_InvokePatternId, &unk)) && unk) { s += " click"; unk->Release(); }
    if (SUCCEEDED(el->GetCurrentPattern(UIA_TogglePatternId, &unk)) && unk) { s += " toggle"; unk->Release(); }
    if (SUCCEEDED(el->GetCurrentPattern(UIA_ExpandCollapsePatternId, &unk)) && unk) { s += " expand"; unk->Release(); }
    if (SUCCEEDED(el->GetCurrentPattern(UIA_SelectionItemPatternId, &unk)) && unk) { s += " select"; unk->Release(); }
    if (SUCCEEDED(el->GetCurrentPattern(UIA_ScrollPatternId, &unk)) && unk) { s += " scroll"; unk->Release(); }
    if (SUCCEEDED(el->GetCurrentPattern(UIA_ValuePatternId, &unk)) && unk) {
        auto* vp = (IUIAutomationValuePattern*)unk;
        BOOL wr = FALSE;
        vp->get_CurrentIsReadOnly(&wr);
        if (!wr) s += " set";                      
        unk->Release();
    }
    return s;
}


static std::string ValueOf(IUIAutomationElement* el, int ct) {
    if (ct == UIA_SliderControlTypeId || ct == UIA_SpinnerControlTypeId) {   
        std::string s;
        IUnknown* unk = nullptr;
        if (SUCCEEDED(el->GetCurrentPattern(UIA_RangeValuePatternId, &unk)) && unk) {
            double v = 0;
            if (SUCCEEDED(((IUIAutomationRangeValuePattern*)unk)->get_CurrentValue(&v))) {
                char buf[32];
                snprintf(buf, 32, "%g", v);
                s = buf;
            }
            unk->Release();
        }
        return s;
    }
    size_t cap = 40;
    if (ct == UIA_DocumentControlTypeId || ct == UIA_TextControlTypeId) cap = 200;
    else if (ct != UIA_EditControlTypeId && ct != UIA_ComboBoxControlTypeId &&
             ct != UIA_TreeItemControlTypeId && ct != UIA_ListItemControlTypeId) return "";
    IUnknown* unk = nullptr;
    if (FAILED(el->GetCurrentPattern(UIA_ValuePatternId, &unk)) || !unk) {
        
        if (ct != UIA_DocumentControlTypeId && ct != UIA_TextControlTypeId) return "";
        auto* tp = (IUIAutomationTextPattern*)unk;
        IUIAutomationTextRange* tr = nullptr;
        std::string s;
        if (tp && SUCCEEDED(tp->get_DocumentRange(&tr)) && tr) {
            BSTR b = nullptr;
            if (SUCCEEDED(tr->GetText(200, &b))) { s = BstrToUtf8(b, 200); SysFreeString(b); }
            tr->Release();
        }
        if (unk) unk->Release();
        return s;
    }
    auto* vp = (IUIAutomationValuePattern*)unk;
    BSTR b = nullptr;
    std::string s;
    if (SUCCEEDED(vp->get_CurrentValue(&b))) { s = BstrToUtf8(b, cap); SysFreeString(b); }
    unk->Release();
    return s;
}


static std::string NameOf(IUIAutomationElement* el, BSTR nm) {
    std::string s;
    if (nm) { s = BstrToUtf8(nm, 60); SysFreeString(nm); }
    if (!s.empty()) return s;
    BSTR b = nullptr;
    if (SUCCEEDED(el->get_CurrentHelpText(&b)) && b) { s = BstrToUtf8(b, 60); SysFreeString(b); }
    if (!s.empty()) return s;
    b = nullptr;
    if (SUCCEEDED(el->get_CurrentAutomationId(&b)) && b) { s = "aid:" + BstrToUtf8(b, 48); SysFreeString(b); }
    return s;
}

static bool DecorType(int ct) {
    return ct == UIA_PaneControlTypeId || ct == UIA_GroupControlTypeId ||
           ct == UIA_ImageControlTypeId || ct == UIA_CustomControlTypeId ||
           ct == UIA_ScrollBarControlTypeId || ct == UIA_TitleBarControlTypeId ||
           ct == UIA_ThumbControlTypeId || ct == UIA_TextControlTypeId;
}








static std::wstring AppOf(HWND h) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return L"";
    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!ph) return L"";
    wchar_t path[MAX_PATH]{};
    DWORD sz = MAX_PATH;
    std::wstring out;
    if (QueryFullProcessImageNameW(ph, 0, path, &sz)) {
        const wchar_t* base = wcsrchr(path, L'\\');
        out = base ? base + 1 : path;
    }
    CloseHandle(ph);
    return out;
}

static std::wstring ElemDesc(IUIAutomationElement* el) {
    int ct = 0;
    if (FAILED(el->get_CurrentControlType(&ct))) ct = 0;
    std::string ts = TypeShort(ct);
    std::wstring s(ts.begin(), ts.end());
    BSTR b = nullptr;
    if (SUCCEEDED(el->get_CurrentName(&b)) && b && *b) {
        std::wstring nm(b, SysStringLen(b));
        if (nm.size() > 20) nm.resize(20);
        s += L" \"" + nm + L"\"";
    }
    if (b) SysFreeString(b);
    return s;
}



static RECT g_dumpWinRc{};
static bool g_dumpHaveWinRc = false;
static std::string g_dumpFocRid;



static std::string ZoneTag(const RECT& r) {
    if (!g_dumpHaveWinRc) return "";
    int ww = g_dumpWinRc.right - g_dumpWinRc.left;
    int wh = g_dumpWinRc.bottom - g_dumpWinRc.top;
    int ew = r.right - r.left, eh = r.bottom - r.top;
    if (ww <= 0 || wh <= 0 || ew <= 0 || eh <= 0) return "";
    if (ew > ww * 3 / 5 && eh > wh * 3 / 5) return "";   
    float cx = ((r.left + r.right) * 0.5f - g_dumpWinRc.left) / (float)ww;
    float cy = ((r.top + r.bottom) * 0.5f - g_dumpWinRc.top) / (float)wh;
    const char* v = cy < 0.22f ? "顶" : (cy > 0.78f ? "底" : "");
    const char* h = cx < 0.25f ? "左" : (cx > 0.75f ? "右" : "");
    std::string s;
    if (v[0]) s = v;
    if (h[0]) { if (!s.empty()) s += "·"; s += h; }
    return s;
}

static void WalkDump(IUIAutomationTreeWalker* wk, IUIAutomationElement* el,
                     int depth, int& count, int& visited, std::string& out,
                     HWND hwnd, bool occWin,
                     std::vector<overlay::Box>* boxes) {
    if (!el) return;
    if (++visited > 900 || count >= 200) { el->Release(); return; }
    std::string rid = RidOf(el);
    int ct = 0;
    el->get_CurrentControlType(&ct);
    BOOL enabled = TRUE;
    el->get_CurrentIsEnabled(&enabled);
    BSTR nm = nullptr;
    el->get_CurrentName(&nm);
    std::wstring wname = nm ? nm : L"";               
    std::string name = NameOf(el, nm);
    bool skip = name.empty() && DecorType(ct);        
    std::string val;
    if (skip && ct == UIA_TextControlTypeId) {        
        val = ValueOf(el, ct);
        if (!val.empty()) skip = false;
    }
    if (!skip && !rid.empty()) {
        ++count;
        RECT rc{};
        
        bool haveRc = ElementRect(el, &rc);
        bool occ = haveRc && occWin && Occluded(hwnd, rc);   
        if (boxes && haveRc) {                        
            std::string ts = TypeShort(ct);           
            std::wstring lab(ts.begin(), ts.end());
            if (!wname.empty()) lab += L" " + wname.substr(0, 6);
            boxes->push_back({ rc, lab, occ });
        }
        std::string line = "[";
        line += rid;
        line += "] ";
        line += TypeShort(ct);
        if (!name.empty()) { line += " \""; line += name; line += "\""; }
        if (!enabled) line += " [灰]";
        if (val.empty()) val = ValueOf(el, ct);
        if (!val.empty()) { line += " =\""; line += val; line += "\""; }
        std::string act = ActionsOf(el);
        if (!act.empty()) { line += " ("; line += act.substr(1); line += ")"; }
        if (occ) line += " [挡]";                     
        
        
        std::string zone = haveRc ? ZoneTag(rc) : "";
        if (!zone.empty()) { line += " ["; line += zone; line += "]"; }
        if (!g_dumpFocRid.empty() && rid == g_dumpFocRid) line += " [焦点]";
        line += "\n";
        for (int i = 0; i < depth; ++i) line.insert(0, 2, ' ');   
        out += line;
    }
    int nd = skip ? depth : depth + 1;                
    if (nd > 8) { el->Release(); return; }
    
    
    
    
    const int kSibCap = 5;
    int lastCt = -1, dupRun = 0;
    IUIAutomationElement* ch = nullptr;
    if (FAILED(wk->GetFirstChildElement(el, &ch)) || !ch) { el->Release(); return; }
    while (ch && count < 200 && visited < 900) {
        IUIAutomationElement* next = nullptr;
        if (FAILED(wk->GetNextSiblingElement(ch, &next))) next = nullptr;
        int cct = 0;
        ch->get_CurrentControlType(&cct);
        if (cct == lastCt) ++dupRun; else { lastCt = cct; dupRun = 0; }
        if (dupRun < kSibCap) {
            WalkDump(wk, ch, nd, count, visited, out, hwnd, occWin, boxes);   
        } else {
            if (dupRun == kSibCap) {              
                ++count;
                std::string line = "…（其余同类项省略）\n";
                for (int i = 0; i < nd; ++i) line.insert(0, 2, ' ');
                out += line;
            }
            ch->Release();                        
        }
        ch = next;
    }
    if (ch) ch->Release();
    el->Release();
}
std::string Dump(HWND hwnd) {
    if (!Init()) return "（UIA 初始化失败，这窗口我摸不了）";
    IUIAutomationElement* root = nullptr;
    if (FAILED(g_uia->ElementFromHandle(hwnd, &root)) || !root)
        return "（窗口句柄失效了，重新 SEE 一下）";
    IUIAutomationTreeWalker* wk = nullptr;
    if (FAILED(g_uia->get_ControlViewWalker(&wk)) || !wk) { root->Release(); return "（UIA walker 拿不到）"; }
    std::string out;
    int count = 0, visited = 0;
    
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &g_dumpWinRc, sizeof(g_dumpWinRc))))
        g_dumpHaveWinRc = GetWindowRect(hwnd, &g_dumpWinRc) != FALSE;
    else g_dumpHaveWinRc = true;
    g_dumpFocRid.clear();
    {
        IUIAutomationElement* foc = nullptr;
        if (SUCCEEDED(g_uia->GetFocusedElement(&foc)) && foc) {
            UIA_HWND fw = nullptr;
            foc->get_CurrentNativeWindowHandle(&fw);
            if ((HWND)fw == hwnd) g_dumpFocRid = RidOf(foc);   
            foc->Release();
        }
    }
    
    
    std::vector<overlay::Box> boxes;
    std::vector<overlay::Box>* boxp = overlay::On() ? &boxes : nullptr;
    bool occWin = WindowOccluded(hwnd);
    WalkDump(wk, root, 0, count, visited, out, hwnd, occWin, boxp);
    overlay::SetUiA(hwnd, boxes);   
    if (count >= 200 || visited > 900) out += "（元素太多，只看到这）\n";
    wk->Release();
    root->Release();
    
    {
        std::wstring mem = skillmem::ForApp(AppOf(hwnd), 8);
        if (!mem.empty()) out += llm::WideToUtf8(mem);
    }
    
    Glog("[uia] dump hwnd=%p nodes=%d bytes=%u\n%s\n", (void*)hwnd, count, (unsigned)out.size(), out.c_str());
    return out;
}




static bool FindByRid(IUIAutomationTreeWalker* wk, IUIAutomationElement* el,
                      const std::string& rid, int& count, IUIAutomationElement** out) {
    if (!el) return false;
    ++count;
    bool hit = RidOf(el) == rid;
    if (hit) { *out = el; return true; }         
    IUIAutomationElement* ch = nullptr;
    if (FAILED(wk->GetFirstChildElement(el, &ch)) || !ch) { el->Release(); return false; }
    while (ch && count < 900) {
        IUIAutomationElement* next = nullptr;
        if (FAILED(wk->GetNextSiblingElement(ch, &next))) next = nullptr;
        if (FindByRid(wk, ch, rid, count, out)) { if (next) next->Release(); el->Release(); return true; }
        ch = next;
    }
    if (ch) ch->Release();
    el->Release();
    return false;
}







static IUnknown* GetPat(IUIAutomationElement* el, int pid) {   
    IUnknown* unk = nullptr;
    if (FAILED(el->GetCurrentPattern(pid, &unk))) return nullptr;
    return unk;
}
static HRESULT DoDefault(IUIAutomationElement* el) {           
    IUnknown* unk = GetPat(el, UIA_LegacyIAccessiblePatternId);
    if (!unk) return E_FAIL;
    HRESULT hr = ((IUIAutomationLegacyIAccessiblePattern*)unk)->DoDefaultAction();
    unk->Release();
    return hr;
}

static HWND FocusChildOf(HWND root) {
    DWORD tid = GetWindowThreadProcessId(root, nullptr);
    GUITHREADINFO gi{};
    gi.cbSize = sizeof(gi);
    if (GetGUIThreadInfo(tid, &gi) && gi.hwndFocus &&
        (gi.hwndFocus == root || IsChild(root, gi.hwndFocus)))
        return gi.hwndFocus;
    return root;
}

struct KeyEnt { const wchar_t* name; UINT vk; bool ch; wchar_t c; };
static const KeyEnt kKeys[] = {
    { L"enter", VK_RETURN, true, L'\r' },  { L"return", VK_RETURN, true, L'\r' },
    { L"esc", VK_ESCAPE, false, 0 },       { L"escape", VK_ESCAPE, false, 0 },
    { L"tab", VK_TAB, true, L'\t' },       { L"space", VK_SPACE, true, L' ' },
    { L"backspace", VK_BACK, false, 0 },   { L"back", VK_BACK, false, 0 },
    { L"delete", VK_DELETE, false, 0 },    { L"del", VK_DELETE, false, 0 },
    { L"up", VK_UP, false, 0 },            { L"down", VK_DOWN, false, 0 },
    { L"left", VK_LEFT, false, 0 },        { L"right", VK_RIGHT, false, 0 },
    { L"home", VK_HOME, false, 0 },        { L"end", VK_END, false, 0 },
    { L"pageup", VK_PRIOR, false, 0 },     { L"pgup", VK_PRIOR, false, 0 },
    { L"pagedown", VK_NEXT, false, 0 },    { L"pgdn", VK_NEXT, false, 0 },
};
static void PostKey(HWND to, UINT vk, bool ch, wchar_t c) {
    PostMessageW(to, WM_KEYDOWN, vk, 0);
    if (ch) PostMessageW(to, WM_CHAR, c, 0);
    Sleep(15);
    PostMessageW(to, WM_KEYUP, vk, 0);
}
static void TypeChars(HWND to, const wchar_t* text) {          
    for (const wchar_t* p = text; *p && p - text < 256; ++p) {
        if (*p == L'\t') { PostKey(to, VK_TAB, false, 0); continue; }
        PostMessageW(to, WM_CHAR, *p == L'\n' ? L'\r' : *p, 0);
        Sleep(5);
    }
}

static bool WalkScroll(IUIAutomationTreeWalker* wk, IUIAutomationElement* el,
                       int& visited, IUIAutomationElement** out) {
    if (!el) return false;
    if (++visited > 400) { el->Release(); return false; }
    IUnknown* unk = GetPat(el, UIA_ScrollPatternId);
    if (unk) { unk->Release(); *out = el; return true; }
    IUIAutomationElement* ch = nullptr;
    if (FAILED(wk->GetFirstChildElement(el, &ch)) || !ch) { el->Release(); return false; }
    while (ch && visited < 400) {
        IUIAutomationElement* next = nullptr;
        if (FAILED(wk->GetNextSiblingElement(ch, &next))) next = nullptr;
        if (WalkScroll(wk, ch, visited, out)) { if (next) next->Release(); el->Release(); return true; }
        ch = next;
    }
    if (ch) ch->Release();
    el->Release();
    return false;
}


struct HintHit { IUIAutomationElement* el = nullptr; int rank = 9; size_t len = ~(size_t)0; };
static void WalkHint(IUIAutomationTreeWalker* wk, IUIAutomationElement* el,
                     const std::wstring& k, int& visited, HintHit& best) {
    if (!el) return;
    if (++visited > 900) { el->Release(); return; }
    BSTR nm = nullptr, aid = nullptr;
    el->get_CurrentName(&nm);
    el->get_CurrentAutomationId(&aid);
    std::wstring wn = nm ? nm : L"", wa = aid ? aid : L"";
    if (nm) SysFreeString(nm);
    if (aid) SysFreeString(aid);
    if (!wn.empty() || !wa.empty()) {
        _wcslwr(wn.data());
        _wcslwr(wa.data());
        int r = 9;
        if (!wn.empty() && wn == k) r = 0;
        else if (wn.find(k) != std::wstring::npos) r = 1;
        else if (wa.find(k) != std::wstring::npos) r = 2;
        if (r < best.rank || (r == best.rank && best.el && wn.size() < best.len)) {
            if (best.el) best.el->Release();
            best.el = el;
            best.rank = r;
            best.len = wn.size();
        }
    }
    IUIAutomationElement* ch = nullptr;
    if (SUCCEEDED(wk->GetFirstChildElement(el, &ch)) && ch) {
        while (ch && visited < 900) {
            IUIAutomationElement* next = nullptr;
            if (FAILED(wk->GetNextSiblingElement(ch, &next))) next = nullptr;
            WalkHint(wk, ch, k, visited, best);
            ch = next;
        }
        if (ch) ch->Release();
    }
    if (el != best.el) el->Release();
}

static void WalkNear(IUIAutomationTreeWalker* wk, IUIAutomationElement* el,
                     int& visited, int& n, std::string& out) {
    if (!el) return;
    if (++visited > 900 || n >= 14) { el->Release(); return; }
    std::string rid = RidOf(el);
    int ct = 0;
    el->get_CurrentControlType(&ct);
    BSTR nm = nullptr;
    el->get_CurrentName(&nm);
    std::string name = BstrToUtf8(nm, 40);
    if (nm) SysFreeString(nm);
    if (!rid.empty() && !name.empty()) {
        std::string line = "[" + rid + "] " + TypeShort(ct) + " \"" + name + "\"";
        std::string act = ActionsOf(el);
        if (!act.empty()) line += " (" + act.substr(1) + ")";
        line += "\n";
        out += line;
        ++n;
    }
    IUIAutomationElement* ch = nullptr;
    if (FAILED(wk->GetFirstChildElement(el, &ch)) || !ch) { el->Release(); return; }
    while (ch && n < 14 && visited < 900) {
        IUIAutomationElement* next = nullptr;
        if (FAILED(wk->GetNextSiblingElement(ch, &next))) next = nullptr;
        WalkNear(wk, ch, visited, n, out);
        ch = next;
    }
    if (ch) ch->Release();
    el->Release();
}
static std::string g_lastResult = "OK";   
std::string LastResult() { return g_lastResult; }
static void SetLast(bool ok, const std::string& text) { g_lastResult = ok ? "OK" : text; }



IUIAutomationElement* FindElement(HWND hwnd, const char* rid, const char* hint, std::wstring& err) {
    err.clear();
    if (!rid || !*rid) { err = L"参数不完整"; SetLast(false, llm::WideToUtf8(err)); return nullptr; }
    if (!Init()) { err = L"UIA 初始化失败"; SetLast(false, llm::WideToUtf8(err)); return nullptr; }
    IUIAutomationElement* root = nullptr;
    if (FAILED(g_uia->ElementFromHandle(hwnd, &root)) || !root) {
        err = L"窗口句柄失效了"; SetLast(false, llm::WideToUtf8(err)); return nullptr;
    }
    IUIAutomationTreeWalker* wk = nullptr;
    if (FAILED(g_uia->get_ControlViewWalker(&wk)) || !wk) {
        root->Release();
        err = L"UIA walker 拿不到"; SetLast(false, llm::WideToUtf8(err)); return nullptr;
    }
    IUIAutomationElement* el = nullptr;
    int count = 0;
    bool found = FindByRid(wk, root, rid, count, &el);   
    wk->Release();
    if (!found && hint && *hint) {                       
        IUIAutomationElement* r2 = nullptr;
        if (SUCCEEDED(g_uia->ElementFromHandle(hwnd, &r2)) && r2) {
            IUIAutomationTreeWalker* w2 = nullptr;
            if (SUCCEEDED(g_uia->get_ControlViewWalker(&w2)) && w2) {
                std::wstring k = llm::Utf8ToWide(hint);
                while (!k.empty() && (k.front() == L'"' || k.front() == L'「' || k.front() == L'『' || k.front() == L' '))
                    k.erase(k.begin());
                while (!k.empty() && (k.back() == L'"' || k.back() == L'」' || k.back() == L'』' || k.back() == L' '))
                    k.pop_back();
                _wcslwr(k.data());
                if (!k.empty()) {
                    int visited = 0;
                    HintHit best;
                    WalkHint(w2, r2, k, visited, best);  
                    if (best.el) { el = best.el; found = true; }
                } else r2->Release();
                w2->Release();
            } else r2->Release();
        }
    }
    if (!found) {                                        
        err = L"没摸到那个元素（窗口可能变了）";
        std::string full = "没找到元素 id=" + std::string(rid) + "，附近可用元素：\n";
        IUIAutomationElement* r3 = nullptr;
        if (SUCCEEDED(g_uia->ElementFromHandle(hwnd, &r3)) && r3) {
            IUIAutomationTreeWalker* w3 = nullptr;
            if (SUCCEEDED(g_uia->get_ControlViewWalker(&w3)) && w3) {
                std::string list;
                int visited = 0, n = 0;
                WalkNear(w3, r3, visited, n, list);      
                w3->Release();
                if (!list.empty()) full += list;
            } else r3->Release();
        }
        SetLast(false, full);
        return nullptr;
    }
    Glog("[uia] find hwnd=%p rid=%s hint=%s hit\n", (void*)hwnd, rid, hint ? hint : "");
    return el;
}



bool ActOn(HWND hwnd, IUIAutomationElement* el, const char* action,
           const wchar_t* value, std::wstring& err) {
    err.clear();
    if (!el || !action || !*action) { err = L"参数不完整"; SetLast(false, llm::WideToUtf8(err)); return false; }
    Glog("[uia] act '%s' value=%ls\n", action, value ? value : L"");
    HRESULT hr = E_FAIL;
    IUnknown* unk = nullptr;
    if (!_stricmp(action, "click")) {                    
        unk = GetPat(el, UIA_InvokePatternId);
        if (unk) { hr = ((IUIAutomationInvokePattern*)unk)->Invoke(); unk->Release(); }
        
        
        
        if (SUCCEEDED(hr)) el->SetFocus();
        if (FAILED(hr)) hr = DoDefault(el);
        if (FAILED(hr)) { unk = GetPat(el, UIA_TogglePatternId);
            if (unk) { hr = ((IUIAutomationTogglePattern*)unk)->Toggle(); unk->Release(); } }
        if (FAILED(hr)) { unk = GetPat(el, UIA_ExpandCollapsePatternId);
            if (unk) { hr = ((IUIAutomationExpandCollapsePattern*)unk)->Expand(); unk->Release(); } }
        if (FAILED(hr)) { unk = GetPat(el, UIA_SelectionItemPatternId);
            if (unk) { hr = ((IUIAutomationSelectionItemPattern*)unk)->Select(); unk->Release(); } }
        if (FAILED(hr)) hr = el->SetFocus();
        if (FAILED(hr)) err = L"这个元素点不了";
    } else if (!_stricmp(action, "toggle")) {            
        unk = GetPat(el, UIA_TogglePatternId);
        if (unk) { hr = ((IUIAutomationTogglePattern*)unk)->Toggle(); unk->Release(); }
        if (FAILED(hr)) hr = DoDefault(el);
        if (FAILED(hr)) err = L"这个元素不能勾选";
    } else if (!_stricmp(action, "expand") || !_stricmp(action, "collapse")) {
        unk = GetPat(el, UIA_ExpandCollapsePatternId);
        if (unk) {
            hr = !_stricmp(action, "expand")
               ? ((IUIAutomationExpandCollapsePattern*)unk)->Expand()
               : ((IUIAutomationExpandCollapsePattern*)unk)->Collapse();
            unk->Release();
        }
        if (FAILED(hr)) hr = DoDefault(el);
        if (FAILED(hr)) err = L"这个元素不能展开收起";
    } else if (!_stricmp(action, "select")) {            
        unk = GetPat(el, UIA_SelectionItemPatternId);
        if (unk) { hr = ((IUIAutomationSelectionItemPattern*)unk)->Select(); unk->Release(); }
        if (FAILED(hr)) hr = DoDefault(el);
        if (FAILED(hr)) err = L"这个元素不能选中";
    } else if (!_stricmp(action, "set")) {               
        unk = GetPat(el, UIA_ValuePatternId);
        if (unk) {
            auto* vp = (IUIAutomationValuePattern*)unk;
            BOOL rd = TRUE;
            vp->get_CurrentIsReadOnly(&rd);
            if (!rd) {
                BSTR b = SysAllocString(value ? value : L"");
                hr = b ? vp->SetValue(b) : E_OUTOFMEMORY;
                SysFreeString(b);
            }
            else err = L"这个输入框是只读的";
            unk->Release();
        }
        
        
        
        if (FAILED(hr) && err.empty() && value && *value) {
            if (SUCCEEDED(el->SetFocus())) {
                TypeChars(FocusChildOf(hwnd), value);
                hr = S_OK;
            }
        }
        if (FAILED(hr) && err.empty()) err = L"这里不接受直接写值（试试 type 动作）";
    } else if (!_stricmp(action, "type")) {              
        if (value && *value) { TypeChars(FocusChildOf(hwnd), value); hr = S_OK; }
        else err = L"缺要打的文本";
    } else if (!_stricmp(action, "press")) {
        const KeyEnt* ke = nullptr;
        for (const KeyEnt& k : kKeys) if (value && !_wcsicmp(value, k.name)) { ke = &k; break; }
        if (ke) { PostKey(FocusChildOf(hwnd), ke->vk, ke->ch, ke->c); hr = S_OK; }
        else err = L"不认识的键名（enter/esc/tab/space/backspace/del/上下左右/home/end/pgup/pgdn）";
    } else if (!_stricmp(action, "scroll")) {            
        int dx = 0, dy = 0;
        if (!value || !*value || !_wcsicmp(value, L"down")) dy = 1;
        else if (!_wcsicmp(value, L"up")) dy = -1;
        else if (!_wcsicmp(value, L"left")) dx = -1;
        else if (!_wcsicmp(value, L"right")) dx = 1;
        else err = L"滚动方向用 up/down/left/right";
        unk = GetPat(el, UIA_ScrollPatternId);
        if (!unk && err.empty()) {
            IUIAutomationElement* r2 = nullptr;
            if (SUCCEEDED(g_uia->ElementFromHandle(hwnd, &r2)) && r2) {
                IUIAutomationTreeWalker* w2 = nullptr;
                if (SUCCEEDED(g_uia->get_ControlViewWalker(&w2)) && w2) {
                    int visited = 0;
                    IUIAutomationElement* sc = nullptr;
                    if (WalkScroll(w2, r2, visited, &sc)) {   
                        unk = GetPat(sc, UIA_ScrollPatternId);
                        sc->Release();
                    }
                } else r2->Release();
            }
        }
        if (unk && err.empty()) {
            auto* sp = (IUIAutomationScrollPattern*)unk;
            hr = dx ? sp->Scroll(dx > 0 ? ScrollAmount_SmallIncrement : ScrollAmount_SmallDecrement, ScrollAmount_NoAmount)
                    : sp->Scroll(ScrollAmount_NoAmount, dy > 0 ? ScrollAmount_SmallIncrement : ScrollAmount_SmallDecrement);
            unk->Release();
            unk = nullptr;
        } else if (err.empty()) err = L"这个窗口滚不了";
    } else if (!_stricmp(action, "focus")) {
        hr = el->SetFocus();
        if (FAILED(hr)) err = L"聚不了焦";
    } else {
        err = L"不认识的动作";
    }
    if (FAILED(hr)) {
        if (err.empty()) err = L"动作发过去了但没生效";
        Glog("[uia] act fail hr=0x%08lX\n", (unsigned long)hr);
        SetLast(false, llm::WideToUtf8(err));
        return false;
    }
    SetLast(true, "OK");
    return true;
}


bool Act(HWND hwnd, const char* rid, const char* action,
         const wchar_t* value, const char* hint, std::wstring& err) {
    IUIAutomationElement* el = FindElement(hwnd, rid, hint, err);
    if (!el) return false;
    bool ok = ActOn(hwnd, el, action, value, err);
    el->Release();
    return ok;
}


bool ElementRect(IUIAutomationElement* el, RECT* rc) {
    if (!el || !rc) return false;
    VARIANT v{};
    VariantInit(&v);
    if (FAILED(el->GetCurrentPropertyValue(UIA_BoundingRectanglePropertyId, &v))) return false;
    bool ok = false;
    if (v.vt == (VT_ARRAY | VT_R8) && v.parray) {
        double* d = nullptr;
        if (SUCCEEDED(SafeArrayAccessData(v.parray, (void**)&d)) && d) {
            LONG lb = 0, ub = -1;
            SafeArrayGetLBound(v.parray, 1, &lb);
            SafeArrayGetUBound(v.parray, 1, &ub);
            if (ub - lb >= 3 && d[2] > 1 && d[3] > 1) {     
                rc->left = (LONG)std::lround(d[0]);
                rc->top = (LONG)std::lround(d[1]);
                rc->right = rc->left + (LONG)std::lround(d[2]);
                rc->bottom = rc->top + (LONG)std::lround(d[3]);
                ok = true;
            }
            SafeArrayUnaccessData(v.parray);
        }
    }
    VariantClear(&v);
    return ok;
}





static void WalkBoxes(IUIAutomationTreeWalker* wk, IUIAutomationElement* el,
                      int depth, int& count, int& visited,
                      std::vector<overlay::Box>& out, HWND hwnd, bool occWin) {
    if (!el) return;
    
    
    if (++visited >= 1200 || count >= 800) { el->Release(); return; }
    int ct = 0;
    el->get_CurrentControlType(&ct);
    BSTR nm = nullptr;
    el->get_CurrentName(&nm);
    std::wstring wname = nm ? nm : L"";
    if (nm) SysFreeString(nm);
    bool skip = wname.empty() && DecorType(ct);
    if (!skip) {
        ++count;
        RECT rc{};
        if (ElementRect(el, &rc)) {
            std::string ts = TypeShort(ct);
            std::wstring lab(ts.begin(), ts.end());
            if (!wname.empty()) lab += L" " + wname.substr(0, 6);
            out.push_back({ rc, lab, occWin && Occluded(hwnd, rc) });
        }
    }
    int nd = skip ? depth : depth + 1;
    if (nd > 8) { el->Release(); return; }
    IUIAutomationElement* ch = nullptr;
    if (FAILED(wk->GetFirstChildElement(el, &ch)) || !ch) { el->Release(); return; }
    while (ch && count < 800 && visited < 1200) {
        IUIAutomationElement* next = nullptr;
        if (FAILED(wk->GetNextSiblingElement(ch, &next))) next = nullptr;
        WalkBoxes(wk, ch, nd, count, visited, out, hwnd, occWin);   
        ch = next;
    }
    if (ch) ch->Release();
    el->Release();
}

bool DumpBoxes(HWND hwnd, std::vector<overlay::Box>& out) {
    out.clear();
    if (!Init()) return false;
    IUIAutomationElement* root = nullptr;
    if (FAILED(g_uia->ElementFromHandle(hwnd, &root)) || !root)
        return false;                        
    IUIAutomationTreeWalker* wk = nullptr;
    if (FAILED(g_uia->get_ControlViewWalker(&wk)) || !wk) { root->Release(); return false; }
    int count = 0, visited = 0;
    bool occWin = WindowOccluded(hwnd);
    WalkBoxes(wk, root, 0, count, visited, out, hwnd, occWin);   
    wk->Release();
    return true;
}

}  








namespace {

class UiaActGoal : public Goal {
public:
    explicit UiaActGoal(const std::wstring& payload) { Parse(payload); }
    const char* name() const override { return "uia_act"; }
    void start() override {
        st_ = St::Find; t_ = 0; clickT_ = -1.0f; ok_ = false; swLog_ = 0;
        findT_ = rt_ = 0;
        pillN_ = pillRow_ = pillPhase_ = pillTries_ = 0; pillCol_ = 0; pillDone_ = false;
        alignDir_ = 0; walkDir_ = 0;
        bDir_ = bTgtCol_ = bSt_ = bNext_ = 0; bAimed_ = false;
        bT_ = bT2_ = bLastX_ = 0;
        reuseTried_ = false;
        brkDefer_ = false;
        bBrake_ = false; bBrakeT_ = 0;
        bDig_ = false;
    }
    bool tick(float dt) override {
        t_ += dt;
        switch (st_) {
        case St::Find: {          
            if (!uia::Init()) { BrainSay(L"我摸不了窗口的内部…"); return false; }
            if (!win_) win_ = uia::FindWindowForUiA(exe_.c_str(), title_.c_str());
            if (!win_) {
                if (t_ > 3.0f) { BrainSay(L"那个窗口好像已经关了呀"); return false; }
                break;
            }
            if (!el_) {
                if ((findT_ += dt) < 0.5f) break;
                findT_ = 0;
                el_ = uia::FindElement(win_, ridUtf8_.c_str(), hintUtf8_.c_str(), err_);
                if (!el_) {
                    if (t_ > 3.0f) { BrainSay(err_.empty() ? std::wstring(L"没摸到那个元素") : err_); return false; }
                    break;
                }
                if (!uia::ElementRect(el_, &rc_)) return endGoal(L"摸到了但看不到它在哪…");
                overlay::SetAct(&rc_);            
                overlay::SetUiAWindow(win_);      
                if (uia::Occluded(win_, rc_) && uia::Occluder(rc_, GetAncestor(win_, GA_ROOT))) {
                    
                    BrainSay(L"它被别的窗户挡住了，我先把那扇窗搬到最前面！");
                    Glog("[uia] raise hwnd=%p fg=%d\n", (void*)win_, FbForceForeground(win_) ? 1 : 0);
                    st_ = St::Raise; t_ = 0; break;
                }
                BrainSay(PerformLine());
                Glog("[uia] goal target (%ld,%ld)-(%ld,%ld)\n",
                     (long)rc_.left, (long)rc_.top, (long)rc_.right, (long)rc_.bottom);
            }
            st_ = St::Walk; t_ = 0; break; }
        case St::Raise: {         
            if (t_ < 0.6f) break;
            if (!IsWindow(win_)) return endGoal(L"窗口好像没了…");
            if (uia::ElementRect(el_, &rc_)) overlay::SetAct(&rc_);   
            if (uia::Occluded(win_, rc_) && uia::Occluder(rc_, GetAncestor(win_, GA_ROOT))) {
                
                Glog("[uia] raise recheck still occluded, fail\n");
                return endGoal(L"搬了半天还是被挡着…我碰不到它，你先挪挪窗户吧");
            }
            BrainSay(PerformLine());
            st_ = St::Walk; t_ = 0; break; }
        case St::Walk: {          
            if (!IsWindow(win_)) return endGoal(L"窗口好像没了…");
            
            
            if (!reuseTried_) {
                reuseTried_ = true;
                fx_ = (rc_.left + rc_.right) * 0.5f;
                fy_ = (rc_.top + rc_.bottom) * 0.5f;
                float cyB = (g_worldGround - fy_) / PetBS();
                pillN_ = (int)std::ceil(cyB - 2.1f);
                if (pillN_ > 20) pillN_ = 20;
                if (pillN_ < 0) pillN_ = 0;
                if (TryReusePreWalk()) break;
            }
            if ((rt_ += dt) >= 0.25f) { rt_ = 0;
                if (uia::ElementRect(el_, &rc_)) overlay::SetAct(&rc_); }   
            float cx = (rc_.left + rc_.right) * 0.5f;
            float d = cx - g_p.x;
            if (std::fabs(d) <= 20.0f && !sw_.busy()) {
                st_ = g_p.z >= 1.2f ? St::BandFg : St::Align; t_ = 0; break;   
            }
            walkDir_ = d > 0 ? 1 : -1;
            sw_.tick(dt, walkDir_);
            if (t_ > 12.0f) { st_ = g_p.z >= 1.2f ? St::BandFg : St::Align; t_ = 0; }
            break; }
        case St::BandFg: {        
            if (g_p.z <= 0.8f || t_ > 4.0f) { st_ = St::Align; t_ = 0; break; }
            break; }
        case St::Align: {         
            float cx = (rc_.left + rc_.right) * 0.5f, cy = (rc_.top + rc_.bottom) * 0.5f;
            g_p.AimAt(cx, cy, g_p.z - 2.010f);
            if (g_p.AimReady() || t_ > 8.0f) {
                
                
                if (uia::BlockAtRect(rc_, false) && !brkDefer_) { st_ = St::Break; t_ = 0; break; }
                brkDefer_ = false;
                fx_ = cx; fy_ = cy;                                
                float cyB = (g_worldGround - cy) / PetBS();        
                pillN_ = (int)std::ceil(cyB - 2.1f);
                if (pillN_ > 20) pillN_ = 20;                      
                if (pillN_ < 0) pillN_ = 0;
                Glog("[uia] align %ls aim=(%.0f,%.0f) cyB=%.2f pillN=%d\n",
                     action_.c_str(), (double)fx_, (double)fy_, (double)cyB, pillN_);
                if (pillN_ > 0 && g_caps.pillarStep && !pillDone_) {
                    
                    
                    
                    
                    const float kWalk = 1.0f, kBridge = 2.5f, kPillar = 3.0f, kBreak = 3.0f;
                    const float kInf = 1e9f;
                    int tgtCol = (int)std::floor((fx_ - g_worldOx) / PetBS());
                    int curCol = g_caps.petCol ? g_caps.petCol() : 0;
                    int dcol = std::abs(tgtCol - curCol);
                    int N = pillarreg::N();
                    bool onTop = pillarreg::Valid() && g_p.onGround &&
                                 PetFootRow() == N - 1;
                    float cDirect  = (onTop && N == pillN_ && dcol == 0) ? 0.1f : kInf;
                    float cBridge  = (onTop && N == pillN_ && dcol > 0) ? kBridge * dcol : kInf;
                    float cShrink  = (onTop && N > pillN_ && g_caps.pillarPop)
                                   ? kBreak * (N - pillN_) + (dcol ? kBridge * dcol : 0.0f) : kInf;
                    float cGrow    = (onTop && N < pillN_)
                                   ? kBridge * dcol + kPillar * (pillN_ - N) : kInf;
                    float cRebuild = kWalk * dcol + kPillar * pillN_ + (onTop ? 2.0f : 0.0f);
                    float best = cDirect;
                    const char* pick = "direct";
                    if (cBridge < best)  { best = cBridge;  pick = "bridge"; }
                    if (cShrink < best)  { best = cShrink;  pick = "shrink"; }
                    if (cGrow < best)    { best = cGrow;    pick = "grow"; }
                    if (cRebuild < best) { best = cRebuild; pick = "rebuild"; }
                    Glog("[uia] route dcol=%d onTop=%d N=%d need=%d | direct=%.1f bridge=%.1f "
                         "shrink=%.1f grow=%.1f rebuild=%.1f → %s\n",
                         dcol, (int)onTop, N, pillN_, cDirect, cBridge, cShrink, cGrow, cRebuild, pick);
                    if (best == cDirect) {
                        pillarreg::Touch();
                        pillDone_ = true;
                        pillCol_ = pillarreg::Col();
                        BrainSay(L"同一个位置，直接用这根柱～");
                        st_ = St::Swing; t_ = 0; break;
                    }
                    if (best == cBridge) {
                        pillarreg::Touch();
                        pillDone_ = true;
                        pillCol_ = pillarreg::Col();
                        BeginBridge(tgtCol);
                        BrainSay(L"同高的，走我搭的桥过去！");
                        st_ = St::Bridge; t_ = 0; break;
                    }
                    if (best == cShrink) {
                        pillarreg::Touch();
                        dism_.begin(pillarreg::Col(), N, pillarreg::Band(), pillN_);
                        if (dism_.active) {
                            pillCol_ = pillarreg::Col();
                            BrainSay(L"矮一点的，拆掉上面几层就够用～");
                            st_ = St::Dismantle; t_ = 0; break;
                        }
                    }
                    if (best == cGrow) {
                        pillarreg::Touch();
                        BeginBridge(tgtCol);
                        BrainSay(L"高一点的，我先走过去再接着往上搭！");
                        st_ = St::Bridge; t_ = 0; break;
                    }
                    if (best == cRebuild && onTop) {
                        
                        
                        
                        Glog("[uia] route: pillar too far, dig down & rebuild\n");
                        BeginDismantleThenWalk();
                        break;
                    }
                    pillCol_ = g_caps.petCol ? g_caps.petCol() : 0;   
                    
                    
                    
                    if (g_caps.pillarClear) g_caps.pillarClear(pillCol_, pillN_);
                    pillarreg::Invalidate();
                    pillRow_ = 0; pillPhase_ = 0; pillTries_ = 0;
                    st_ = St::Pillar; t_ = 0; break;
                }
                st_ = St::Swing; t_ = 0; break;
            }
            break; }
        case St::Break: {         
            int c, r, d;
            if (!uia::FindCoveringBlock(rc_, false, &c, &r, &d)) { st_ = St::Align; t_ = 0; break; }   
            if (!AiInReach(c, r, d)) {   
                Glog("[uia] covering block out of reach c=%d r=%d → build first\n", c, r);
                brkDefer_ = true;
                st_ = St::Align; t_ = 0; break;
            }
            g_p.AimAt(BlockX0(c) + PetBS() * 0.5f, BlockTopY(r) + PetBS() * 0.5f, 0.0f);
            
            
            if ((g_p.AimReady() || t_ > 0.8f) && t_ >= 0.25f && g_caps.breakAt(c, r, false)) {
                Glog("[uia] block broken c=%d r=%d\n", c, r);
                t_ = 0;                              
            }
            if (t_ > 12.0f) return endGoal(L"挡着的方块拆不动…我碰不到它了");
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
                int r = g_caps.pillarStep(pillCol_, pillRow_, PetDeep());   
                if (r == 1) { Glog("[uia] pillar row=%d placed\n", pillRow_);
                              pillPhase_ = 2; t_ = 0; break; }
                if (r == -2) { BrainSay(L"手头没方块…原地帮你弄吧"); st_ = St::Swing; t_ = 0; break; }
                if (r == 0 && g_caps.blockAt && g_caps.breakAt &&
                    g_caps.blockAt(pillCol_, pillRow_ + 1, PetDeep()) >= 0 &&
                    AiInReach(pillCol_, pillRow_ + 1, PetDeep()) &&
                    g_caps.breakAt(pillCol_, pillRow_ + 1, PetDeep() == 1)) {
                    
                    Glog("[uia] pillar ceiling row=%d broke\n", pillRow_ + 1);
                    pillPhase_ = 0; t_ = 0; break;
                }
                if (r == -1 && (g_p.onGround || t_ > 1.5f)) {
                    
                    if (g_caps.blockAt && g_caps.breakAt &&
                        g_caps.blockAt(pillCol_, pillRow_, PetDeep()) >= 0 &&
                        AiInReach(pillCol_, pillRow_, PetDeep()) &&
                        g_caps.breakAt(pillCol_, pillRow_, PetDeep() == 1)) {
                        Glog("[uia] pillar row=%d occupied, broke & retry\n", pillRow_);
                        pillPhase_ = 0; t_ = 0; break;
                    }
                    if (++pillTries_ >= 4) { BrainSay(L"这里搭不起来…原地帮你弄吧"); st_ = St::Swing; t_ = 0; break; }
                    pillPhase_ = 0; t_ = 0; break;
                }
                if (t_ > 2.0f) {
                    if (++pillTries_ >= 4) { BrainSay(L"这里搭不起来…原地帮你弄吧"); st_ = St::Swing; t_ = 0; break; }
                    pillPhase_ = 0; t_ = 0;
                }
                break; }
            if (pillPhase_ == 2) {    
                g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
                if (g_p.onGround) {
                    Glog("[uia] pillar row=%d landed\n", pillRow_ + 1);
                    pillRow_++; pillPhase_ = 0; t_ = 0; break;
                }
                if (t_ > 2.5f) { pillPhase_ = 0; t_ = 0; }            
                break; }
            break; }
        case St::Swing: {         
            g_p.headOnlyAim = true;
            g_p.AimAt(fx_, fy_, g_p.z - 2.010f);   
            if (clickT_ < 0) { g_p.Swing(); clickT_ = 0.0f; swLog_ = 0; break; }
            float at = g_p.GetPose().attackTime;
            if (swLog_++ < 8) Glog("[uia] swing t=%.2f at=%.3f\n", t_, at);
            if (clickT_ == 0.0f && t_ > 0.05f && (at >= 0.5f || t_ > 0.55f)) {   
                clickT_ = 0.01f;
                
                
                
                if (action_ == L"type" || action_ == L"set" || action_ == L"press")
                    FbForceForeground(win_);
                char act[16]{};
                WideCharToMultiByte(CP_UTF8, 0, action_.c_str(), -1, act, 16, nullptr, nullptr);
                ok_ = uia::ActOn(win_, el_, act, value_.c_str(), err_);
                if (ok_) {   
                    skillmem::Add(uia::AppOf(win_), uia::ElemDesc(el_), std::wstring(action_));
                }
            }
            if (t_ > 0.7f) {
                BrainSay(ok_ ? L"搞定！" : err_);
                Glog("[uia] act goal %s\n", ok_ ? "ok" : "fail");
                return finish();
            }
            break; }
        case St::Bridge: {        
            constexpr float PI = 3.14159265f;
            int nb = pillarreg::N();
            
            
            
            const int bd = PetDeep();
            g_p.bodyYawBias = (float)bDir_ * (PI * 0.25f);   
            g_p.headOnlyAim = true;
            
            
            g_p.SnapBodyYaw(-PI * 0.5f * g_p.facing + (float)bDir_ * (PI * 0.25f));
            if (!bDig_) g_p.SnapHeadYaw(-PI * 0.5f * g_p.facing + (float)bDir_ * (PI * 0.25f));
            if (g_caps.petCol && !bDig_ && (!bAimed_ || bNext_ != bAimCol_)) {
                g_p.AimAt(BlockX0(bNext_) + (bDir_ > 0 ? 0.0f : PetBS()),
                          BlockTopY(nb - 1) + PetBS() * 0.5f, 0.0f);
                bAimed_ = true; bAimCol_ = bNext_;
            }
            int curCol = g_caps.petCol ? g_caps.petCol() : 0;
            if ((bDir_ > 0 && curCol >= bTgtCol_) || (bDir_ < 0 && curCol <= bTgtCol_)) {
                
                
                
                
                if (!bBrake_) { bBrake_ = true; bBrakeT_ = 0; }
                
                
                
                if (pillN_ > nb && g_caps.blockAt && g_caps.pillarStep &&
                    g_caps.blockAt(bTgtCol_, nb - 1, bd) < 0)
                    g_caps.pillarStep(bTgtCol_, nb - 1, bd);
                if (bBrakeT_ < 0.8f && std::fabs(g_p.vx) > 40.0f) { bBrakeT_ += dt; break; }
                bBrake_ = false;
                
                g_p.bodyYawBias = 0;
                g_p.headOnlyAim = true;
                g_p.facing = bDir_;
                float ty = -PI * 0.5f * bDir_;
                g_p.SnapBodyYaw(ty);
                g_p.SnapHeadYaw(ty);
                pillCol_ = curCol;
                pillarreg::Set(curCol, nb, bd);   
                if (pillN_ > nb) {            
                    pillRow_ = nb;
                    pillPhase_ = 0; pillTries_ = 0; pillDone_ = false;
                    Glog("[uia] bridge done, grow col=%d %d->%d\n", pillCol_, nb, pillN_);
                    st_ = St::Pillar; t_ = 0; break;
                }
                Glog("[uia] bridge done col=%d\n", curCol);
                st_ = St::Swing; t_ = 0; break;
            }
            if ((g_p.x - bLastX_) * bDir_ > PetBS() * 0.5f) { bLastX_ = g_p.x; bT_ = 0; }
            else if ((bT_ += dt) > 8.0f) {        
                Glog("[uia] bridge stuck, swing anyway\n");
                g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                st_ = St::Swing; t_ = 0; break;
            }
            if (!g_p.onGround && g_caps.petCol && g_caps.pillarStep && g_caps.blockAt) {
                
                
                while (!g_p.onGround &&
                       g_caps.blockAt(bNext_, nb - 1, bd) >= 0 &&
                       ((bDir_ > 0 && g_p.x > BlockX0(bNext_) + PetBS()) ||
                        (bDir_ < 0 && g_p.x < BlockX0(bNext_))))
                    bNext_ += bDir_;
                if (!g_p.onGround && g_caps.blockAt(bNext_, nb - 1, bd) < 0)
                    g_caps.pillarStep(bNext_, nb - 1, bd);
            }
            if ((bridgeT_ += dt) > 60.0f) {      
                Glog("[uia] bridge timeout 60s\n");
                g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                st_ = St::Swing; t_ = 0; break;
            }
            
            
            if (!bBrake_ && g_p.onGround && PetFootRow() == nb - 1 && g_caps.petCol &&
                g_caps.blockAt && g_caps.breakAt) {
                int fc = g_caps.petCol() + bDir_;
                int blk = g_caps.blockAt(fc, nb, bd) >= 0 ? nb
                        : (g_caps.blockAt(fc, nb + 1, bd) >= 0 ? nb + 1 : -1);
                if (bDig_) {                     
                    g_p.AimAt(BlockX0(bDigCol_) + PetBS() * 0.5f,
                              BlockTopY(bDigRow_) + PetBS() * 0.5f, 0.0f);
                    bool hit = g_p.AimReady() || bDigT_ > 0.8f;
                    if (hit && bDigT_ - bDigSw_ >= 0.25f && AiInReach(bDigCol_, bDigRow_, bd) &&
                        g_caps.breakAt(bDigCol_, bDigRow_, bd == 1)) {
                        bDigSw_ = bDigT_;
                        bT_ = 0;                 
                        Glog("[uia] bridge dug col=%d row=%d\n", bDigCol_, bDigRow_);
                        if (g_caps.blockAt(bDigCol_, bDigRow_ + 1, bd) >= 0 && bDigRow_ < nb + 1)
                            bDigRow_++;          
                        else
                            bDig_ = false;       
                    }
                    bDigT_ += dt;
                    break;
                }
                if (blk >= 0) {
                    bDig_ = true; bDigCol_ = fc; bDigRow_ = blk; bDigT_ = 0; bDigSw_ = -10.0f;
                    Glog("[uia] bridge blocked col=%d row=%d, dig\n", fc, blk);
                    break;
                }
            }
            
            
            switch (bSt_) {
            case 0: {                            
                if (g_p.onGround && PetFootRow() == nb - 1 && g_caps.petCol &&
                    g_caps.pillarStep && g_caps.blockAt) {
                    
                    
                    int pc = g_caps.petCol();
                    for (int s = 0; s < 2 && g_caps.blockAt(pc, nb - 1, bd) < 0; ++s) pc -= bDir_;
                    int want = pc + bDir_;
                    if (want != bNext_ && g_caps.blockAt(bNext_, nb - 1, bd) < 0) {   
                        Glog("[uia] bridge realign next %d->%d\n", bNext_, want);
                        bNext_ = want;
                    }
                    if (g_caps.blockAt(bNext_, nb - 1, bd) < 0)
                        g_caps.pillarStep(bNext_, nb - 1, bd);
                    
                    
                    if (bT2_ >= 0.35f && g_caps.blockAt(bNext_, nb - 1, bd) >= 0) { bSt_ = 1; bT2_ = 0; }
                    bT2_ += dt;                  
                } else if (g_p.onGround && PetFootRow() >= 0 && PetFootRow() < nb - 1) {
                    
                    Glog("[uia] bridge fell road=%d fr=%d\n", nb - 1, PetFootRow());
                    g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
                    st_ = St::Swing; t_ = 0;
                }
                break; }
            case 1: {                            
                if (g_caps.blockAt && g_caps.blockAt(bNext_, nb - 1, bd) < 0) {
                    bSt_ = 0; bT2_ = 0; break;   
                }
                
                if (g_p.onGround && PetFootRow() == nb - 1 && g_caps.petCol) {
                    float out = (bDir_ > 0 ? g_p.x - (BlockX0(bNext_) + PetBS())
                                           : BlockX0(bNext_) - g_p.x) / PetBS();
                    if (out >= 0.26f) { bSt_ = 0; bT2_ = 0; break; }
                }
                
                float edge = BlockX0(bNext_) + (bDir_ > 0 ? PetBS() * 1.12f : PetBS() * -0.12f);
                if (g_p.onGround && PetFootRow() == nb - 1 &&
                    ((bDir_ > 0 && g_p.x >= edge) || (bDir_ < 0 && g_p.x <= edge))) {
                    bNext_ += bDir_; bAimed_ = false; bSt_ = 0; bT2_ = 0;
                } else if (bT2_ > 0.8f) {        
                    bSt_ = 0; bT2_ = 0;
                }
                bT2_ += dt;
                break; }
            }
            break; }
        case St::Dismantle: {     
            if (dism_.step(dt)) {
                if (dism_.stop_ > 0) {
                    pillarreg::Set(pillCol_, pillN_, PetDeep());
                    Glog("[uia] shrink done col=%d n=%d\n", pillCol_, pillN_);
                    st_ = St::Align; t_ = 0; pillDone_ = false;
                    return true;
                }
                pillarreg::Invalidate();
                if (dismThenWalk_) {      
                    dismThenWalk_ = false;
                    st_ = St::Walk; t_ = 0;
                    return true;
                }
                return false;
            }
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) sw_.input(in);           
        else if (st_ == St::BandFg) in.moveOut = true; 
        else if (st_ == St::Pillar) in.jump = true;    
        else if (st_ == St::Bridge) {                  
            if (bBrake_) { in.sneak = true; }          
            else {
                in.back = true;                        
                in.sneak = bSt_ == 0 && PetFootRow() >= 0;  
                in.jump = PetFootRow() < 0;            
                if (bDir_ > 0) in.right = true; else in.left = true;
            }
        }
    }
private:
    std::wstring PerformLine() const {       
        BSTR nm = nullptr;
        el_->get_CurrentName(&nm);
        std::wstring n = nm ? nm : L"";
        if (nm) SysFreeString(nm);
        if (n.size() > 12) n = n.substr(0, 12) + L"…";
        if (n.empty()) n = L"那个控件";
        bool poke = _wcsicmp(action_.c_str(), L"click") == 0 || _wcsicmp(action_.c_str(), L"press") == 0;
        return L"我去" + std::wstring(poke ? L"戳" : L"操作") + L"「" + n + L"」！";
    }
    
    bool endGoal(const std::wstring& msg) {
        if (!msg.empty()) BrainSay(msg);
        g_p.headOnlyAim = false;
        g_p.bodyYawBias = 0;
        overlay::SetAct(nullptr);                 
        if (el_) { el_->Release(); el_ = nullptr; }
        return false;
    }
    
    
    
    bool TryReusePreWalk() {
        if (pillN_ <= 0 || pillDone_ || !g_caps.pillarStep) return false;
        int tgtCol = (int)std::floor((fx_ - g_worldOx) / PetBS());
        int curCol = g_caps.petCol ? g_caps.petCol() : 0;
        int dcol = std::abs(tgtCol - curCol);
        int N = pillarreg::N();
        if (!(pillarreg::Valid() && g_p.onGround && PetFootRow() == N - 1)) return false;
        const float kBridge = 2.5f, kPillar = 3.0f, kBreak = 3.0f;
        float cDirect = (N == pillN_ && dcol == 0) ? 0.1f : 1e9f;
        float cBridge = (N == pillN_ && dcol > 0) ? kBridge * dcol : 1e9f;
        float cShrink = (N > pillN_ && g_caps.pillarPop)
                      ? kBreak * (N - pillN_) + (dcol ? kBridge * dcol : 0.0f) : 1e9f;
        float cGrow = (N < pillN_) ? kBridge * dcol + kPillar * (pillN_ - N) : 1e9f;
        float cRebuild = 1.0f * dcol + kPillar * pillN_ + 2.0f;
        float best = cDirect;
        const char* pick = "direct";
        if (cBridge < best) { best = cBridge; pick = "bridge"; }
        if (cShrink < best) { best = cShrink; pick = "shrink"; }
        if (cGrow < best) { best = cGrow; pick = "grow"; }
        if (cRebuild < best) { best = cRebuild; pick = "rebuild"; }
        Glog("[uia] route(pre) dcol=%d N=%d need=%d | direct=%.1f bridge=%.1f shrink=%.1f "
             "grow=%.1f rebuild=%.1f → %s\n",
             dcol, N, pillN_, cDirect, cBridge, cShrink, cGrow, cRebuild, pick);
        if (best == cDirect) {
            pillarreg::Touch();
            pillDone_ = true;
            pillCol_ = pillarreg::Col();
            BrainSay(L"同一个位置，直接用这根柱～");
            st_ = St::Align; t_ = 0;      
            return true;
        }
        if (best == cBridge) {
            pillarreg::Touch();
            pillDone_ = true;
            pillCol_ = pillarreg::Col();
            BeginBridge(tgtCol);
            BrainSay(L"同高的，走我搭的桥过去！");
            st_ = St::Bridge; t_ = 0;
            return true;
        }
        if (best == cShrink) {
            pillarreg::Touch();
            dism_.begin(pillarreg::Col(), N, pillarreg::Band(), pillN_);
            if (dism_.active) {
                pillCol_ = pillarreg::Col();
                BrainSay(L"矮一点的，拆掉上面几层就够用～");
                st_ = St::Dismantle; t_ = 0;
                return true;
            }
        }
        if (best == cGrow) {
            pillarreg::Touch();
            BeginBridge(tgtCol);
            BrainSay(L"高一点的，我先走过去再接着往上搭！");
            st_ = St::Bridge; t_ = 0;
            return true;
        }
        
        Glog("[uia] route(pre): pillar too far, dig down & rebuild\n");
        BeginDismantleThenWalk();
        return true;
    }
    
    
    void BeginBridge(int tgtCol) {
        int curCol = g_caps.petCol ? g_caps.petCol() : 0;
        bDir_ = tgtCol >= curCol ? 1 : -1;
        bTgtCol_ = tgtCol;
        bSt_ = 0; bT_ = 0; bT2_ = 0; bAimed_ = false; bLastX_ = g_p.x; bridgeT_ = 0;
        bBrake_ = false; bBrakeT_ = 0; bDig_ = false;
        bNext_ = curCol + bDir_;
        g_p.facing = -bDir_;              
        g_p.BreakIdleLook();
    }
    
    
    void BeginDismantleThenWalk() {
        pillRow_ = pillPhase_ = pillTries_ = 0;
        pillDone_ = false;
        dism_.begin(pillarreg::Col(), pillarreg::N(), pillarreg::Band());
        if (dism_.active) {
            dismThenWalk_ = true;
            BrainSay(L"这根柱用不上了，我先拆下去～");
            Glog("[uia] pillar down col=%d rows=%d band=%d\n",
                 pillarreg::Col(), pillarreg::N(), pillarreg::Band());
            st_ = St::Dismantle; t_ = 0;
        } else {
            pillarreg::Invalidate();
            st_ = St::Walk; t_ = 0;
        }
    }
    
    
    bool finish() {
        g_p.headOnlyAim = false;
        g_p.bodyYawBias = 0;
        overlay::SetAct(nullptr);                 
        if (el_) { el_->Release(); el_ = nullptr; }
        if (pillRow_ > 0) {
            pillarreg::Set(pillCol_, pillRow_, PetDeep());
            Glog("[uia] pillar keep col=%d rows=%d (reuse)\n", pillCol_, pillRow_);
        }
        if (pillarreg::Valid()) pillarreg::ArmRecycle();   
        return false;
    }
    void Parse(const std::wstring& payload) {   
        std::wstring p[6];
        int idx = 0;
        for (wchar_t c : payload) {
            if (c == L'\t' && idx < 5) { ++idx; continue; }
            p[idx] += c;
        }
        exe_ = p[0]; title_ = p[1]; action_ = p[3]; value_ = p[4];
        ridUtf8_ = llm::WideToUtf8(p[2]);
        hintUtf8_ = llm::WideToUtf8(p[5]);      
    }
    enum class St { Find, Raise, Walk, BandFg, Align, Break, Pillar, Bridge, Swing, Dismantle };
    St st_ = St::Find;
    std::wstring exe_, title_, action_, value_, err_;
    std::string ridUtf8_;
    std::string hintUtf8_;
    HWND win_ = nullptr;
    IUIAutomationElement* el_ = nullptr;    
    RECT rc_{};                             
    float fx_ = 0, fy_ = 0;                 
    float t_ = 0, findT_ = 0, rt_ = 0, clickT_ = -1.0f;
    int walkDir_ = 0, alignDir_ = 0, swLog_ = 0;
    bool ok_ = false;
    int pillN_ = 0, pillRow_ = 0, pillPhase_ = 0, pillTries_ = 0, pillCol_ = 0;
    bool pillDone_ = false;
    
    int bDir_ = 0, bTgtCol_ = 0, bSt_ = 0, bNext_ = 0;   
    int bAimCol_ = 0;            
    float bridgeT_ = 0;          
    bool bBrake_ = false;        
    float bBrakeT_ = 0;
    bool bDig_ = false;          
    int bDigCol_ = 0, bDigRow_ = 0;
    float bDigT_ = 0, bDigSw_ = -10.0f;
    bool brkDefer_ = false;      
    float bT_ = 0, bT2_ = 0, bLastX_ = 0;
    bool bAimed_ = false;
    bool reuseTried_ = false;   
    bool dismThenWalk_ = false; 
    PillarDown dism_;
    SmartWalk sw_;
};
Goal* UiaActMake(const wchar_t* arg) {
    if (!arg || !*arg) return nullptr;
    return new UiaActGoal(arg);
}

}  

PET_SKILL(uia_act, "uia_act", "无鼠标操作窗口元素（UIA：点按钮/勾选/填输入框）",
          "exe|title|元素id|动作|值", "desktop", UiaActMake)
