#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include "unifont.h"
#include "log.h"


struct UGlyph { uint8_t rows[32]; uint8_t w; };
static std::unordered_map<unsigned, UGlyph> g_glyphs;

static unsigned Hexv(char c) {
    return (c >= '0' && c <= '9') ? c - '0'
         : (c >= 'A' && c <= 'F') ? c - 'A' + 10
         : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : 0;
}

bool UniFont::Init() {
    if (!g_glyphs.empty()) return true;
    HRSRC rs = FindResourceW(nullptr, MAKEINTRESOURCEW(300), RT_RCDATA);
    if (!rs) return false;
    HGLOBAL h = LoadResource(nullptr, rs);
    if (!h) return false;
    const char* p = (const char*)LockResource(h);
    DWORD size = SizeofResource(nullptr, rs);
    if (!p || !size) return false;
    
    const char* end = p + size;
    while (p < end) {
        if (p + 5 > end) break;
        unsigned cp = 0;
        for (int i = 0; i < 4; ++i) {
            char c = p[i];
            unsigned v = (c >= '0' && c <= '9') ? c - '0'
                       : (c >= 'A' && c <= 'F') ? c - 'A' + 10
                       : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : 16;
            if (v == 16) { cp = 0xFFFFFFFFu; break; }
            cp = cp * 16 + v;
        }
        if (cp != 0xFFFFFFFFu && p[4] == ':') {
            p += 5;
            const char* eol = (const char*)memchr(p, '\n', (size_t)(end - p));
            const char* lend = eol ? eol : end;
            while (lend > p && (lend[-1] == '\r' || lend[-1] == ' ')) --lend;   
            UGlyph g{};
            int rowBytes = (int)(lend - p) / 16 / 2;      
            if ((rowBytes == 1 || rowBytes == 2) && (lend - p) == rowBytes * 2 * 16) {
                for (int r = 0; r < 16; ++r)
                    for (int b = 0; b < rowBytes; ++b) {
                        unsigned hi = Hexv(p[(r * rowBytes + b) * 2]);
                        unsigned lo = Hexv(p[(r * rowBytes + b) * 2 + 1]);
                        g.rows[r * 2 + b] = (uint8_t)(hi * 16 + lo);
                    }
                g.w = (uint8_t)(rowBytes * 8);
                g_glyphs.emplace(cp, g);
            }
            p = eol ? eol + 1 : end;
        } else {
            const char* eol = (const char*)memchr(p, '\n', (size_t)(end - p));
            p = eol ? eol + 1 : end;
        }
    }
    Glog("[say] unifont glyphs=%zu (resource %lu bytes)", g_glyphs.size(), size);
    return !g_glyphs.empty();
}

int UniFont::Adv(unsigned cp) {
    auto it = g_glyphs.find(cp);
    return it == g_glyphs.end() ? 0 : (it->second.w == 8 ? 8 : 16);
}

bool UniFont::Pixels(unsigned cp, const uint8_t*& rows, int& w) {
    auto it = g_glyphs.find(cp);
    if (it == g_glyphs.end()) return false;
    rows = it->second.rows;
    w = it->second.w;
    return true;
}

void UniFont::Blit(unsigned cp, uint8_t* dst, int stride, int ox, int oy, int scale,
                   uint8_t r, uint8_t g, uint8_t b) {
    auto it = g_glyphs.find(cp);
    if (it == g_glyphs.end()) return;
    const UGlyph& gl = it->second;
    for (int row = 0; row < 16; ++row) {
        for (int by = 0; by < (gl.w == 8 ? 1 : 2); ++by) {
            uint8_t bits = gl.rows[row * 2 + by];
            for (int bit = 0; bit < 8; ++bit) {
                if (!((bits >> (7 - bit)) & 1)) continue;
                int px = ox + (by * 8 + bit) * scale;
                int py = oy + row * scale;
                for (int sy = 0; sy < scale; ++sy) {
                    int yy = py + sy;
                    if (yy < 0) continue;
                    for (int sx = 0; sx < scale; ++sx) {
                        int xx = px + sx;
                        if (xx < 0 || xx >= stride) continue;
                        uint8_t* q = dst + ((size_t)yy * stride + xx) * 4;
                        q[0] = b; q[1] = g; q[2] = r; q[3] = 255;
                    }
                }
            }
        }
    }
}
