#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "mcchat.h"
#include "unifont.h"
#include "log.h"

namespace {

constexpr int   kMaxMsgs   = 100;
constexpr int   kMaxLines  = 10;
constexpr int   kPadX      = 3;
constexpr int   kLineH     = 20;
constexpr int   kMaxTextW  = 520;
constexpr uint8_t kBgAlpha = 96;

struct Msg {
    std::wstring text;
    uint8_t r = 255, g = 255, b = 255;
    float age = 0.0f;
    float life = 10.0f;
    float fade = 2.0f;
};
struct Glyph {
    unsigned cp = 0;
    int adv = 0;
    bool ascii = false;
};
struct Line {
    std::vector<Glyph> gs;
    int w = 0;
    uint8_t r = 255, g = 255, b = 255;
    float fade = 1.0f;
};

bool g_on = false;
HWND g_hwnd = nullptr;
bool g_visible = false;
bool g_raise = false;
bool g_dirty = false;
HDC g_memdc = nullptr;
HBITMAP g_dib = nullptr;
HGDIOBJ g_oldbmp = nullptr;
uint8_t* g_bits = nullptr;
int g_bw = 0, g_bh = 0;
std::vector<Msg> g_msgs;

std::vector<uint8_t> g_ascii;
int g_asciiW = 0;
bool g_asciiReady = false;
float g_asciiAdv[128]{};
std::wstring g_host;

std::wstring HostName() {
    if (!g_host.empty()) return g_host;
    wchar_t b[256]{};
    DWORD n = 256;
    if (GetComputerNameExW(ComputerNameDnsHostname, b, &n) && n > 0) g_host = b;
    else {
        n = 256;
        if (GetComputerNameW(b, &n) && n > 0) g_host = b;
        else g_host = L"PC";
    }
    return g_host;
}

int UiScale() {
    HDC dc = GetDC(nullptr);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return dpi >= 192 ? 2 : 1;   
}

void RefreshAsciiAdv() {
    if (!g_asciiReady || g_asciiW <= 0) return;
    int cell = g_asciiW / 16;
    if (cell <= 0) return;
    for (int code = 0; code < 128; ++code) {
        int cx = (code % 16) * cell, cy = (code / 16) * cell;
        int gw = 0;
        for (int x = cell - 1; x >= 0 && gw == 0; --x)
            for (int y = 0; y < cell; ++y) {
                uint8_t a = g_ascii[((size_t)(cy + y) * g_asciiW + (cx + x)) * 4 + 3];
                if (a > 40) { gw = x + 1; break; }
            }
        g_asciiAdv[code] = (float)(gw + 1);
    }
    g_asciiAdv[L' '] = 4.0f;
}

Glyph MakeGlyph(unsigned cp, int ui) {
    if (cp < 128 && g_asciiReady) {
        int adv = (int)std::lround(g_asciiAdv[cp] * (float)(2 * ui));
        if (adv < 2 * ui) adv = 2 * ui;
        return { cp, adv, true };
    }
    int adv = UniFont::Adv(cp);
    if (adv <= 0) {   
        if (g_asciiReady) {
            int a2 = (int)std::lround(g_asciiAdv[L'?'] * (float)(2 * ui));
            return { (unsigned)L'?', a2 > 0 ? a2 : 8 * ui, true };
        }
        return { (unsigned)L' ', 8 * ui, true };
    }
    return { cp, adv * ui, false };
}

std::vector<Line> WrapMessage(const Msg& m, int maxW, int ui, float fade) {
    std::vector<Line> out;
    Line cur;
    cur.r = m.r; cur.g = m.g; cur.b = m.b; cur.fade = fade;
    auto flush = [&]() {
        while (!cur.gs.empty()) {
            const Glyph& back = cur.gs.back();
            if (back.ascii && back.cp == (unsigned)L' ') { cur.w -= back.adv; cur.gs.pop_back(); }
            else break;
        }
        if (!cur.gs.empty()) out.push_back(cur);
        cur.gs.clear();
        cur.w = 0;
        cur.r = m.r; cur.g = m.g; cur.b = m.b; cur.fade = fade;
    };
    const std::wstring& s = m.text;
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t wc = s[i];
        if (wc == L'\r') continue;
        if (wc == L'\n') { flush(); continue; }
        if (wc == L'\t') {
            for (int k = 0; k < 4; ++k) {
                Glyph sp = MakeGlyph((unsigned)L' ', ui);
                if (cur.w + sp.adv > maxW && !cur.gs.empty()) flush();
                if (!cur.gs.empty()) { cur.gs.push_back(sp); cur.w += sp.adv; }
            }
            continue;
        }
        unsigned cp = (unsigned)wc;
        if (wc >= 0xD800 && wc <= 0xDBFF && i + 1 < s.size()) {
            wchar_t lo = s[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000u + (((unsigned)wc - 0xD800u) << 10) + ((unsigned)lo - 0xDC00u);
                ++i;
            }
        }
        if (cp < 0x20) continue;
        if (cp == 0x200B || cp == 0x200C || cp == 0x200D || cp == 0xFE0E || cp == 0xFE0F || cp == 0xFEFF) continue;
        Glyph gl = MakeGlyph(cp, ui);
        if (cur.w + gl.adv > maxW && !cur.gs.empty()) {
            size_t brk = cur.gs.size();
            for (size_t k = cur.gs.size(); k > 0; --k)
                if (cur.gs[k - 1].ascii && cur.gs[k - 1].cp == (unsigned)L' ') { brk = k - 1; break; }
            if (brk == cur.gs.size()) {
                flush();
                if (gl.ascii && gl.cp == (unsigned)L' ') continue;
            } else {
                Line carry;
                carry.r = m.r; carry.g = m.g; carry.b = m.b; carry.fade = fade;
                for (size_t k = brk; k < cur.gs.size(); ++k) {
                    if (cur.gs[k].ascii && cur.gs[k].cp == (unsigned)L' ') continue;
                    carry.gs.push_back(cur.gs[k]);
                    carry.w += cur.gs[k].adv;
                }
                cur.gs.resize(brk);
                cur.w = 0;
                for (const Glyph& gg : cur.gs) cur.w += gg.adv;
                flush();
                cur.gs = std::move(carry.gs);
                cur.w = carry.w;
                if (gl.ascii && gl.cp == (unsigned)L' ') continue;
            }
        }
        if (cur.gs.empty() && gl.ascii && gl.cp == (unsigned)L' ') continue;
        cur.gs.push_back(gl);
        cur.w += gl.adv;
    }
    flush();
    return out;
}

inline void BlendPx(uint8_t* p, int sr, int sg, int sb, int sa) {
    int inv = 255 - sa;
    int b = sb + p[0] * inv / 255;
    int g = sg + p[1] * inv / 255;
    int r = sr + p[2] * inv / 255;
    int a = sa + p[3] * inv / 255;
    p[0] = (uint8_t)std::min(255, b);
    p[1] = (uint8_t)std::min(255, g);
    p[2] = (uint8_t)std::min(255, r);
    p[3] = (uint8_t)std::min(255, a);
}

void DrawGlyph(const Glyph& gl, int ox, int oy, int ui, uint8_t r, uint8_t g, uint8_t b, float alpha) {
    if (alpha <= 0.0f) return;
    int a = (int)std::lround(255.0f * alpha);
    if (a <= 0) return;
    int sr = (int)r * a / 255;
    int sg = (int)g * a / 255;
    int sb = (int)b * a / 255;
    auto put = [&](int x, int y, int scale) {
        for (int dy = 0; dy < scale; ++dy) {
            int yy = y + dy;
            if (yy < 0 || yy >= g_bh) continue;
            for (int dx = 0; dx < scale; ++dx) {
                int xx = x + dx;
                if (xx < 0 || xx >= g_bw) continue;
                BlendPx(g_bits + ((size_t)yy * g_bw + xx) * 4, sr, sg, sb, a);
            }
        }
    };
    if (gl.ascii) {
        if (!g_asciiReady) return;
        int cell = g_asciiW / 16;
        int code = (int)(gl.cp & 127u);
        int gw = (int)g_asciiAdv[code] - 1;
        if (gw <= 0 || cell <= 0) return;
        if (gw > cell) gw = cell;
        int cx = (code % 16) * cell, cy = (code / 16) * cell;
        int sc = 2 * ui;
        for (int gy = 0; gy < cell; ++gy)
            for (int gx = 0; gx < gw; ++gx) {
                uint8_t al = g_ascii[((size_t)(cy + gy) * g_asciiW + (cx + gx)) * 4 + 3];
                if (al > 40) put(ox + gx * sc, oy + gy * sc, sc);
            }
        return;
    }
    const uint8_t* rows = nullptr;
    int gw = 0;
    if (!UniFont::Pixels(gl.cp, rows, gw)) return;
    int rb = gw / 8;
    for (int row = 0; row < 16; ++row)
        for (int by = 0; by < rb; ++by) {
            uint8_t bits = rows[row * 2 + by];
            for (int bit = 0; bit < 8; ++bit)
                if ((bits >> (7 - bit)) & 1)
                    put(ox + (by * 8 + bit) * ui, oy + row * ui, ui);
        }
}

void DrawLine(const Line& ln, int y, int padX, int ui, int lineH) {
    int bgA = (int)std::lround((float)kBgAlpha * ln.fade);
    int bgW = ln.w + padX * 2;
    if (bgA > 0) {
        for (int yy = y; yy < y + lineH; ++yy) {
            if (yy < 0 || yy >= g_bh) continue;
            uint8_t* row = g_bits + (size_t)yy * g_bw * 4;
            for (int xx = 0; xx < bgW && xx < g_bw; ++xx) {
                uint8_t* p = row + xx * 4;
                p[3] = (uint8_t)std::min(255, p[3] + bgA);   
            }
        }
    }
    int ty = y + (lineH - 16 * ui) / 2;
    int sh = ui;
    uint8_t sr = (uint8_t)(ln.r / 4), sg = (uint8_t)(ln.g / 4), sb = (uint8_t)(ln.b / 4);
    int x = padX;
    for (const Glyph& gl : ln.gs) {
        if (gl.ascii && gl.cp == (unsigned)L' ') { x += gl.adv; continue; }
        DrawGlyph(gl, x + sh, ty + sh, ui, sr, sg, sb, ln.fade);
        x += gl.adv;
    }
    x = padX;
    for (const Glyph& gl : ln.gs) {
        if (gl.ascii && gl.cp == (unsigned)L' ') { x += gl.adv; continue; }
        DrawGlyph(gl, x, ty, ui, ln.r, ln.g, ln.b, ln.fade);
        x += gl.adv;
    }
}

LRESULT CALLBACK ChatWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY:
        if (h == g_hwnd) { g_hwnd = nullptr; g_visible = false; }
        return 0;
    default: return DefWindowProcW(h, msg, wp, lp);
    }
}

bool EnsureWindow() {
    if (g_hwnd && IsWindow(g_hwnd)) return true;
    static bool reg = false;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = ChatWndProc;
        wc.hInstance = hi;
        wc.lpszClassName = L"PET_MCCHAT";
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        reg = true;
    }
    g_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                                 WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                             L"PET_MCCHAT", L"", WS_POPUP, 0, 0, 16, 16,
                             nullptr, nullptr, hi, nullptr);
    return g_hwnd != nullptr;
}

void FreeSurface() {
    if (g_dib) {
        if (g_memdc && g_oldbmp) SelectObject(g_memdc, g_oldbmp);
        DeleteObject(g_dib);
        g_dib = nullptr;
        g_oldbmp = nullptr;
        g_bits = nullptr;
        g_bw = g_bh = 0;
    }
    if (g_memdc) { DeleteDC(g_memdc); g_memdc = nullptr; }
}

bool EnsureSurface(int w, int h) {
    if (!g_memdc) g_memdc = CreateCompatibleDC(nullptr);
    if (!g_memdc) return false;
    if (g_dib && g_bw == w && g_bh == h) return true;
    if (g_dib) {
        SelectObject(g_memdc, g_oldbmp);
        DeleteObject(g_dib);
        g_dib = nullptr;
        g_oldbmp = nullptr;
        g_bits = nullptr;
        g_bw = g_bh = 0;
    }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    g_dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!g_dib || !bits) {
        if (g_dib) DeleteObject(g_dib);
        g_dib = nullptr;
        return false;
    }
    g_oldbmp = SelectObject(g_memdc, g_dib);
    g_bits = (uint8_t*)bits;
    g_bw = w;
    g_bh = h;
    return true;
}

void Render() {
    if (!g_hwnd || !g_on) return;
    MONITORINFO mi{ sizeof(mi) };
    HMONITOR mon = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    if (!mon || !GetMonitorInfoW(mon, &mi)) {
        mi.rcWork = RECT{ 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
        mi.rcMonitor = mi.rcWork;
    }
    const RECT& wa = mi.rcWork;
    int ui = UiScale();
    int maxTextW = kMaxTextW * ui;
    int availW = (wa.right - wa.left) - 24 * ui;
    if (availW < 120 * ui) availW = 120 * ui;
    if (maxTextW > availW) maxTextW = availW;

    std::vector<Line> all;
    for (const Msg& m : g_msgs) {
        float rem = m.life - m.age;
        if (rem <= 0.0f) continue;
        float fade = (m.fade > 0.0f && rem < m.fade) ? (rem / m.fade) : 1.0f;
        fade = std::clamp(fade, 0.0f, 1.0f);
        auto ls = WrapMessage(m, maxTextW, ui, fade);
        for (auto& l : ls) all.push_back(std::move(l));
    }
    if (all.empty()) {
        if (g_visible && g_hwnd) { ShowWindow(g_hwnd, SW_HIDE); g_visible = false; }
        return;
    }
    if (all.size() > (size_t)kMaxLines) all.erase(all.begin(), all.end() - kMaxLines);

    int contentW = 0;
    for (const Line& l : all) contentW = std::max(contentW, l.w + 2 * kPadX * ui);
    int w = std::max(1, contentW);
    int lineH = kLineH * ui;
    int h = std::max(1, (int)all.size() * lineH);
    if (!EnsureSurface(w, h)) return;
    std::memset(g_bits, 0, (size_t)g_bw * g_bh * 4);
    for (size_t i = 0; i < all.size(); ++i)
        DrawLine(all[i], (int)i * lineH, kPadX * ui, ui, lineH);

    
    int left = wa.left + 4 * ui;
    int bottom = wa.bottom - 2 * ui;
    int top = bottom - h;
    if (top < mi.rcMonitor.top + 4) top = mi.rcMonitor.top + 4;
    POINT ptDst{ left, top };
    SIZE sz{ w, h };
    POINT src{ 0, 0 };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    if (!UpdateLayeredWindow(g_hwnd, nullptr, &ptDst, &sz, g_memdc, &src, 0, &bf, ULW_ALPHA)) return;
    if (!g_visible) {
        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        g_visible = true;
        g_raise = true;
    }
    if (g_raise) {
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        g_raise = false;
    }
}

void PushMsg(const std::wstring& text, uint8_t r, uint8_t g, uint8_t b, float life = 10.0f, float fade = 2.0f) {
    if (!g_on || text.empty()) return;
    if (g_msgs.size() >= (size_t)kMaxMsgs) g_msgs.erase(g_msgs.begin());
    Msg m;
    m.text = text;
    m.r = r; m.g = g; m.b = b;
    m.life = life;
    m.fade = fade;
    g_msgs.push_back(std::move(m));
    g_dirty = true;
    g_raise = true;
}

}   

namespace mcchat {

bool On() { return g_on; }

void Toggle(bool on) {
    if (on) {
        if (g_on && g_hwnd) return;
        g_on = true;
        UniFont::Init();   
        EnsureWindow();
        g_dirty = true;
        g_raise = true;
    } else {
        g_on = false;
        if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = nullptr; }
        FreeSurface();
        g_visible = false;
        g_raise = false;
        g_dirty = false;
        g_msgs.clear();
    }
}

void SetAsciiFont(const std::vector<uint8_t>& bgra, int w) {
    if (w <= 0 || bgra.size() < (size_t)w * (size_t)w * 4) return;
    UniFont::Init();
    g_ascii.assign(bgra.begin(), bgra.begin() + (size_t)w * w * 4);
    g_asciiW = w;
    g_asciiReady = true;
    RefreshAsciiAdv();
    g_dirty = true;
}

void Tick(float dt) {
    if (!g_on) return;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;
    bool fading = false;
    for (Msg& m : g_msgs) {
        m.age += dt;
        float rem = m.life - m.age;
        if (rem > 0.0f && m.fade > 0.0f && rem < m.fade) fading = true;
    }
    g_msgs.erase(std::remove_if(g_msgs.begin(), g_msgs.end(),
                                [](const Msg& m) { return m.age >= m.life; }),
                 g_msgs.end());
    if (g_msgs.empty()) {
        if (g_visible && g_hwnd) { ShowWindow(g_hwnd, SW_HIDE); g_visible = false; }
        g_dirty = false;
        g_raise = false;
        return;
    }
    if (g_dirty || fading) {
        Render();
        g_dirty = false;
    }
}

void Shutdown() {
    if (g_on || g_hwnd) Toggle(false);
    g_ascii.clear();
    g_asciiW = 0;
    g_asciiReady = false;
}

void PushJoin(const std::wstring& name) {
    std::wstring n = name.empty() ? L"Steve" : name;
    PushMsg(n + L"加入了" + HostName(), 255, 255, 85);
}

void PushLeave(const std::wstring& name, bool exiting) {
    std::wstring n = name.empty() ? L"Steve" : name;
    PushMsg(n + L"退出了" + HostName(), 255, 255, 85,
            exiting ? 2.4f : 10.0f, exiting ? 1.0f : 2.0f);
}

void PushChat(const std::wstring& name, const std::wstring& text) {
    if (text.empty()) return;
    std::wstring n = name.empty() ? L"Steve" : name;
    PushMsg(L"<" + n + L"> " + text, 255, 255, 255);
}

void PushSystem(const std::wstring& text) {
    PushMsg(text, 170, 170, 170);
}

void PushDeath(const std::wstring& text) {
    PushMsg(text, 255, 255, 255);
}

void PushRawText(const std::wstring& text) {
    PushMsg(text, 255, 255, 255);
}

bool Busy() { return g_on && !g_msgs.empty(); }

}
