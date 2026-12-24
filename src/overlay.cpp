







#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <utility>
#include <vector>
#include "overlay.h"
#include "globals.h"   
#include "llm.h"       
#include "uia.h"       
#include "log.h"

namespace overlay {

static bool     g_on = false;      
static HWND     g_hwnd = nullptr;  
static std::vector<Box> g_win, g_icon, g_uia;   
static HWND g_uiaHwnd = nullptr;   
static Box      g_act{};           
static bool     g_actOn = false;   
static bool     g_blink = false;   
static DWORD64  g_lastWin = 0, g_lastIcon = 0, g_lastUia = 0;   
static DWORD64  g_uiaFailMs = 0;   
static int      g_vx = 0, g_vy = 0;              


static HDC     g_mem = nullptr;
static HBITMAP g_bmp = nullptr;
static int     g_bw = 0, g_bh = 0;
static HFONT   g_font = nullptr;

bool On() { return g_on; }

static HFONT EnsureFont() {   
    if (!g_font)
        g_font = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"宋体");
    return g_font;
}




static void DrawBox(HDC dc, const Box& b, COLORREF col, int thk) {
    RECT rc = b.rc;
    OffsetRect(&rc, -g_vx, -g_vy);               
    RECT vs{ 0, 0, g_bw, g_bh }, clip;
    if (!IntersectRect(&clip, &rc, &vs)) return; 
    COLORREF c = b.occ ? RGB(176, 132, 66) : col;
    HPEN pen = CreatePen(b.occ ? PS_DOT : PS_INSIDEFRAME, b.occ ? 1 : thk, c);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, clip.left, clip.top, clip.right, clip.bottom);
    SelectObject(dc, ob);
    DeleteObject(pen);
    if (b.label.empty() || clip.right - clip.left < 28 || clip.bottom - clip.top < 16) return;
    HGDIOBJ of = SelectObject(dc, EnsureFont());
    std::wstring t = b.occ ? L"挡 " + b.label : b.label;
    SIZE sz{};
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
    int maxw = clip.right - clip.left - 8;
    while (!t.empty() && sz.cx > maxw) {         
        t.pop_back();
        GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
    }
    if (!t.empty()) {
        RECT chip{ clip.left + 1, clip.top + 1,
                   clip.left + 1 + sz.cx + 6, clip.top + 1 + 15 };
        HBRUSH br = CreateSolidBrush(c);
        FillRect(dc, &chip, br);
        DeleteObject(br);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT tr{ chip.left + 3, chip.top, chip.right, chip.bottom };
        DrawTextW(dc, t.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, of);
}

static void Paint() {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(g_hwnd, &ps);
    RECT crc{};
    GetClientRect(g_hwnd, &crc);
    int w = crc.right - crc.left, h = crc.bottom - crc.top;
    if (w > 0 && h > 0) {
        if (!g_mem || w != g_bw || h != g_bh) {  
            if (g_bmp) { DeleteObject(g_bmp); g_bmp = nullptr; }
            if (g_mem) { DeleteDC(g_mem); g_mem = nullptr; }
            g_mem = CreateCompatibleDC(wdc);
            g_bmp = CreateCompatibleBitmap(wdc, w, h);
            if (g_mem && g_bmp) SelectObject(g_mem, g_bmp);
            g_bw = w; g_bh = h;
        }
        if (g_mem && g_bmp) {
            HBRUSH key = CreateSolidBrush(RGB(255, 0, 255));   
            RECT full{ 0, 0, w, h };
            FillRect(g_mem, &full, key);
            DeleteObject(key);
            
            
            for (const Box& b : g_win)  DrawBox(g_mem, b, RGB(80, 160, 255), 2);
            for (const Box& b : g_icon) DrawBox(g_mem, b, RGB(90, 220, 120), 2);
            for (const Box& b : g_uia)  DrawBox(g_mem, b, RGB(255, 190, 70), 2);
            if (g_actOn && g_blink) DrawBox(g_mem, g_act, RGB(255, 60, 60), 3);
            BitBlt(wdc, 0, 0, w, h, g_mem, 0, 0, SRCCOPY);
        }
    }
    EndPaint(g_hwnd, &ps);
}


static void ResizeToScreen() {
    if (!g_hwnd) return;
    g_vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    SetWindowPos(g_hwnd, HWND_TOPMOST, g_vx, g_vy,
                 GetSystemMetrics(SM_CXVIRTUALSCREEN),
                 GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_NOACTIVATE);
}

static bool GeoStale() {   
    RECT rc{};
    if (!GetWindowRect(g_hwnd, &rc)) return true;
    return rc.left != g_vx || rc.top != g_vy ||
           rc.right - rc.left != GetSystemMetrics(SM_CXVIRTUALSCREEN) ||
           rc.bottom - rc.top != GetSystemMetrics(SM_CYVIRTUALSCREEN);
}

static void ReleaseGdi() {   
    if (g_bmp) { DeleteObject(g_bmp); g_bmp = nullptr; }
    if (g_mem) { DeleteDC(g_mem); g_mem = nullptr; }
    if (g_font) { DeleteObject(g_font); g_font = nullptr; }
    g_bw = g_bh = 0;
}

static LRESULT CALLBACK OvlyProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: Paint(); return 0;
    case WM_ERASEBKGND: return 1;   
    case WM_TIMER:
        if (wp == 1 && g_actOn) {   
            g_blink = !g_blink;
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case WM_DISPLAYCHANGE:          
        ResizeToScreen();
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_DESTROY:
        KillTimer(h, 1);
        g_hwnd = nullptr;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}



static HWND PickFocus() {
    HWND h = GetForegroundWindow();
    if (!h || !IsWindowVisible(h) || IsIconic(h)) return nullptr;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return nullptr;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (!wcsncmp(cls, L"PET_", 4) || !wcsncmp(cls, L"Shell_TrayWnd", 13) ||
        !wcsncmp(cls, L"Progman", 7) || !wcsncmp(cls, L"WorkerW", 7)) return nullptr;
    return h;
}






static void AddCaptionBoxes(HWND h, std::vector<Box>& out) {
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
        if (!GetWindowRect(h, &r)) return;
    float s = (float)GetDpiForWindow(h) / 96.0f;
    int bw = (int)std::lround(46.0f * s), bh = (int)std::lround(33.0f * s);
    const wchar_t* names[3] = { L"关闭", L"最大化", L"最小化" };
    for (int i = 0; i < 3; ++i) {
        RECT br{ r.right - bw * (i + 1), r.top, r.right - bw * i, r.top + bh };
        bool dup = false;
        for (const auto& b : out) {
            RECT x{};
            if (IntersectRect(&x, &b.rc, &br)) { dup = true; break; }
        }
        if (!dup) out.push_back({ br, names[i], uia::Occluded(h, br) });
    }
}

void Toggle(bool on) {
    if (on == g_on) return;
    g_on = on;
    if (on) {
        g_win.clear(); g_icon.clear(); g_uia.clear();   
        g_uiaHwnd = nullptr;
        g_actOn = false; g_blink = false;
        g_lastWin = g_lastIcon = g_lastUia = 0;         
        g_uiaFailMs = 0;
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = OvlyProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"PET_OVLY";
        RegisterClassExW(&wc);                          
        g_hwnd = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
            L"PET_OVLY", L"", WS_POPUP, 0, 0, 0, 0,
            nullptr, nullptr, wc.hInstance, nullptr);
        if (!g_hwnd) { g_on = false; return; }
        
        SetLayeredWindowAttributes(g_hwnd, RGB(255, 0, 255), 0, LWA_COLORKEY);
        ResizeToScreen();
        SetTimer(g_hwnd, 1, 500, nullptr);              
        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);          
        Tick();                                         
    } else {
        if (g_hwnd) DestroyWindow(g_hwnd);              
        g_hwnd = nullptr;
        g_win.clear(); g_icon.clear(); g_uia.clear();
        g_actOn = false;
        ReleaseGdi();
    }
}

void SetUiA(HWND hwnd, const std::vector<Box>& boxes) {
    if (!g_on) return;      
    g_uiaHwnd = hwnd;       
    g_uia = boxes;
    AddCaptionBoxes(hwnd, g_uia);   
    g_lastUia = GetTickCount64();
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

void SetUiAWindow(HWND hwnd) {   
    if (g_on && hwnd) g_uiaHwnd = hwnd;
}

void SetAct(const RECT* rc) {
    g_actOn = rc != nullptr && g_on;
    if (g_actOn) g_act.rc = *rc;
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

void Tick() {
    if (!g_on || !g_hwnd) return;
    DWORD64 now = GetTickCount64();
    bool dirty = false;
    if (GeoStale()) { ResizeToScreen(); dirty = true; }
    if (now - g_lastWin >= 1000) {          
        g_lastWin = now;
        g_win.clear();
        for (const auto& w : llm::SeeWindows()) g_win.push_back({ w.rc, w.exe });
        dirty = true;
    }
    if (now - g_lastIcon >= 1000) {         
        g_lastIcon = now;                   
        g_icon.clear();
        for (const auto& b : DeskIconBoxes())
            g_icon.push_back({ b.first, b.second, uia::DesktopOccluded(b.first) });
        dirty = true;
    }
    if (now - g_lastUia >= 1000) {          
        g_lastUia = now;
        HWND h = g_uiaHwnd;
        if (!h || !IsWindow(h) || IsIconic(h)) { h = PickFocus(); g_uiaHwnd = h; }
        if (h) {
            std::vector<Box> boxes;
            if (uia::DumpBoxes(h, boxes)) { 
                AddCaptionBoxes(h, boxes);  
                g_uia = std::move(boxes);
                g_uiaFailMs = 0;
                dirty = true;
            } else if ((g_uiaFailMs += 1000) >= 5000) {
                
                
                Glog("[ovly] dumpboxes fail 5s, drop stale boxes hwnd=%p\n", (void*)h);
                g_uiaHwnd = nullptr;        
                if (!g_uia.empty()) { g_uia.clear(); dirty = true; }
            }
        } else if (g_uiaHwnd && IsWindow(g_uiaHwnd)) {
            
        } else if (!g_uia.empty()) {
            g_uia.clear();                  
            dirty = true;
        }
    }
    if (dirty) InvalidateRect(g_hwnd, nullptr, FALSE);
}

}  
