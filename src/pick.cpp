#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <vector>
#include <algorithm>
#include "globals.h"
#include "pick.h"










PickHit ClipView(float eyeX, float eyeY, float vx, float vy, float vz, float reach, float bs,
                        float eyeZ) {
    PickHit out;
    const float ox = g_worldOx, gy = g_worldGround;
    float bx = (eyeX - ox) / bs, by = (gy - eyeY) / bs, bz = eyeZ;
    float dxv = vx, dyv = -vy, dzv = vz;   
    if (std::sqrt(dxv * dxv + dyv * dyv + dzv * dzv) < 1e-4f) return out;
    int c = (int)std::floor(bx), r = (int)std::floor(by), band = (int)std::floor(bz);
    
    
    
    {
        auto f0 = g_world.find(CellKey(c, r));
        if (band == 0 && f0 != g_world.end()) {
            out.fHit = true; out.fKind = f0->second;
            out.fCol = c; out.fRow = r;
            out.fHx = eyeX; out.fHy = eyeY; out.fHz = eyeZ;
            out.fIdx = -1;
        }
    }
    const int sx = dxv > 0 ? 1 : -1, sy = dyv > 0 ? 1 : -1, sz = dzv > 0 ? 1 : -1;
    const float tDx = dxv != 0 ? 1.0f / std::abs(dxv) : 1e9f;   
    const float tDy = dyv != 0 ? 1.0f / std::abs(dyv) : 1e9f;
    const float tDz = dzv != 0 ? 1.0f / std::abs(dzv) : 1e9f;
    float tMx = dxv > 0 ? ((c + 1) - bx) / dxv : (dxv < 0 ? (c - bx) / dxv : 1e9f);
    float tMy = dyv > 0 ? ((r + 1) - by) / dyv : (dyv < 0 ? (r - by) / dyv : 1e9f);
    float tMz = dzv > 0 ? ((band + 1) - bz) / dzv : (dzv < 0 ? (band - bz) / dzv : 1e9f);
    int idx = 0;
    for (;;) {
        int fdx = 0, fdy = 0, fdz = 0;
        float t;
        if (tMx < tMy && tMx < tMz) { t = tMx; c += sx; tMx += tDx; fdx = -sx; }
        else if (tMy < tMz)         { t = tMy; r += sy; tMy += tDy; fdy = -sy; }
        else                        { t = tMz; band += sz; tMz += tDz; fdz = -sz; }
        if (t > reach) break;   
        if (r < 0) {            
            out.gHit = true; out.gCol = c;
            out.hx = ox + (bx + dxv * t) * bs; out.hy = gy;
            out.hz = eyeZ + dzv * t;
            break;
        }
        if (band >= 2) {
            
            
            
            
            if (fdz < 0) {
                out.wall = true; out.isBg = true;
                out.col = c; out.row = r;
                out.fdx = 0; out.fdy = 0; out.fdz = 0;
                out.hx = ox + (bx + dxv * t) * bs; out.hy = gy - (by + dyv * t) * bs;
                out.hz = eyeZ + dzv * t;
            }
            break;   
        }
        if (band < 0) break;    
        long long k = CellKey(c, r);
        if (band == 0) {
            auto f = g_world.find(k);
            if (!out.fHit && f != g_world.end()) {
                out.fHit = true; out.fKind = f->second;
                out.fCol = c; out.fRow = r; out.fFdx = fdx; out.fFdy = fdy;
                out.fFdz = fdz;
                out.fHx = ox + (bx + dxv * t) * bs; out.fHy = gy - (by + dyv * t) * bs;
                out.fHz = eyeZ + dzv * t;
                out.fIdx = idx;
            }
        } else {   
            auto b = g_worldBg.find(k);
            if (!out.bHit && b != g_worldBg.end()) {
                out.bHit = true; out.bKind = b->second;
                out.bCol = c; out.bRow = r; out.bFdx = fdx; out.bFdy = fdy;
                out.bFdz = fdz;
                out.bHx = ox + (bx + dxv * t) * bs; out.bHy = gy - (by + dyv * t) * bs;
                out.bHz = eyeZ + dzv * t;
                out.bIdx = idx;
            }
        }
        if (out.fHit && out.bHit) break;
        ++idx;
    }
    
    
    if (out.fHit) {
        out.hit = true; out.isBg = false; out.kind = out.fKind;
        out.col = out.fCol; out.row = out.fRow; out.fdx = out.fFdx; out.fdy = out.fFdy;
        out.fdz = out.fFdz;
        out.hx = out.fHx; out.hy = out.fHy;
        out.hz = out.fHz;
    } else if (out.bHit) {
        out.hit = true; out.isBg = true; out.kind = out.bKind;
        out.col = out.bCol; out.row = out.bRow; out.fdx = out.bFdx; out.fdy = out.bFdy;
        out.fdz = out.bFdz;
        out.hx = out.bHx; out.hy = out.bHy;
        out.hz = out.bHz;
    } else if (out.gHit) {
        out.hit = true; out.ground = true; out.col = out.gCol; out.row = 0;
    } else if (out.wall) {
        
        
        out.hit = true; out.isBg = true; out.col = out.col; out.row = out.row;
    }
    return out;
}


float CursorTargetDepth(int sx, int sy) {
    float bs = BLOCK_PX * g_scale;
    int col = (int)std::floor(((float)sx - g_worldOx) / bs);
    int row = (int)std::floor((g_worldGround - (float)sy) / bs);
    if (row >= 0) {
        if (g_world.count(CellKey(col, row))) return 0.5f;     
        if (g_worldBg.count(CellKey(col, row))) return 1.5f;   
    }
    return -1.0f;   
}
