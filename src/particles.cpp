#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <vector>
#include <random>
#include <algorithm>
#include "globals.h"
#include "log.h"
#include "particles.h"


std::vector<MCPart> g_parts;
static std::mt19937 g_prng{ 20261021 };

float Pr01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(g_prng); }



void PartVel(MCPart& p, float xa, float ya, float za, float bs) {
    float xd = xa + (Pr01() * 2.0f - 1.0f) * 0.4f;
    float yd = ya + (Pr01() * 2.0f - 1.0f) * 0.4f;
    float zd = za + (Pr01() * 2.0f - 1.0f) * 0.4f;
    float speed = (Pr01() + Pr01() + 1.0f) * 0.15f;
    float dd = std::sqrt(xd * xd + yd * yd + zd * zd);
    xd = xd / dd * speed * 0.4f;
    yd = yd / dd * speed * 0.4f + 0.1f;
    zd = zd / dd * speed * 0.4f;
    p.vx = -xd * bs;   
    p.vy = -yd * bs;   
}


float PartLife() { return 4.0f / (Pr01() * 0.9f + 0.1f) / 20.0f; }



float PartSize(float extra, float bs) {
    return 0.1f * (Pr01() * 0.5f + 0.5f) * 2.0f / 2.0f * extra * bs;
}

void PartCap() {
    if (g_parts.size() > 800) g_parts.erase(g_parts.begin(), g_parts.begin() + (g_parts.size() - 800));
}











void SpawnBreakBurst(float bx0, float byB, float bs, int kind, int win) {
    for (int xx = 0; xx < 4; ++xx)
    for (int yy = 0; yy < 4; ++yy)
    for (int zz = 0; zz < 4; ++zz) {
        float relX = (xx + 0.5f) / 4.0f, relY = (yy + 0.5f) / 4.0f, relZ = (zz + 0.5f) / 4.0f;
        MCPart p{};
        p.x = bx0 + relX * bs;
        p.y = byB - relY * bs;
        PartVel(p, relX - 0.5f, relY - 0.5f, relZ - 0.5f, bs);
        p.size = PartSize(1.0f, bs);
        p.half = 0.1f * bs;              
        p.life = PartLife();
        p.uo = Pr01() * 3.0f; p.vo = Pr01() * 3.0f;
        p.tex = kind; p.win = win;
        g_parts.push_back(p);
    }
    PartCap();
}





void SpawnHitChip(float bx0, float byB, float bs, int kind, int win) {
    MCPart p{};
    p.x = bx0 + (0.1f + Pr01() * 0.8f) * bs;
    p.y = byB - (0.1f + Pr01() * 0.8f) * bs;
    p.vy = -0.08f * bs;                  
    p.size = PartSize(0.6f, bs);
    p.half = 0.06f * bs;                 
    p.life = PartLife();
    p.uo = Pr01() * 3.0f; p.vo = Pr01() * 3.0f;
    p.tex = kind; p.win = win;
    g_parts.push_back(p);
    PartCap();
}





void SpawnEatCrumbs(const Pet& pt, int itemId, int count) {
    if (itemId < 0 || count <= 0) return;
    const float bs = BLOCK_PX * g_scale;
    const int facing = pt.p.facing < 0 ? -1 : 1;
    for (int i = 0; i < count; ++i) {
        MCPart p{};
        const float lat = (Pr01() - 0.5f) * 0.3f;              
        (void)lat;
        const float y1 = -Pr01() * 0.6f - 0.3f;                
        p.x = pt.p.x + facing * 0.6f * bs;                     
        p.y = pt.p.y - (1.62f + y1) * bs;                      
        const float dx = facing * ((Pr01() - 0.5f) * 0.1f);    
        const float dy = Pr01() * 0.1f + 0.1f + 0.05f;
        p.vx = dx * bs * 0.6f;                                 
        p.vy = -dy * bs;                                       
        p.size = PartSize(1.0f, bs);
        p.half = 0.1f * bs;
        p.life = PartLife();
        p.uo = Pr01() * 0.75f; p.vo = Pr01() * 0.75f;          
        p.item = itemId;
        p.win = 0;
        g_parts.push_back(p);
    }
    PartCap();
}






void UpdateParts(float dt) {
    float bs = BLOCK_PX * g_scale;
    for (auto it = g_parts.begin(); it != g_parts.end(); ) {
        MCPart& p = *it;
        p.age += dt;
        if (p.age >= p.life) { it = g_parts.erase(it); continue; }
        if (p.stopped) { ++it; continue; }
        float ticks = dt * 20.0f;
        if (p.crit) {
            p.vy += 0.04f * 0.5f * bs * ticks;            
            p.x += p.vx * ticks;
            p.y += p.vy * ticks;
            float fr = std::pow(0.7f, ticks);             
            p.vx *= fr; p.vy *= fr;
            p.g *= std::pow(0.96f, ticks);                
            p.b *= std::pow(0.9f, ticks);
            ++it; continue;                               
        }
        p.vy += 0.04f * bs * ticks;                       
        float nx = p.x + p.vx * ticks;
        float ny = p.y + p.vy * ticks;
        bool landed = false;
        auto forWinBoxes = [&](auto&& fn) {
            const std::unordered_map<long long, int>* set = p.win ? &g_world : &g_worldBg;
            for (const auto& kv : *set) {
                int c = (int)(kv.first >> 32), r = (int)(kv.first & 0xffffffff);
                fn(g_worldOx + c * bs, g_worldGround - (r + 1) * bs,
                   g_worldOx + (c + 1) * bs, g_worldGround - r * bs);
            }
        };
        
        if (p.vy > 0.0f) {
            float bestY = 1e9f;
            forWinBoxes([&](float x0, float topY, float x1, float) {
                if (p.x + p.half > x0 && p.x - p.half < x1 &&
                    p.y <= topY && ny >= topY && topY < bestY) bestY = topY;
            });
            if (bestY < 1e8f) { ny = bestY; landed = true; }
            else if (ny >= g_worldGround && p.y <= g_worldGround) { ny = g_worldGround; landed = true; }
        } else {
            
            
            forWinBoxes([&](float x0, float, float x1, float botY) {
                if (p.x + p.half > x0 && p.x - p.half < x1 &&
                    p.y >= botY && ny < botY) { ny = botY; p.vy = 0.0f; p.stopped = true; }
            });
        }
        
        if (p.vx != 0.0f) {
            forWinBoxes([&](float x0, float topY, float x1, float botY) {
                if (p.vx == 0.0f) return;
                bool inNew = nx + p.half > x0 && nx - p.half < x1 &&
                             p.y > topY && p.y - 2.0f * p.half < botY;
                bool inOld = p.x + p.half > x0 && p.x - p.half < x1 &&
                             p.y > topY && p.y - 2.0f * p.half < botY;
                if (inNew && !inOld) {
                    nx = p.vx > 0.0f ? x0 - p.half : x1 + p.half;
                    p.vx = 0.0f;
                }
            });
        }
        p.x = nx; p.y = ny;
        
        float fr = std::pow(0.98f, ticks);
        p.vx *= fr; p.vy *= fr;
        if (landed) { p.vx *= std::pow(0.7f, ticks); p.vy = 0.0f; p.stopped = true; }
        ++it;
    }
}


