#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <vector>
#include <algorithm>
#include "globals.h"
#include "log.h"
#include "sound.h"
#include "particles.h"
#include "arrows.h"
#include "mobs.h"
#include "pick.h"


std::vector<Arrow> g_arrows;
float g_bowCharge = -1.0f;
float g_trCharge = -1.0f;

namespace {

constexpr float kTridentSpeedTicks = 2.5f;      
constexpr float kTridentSpread = 0.0172275f;    
constexpr float kEmbedPickupTicks = 4.0f;       
constexpr float kTridentRestTicks = 1200.0f;    
constexpr float kArrowRestSeconds = 8.0f;
constexpr float kQuiverSeconds = 0.35f;

struct LaunchVector {
    float vx = 0, vy = 0;
    float depthSpeed = 0;
    float depthEnd = 2.5f;
    float viewScale = 1.0f;
};

struct LaunchOrigin {
    float blockPx = 0;
    float x = 0, y = 0;
};

LaunchOrigin ResolveLaunchOrigin() {
    const float bs = BLOCK_PX * g_scale;
    const float eyeH = (g_p.manualIn.sneak ? 1.27f : 1.62f) * bs;
    LaunchOrigin o;
    o.blockPx = bs;
    o.x = g_p.x;
    o.y = g_p.y - eyeH + 0.1f * bs;   
    return o;
}

float ArrowLaunchPower(float chargeF) {
    const float f = std::clamp(chargeF, 0.0f, 1.0f);
    return std::min((f * f + f * 2.0f) / 3.0f, 1.0f);
}



void ResolveLaunchVector(LaunchVector& vec, float speedPx, float bs, bool trident) {
    float vx, vy, vz;
    g_p.GetViewVec(vx, vy, vz);
    const bool inward = (GetAsyncKeyState('W') & 0x8000) != 0;
    const bool outward = (GetAsyncKeyState('S') & 0x8000) != 0;
    const bool crossLayer = inward || outward;
    if (crossLayer) g_p.GetViewVecAt(g_p.AimYawTarget(), vx, vy, vz);

    float jx = 0.0f, jy = 0.0f, jz = 0.0f;
    if (trident) {
        jx = (Pr01() - Pr01()) * kTridentSpread;
        jy = (Pr01() - Pr01()) * kTridentSpread;
        jz = (Pr01() - Pr01()) * kTridentSpread;
    }
    const float dx = vx + jx;
    const float dy = vy - jy;
    vec.vx = dx * speedPx;
    vec.vy = dy * speedPx;

    if (!crossLayer) return;
    vec.depthSpeed = (vz + jz) * speedPx / bs;
    vec.viewScale = std::clamp(std::sqrt(dx * dx + dy * dy), 0.15f, 1.0f);
    if (inward) {
        POINT mp;
        GetCursorPos(&mp);
        const int tc = (int)std::floor(((float)mp.x - g_worldOx) / bs);
        const int tr = (int)std::floor((g_worldGround - (float)mp.y) / bs);
        vec.depthEnd = (tr >= 0 && g_worldBg.count(CellKey(tc, tr))) ? 1.5f : 2.5f;
    } else {
        vec.depthEnd = -1.0f;
    }
}

Arrow MakeLaunchArrow(const LaunchOrigin& origin, const LaunchVector& vec) {
    Arrow a;
    a.depth = g_p.z;
    a.x = origin.x;
    a.y = origin.y;
    a.vx = vec.vx;
    a.vy = vec.vy;
    a.ang = atan2f(a.vy, a.vx);
    a.dvel = vec.depthSpeed;
    a.dEnd = vec.depthEnd;
    a.axisS = vec.viewScale;
    return a;
}

}   

void ShootArrow(float chargeF) {
    const float f = std::clamp(chargeF, 0.0f, 1.0f);
    const float power = ArrowLaunchPower(chargeF);
    const LaunchOrigin origin = ResolveLaunchOrigin();
    const float v = power * 3.0f * 20.0f * origin.blockPx;
    LaunchVector vec;
    ResolveLaunchVector(vec, v, origin.blockPx, false);
    Arrow a = MakeLaunchArrow(origin, vec);
    a.crit = (power == 1.0f);
    g_arrows.push_back(a);

    const float pitch = 1.0f / (Pr01() * 0.4f + 1.2f) + f * 0.5f;
    Sound::PlayEvent("entity.arrow.shoot", 1.0f, pitch);
    Glog("[bow] shoot f=%.2f power=%.2f v=%.0fpx/s\n", f, power, v);
}


void ShootTrident() {
    const LaunchOrigin origin = ResolveLaunchOrigin();
    const float v = kTridentSpeedTicks * 20.0f * origin.blockPx;
    LaunchVector vec;
    ResolveLaunchVector(vec, v, origin.blockPx, true);
    Arrow a = MakeLaunchArrow(origin, vec);
    a.ownerPet = (g_ctrlSlot >= 0 && g_ctrlSlot < PET_MAX) ? g_ctrlSlot : 0;
    a.trident = true;
    g_arrows.push_back(a);

    Sound::PlayEvent("item.trident.throw", 1.0f, 1.0f);
    Glog("[trident] throw v=%.0fpx/s owner=%d\n", v, a.ownerPet);
}







void SpawnCritParts(const Arrow& a, float bs, float dt) {
    static float acc = 0.0f;                       
    acc += dt * 20.0f * 4.0f;
    while (acc >= 1.0f) {
        acc -= 1.0f;
        MCPart p{};
        
        float mvx = a.vx / 20.0f, mvy = a.vy / 20.0f;
        float i4 = Pr01() * 4.0f;                  
        p.x = a.x + mvx * (i4 / 4.0f);             
        p.y = a.y + mvy * (i4 / 4.0f);
        p.vx = -mvx * 0.4f;                        
        p.vy = -mvy * 0.4f - 0.08f * bs;           
        p.size = 0.075f * bs;                      
        p.life = std::max(6.0f / (Pr01() * 0.8f + 0.6f), 1.0f) / 20.0f;
        float col = Pr01() * 0.3f + 0.6f;          
        p.r = col; p.g = col; p.b = col;
        p.win = 0;                                 
        p.depth = a.depth;                         
                                                   
        p.crit = true;
        g_parts.push_back(p);
    }
    PartCap();
}

namespace {

constexpr float kGravityTicks2 = 0.05f;
constexpr float kDragPerTick = 0.99f;
constexpr int   kFlightSubsteps = 4;

bool IsSolidCell(const std::unordered_map<long long, int>& world, long long key) {
    auto it = world.find(key);
    if (it == world.end()) return false;
    const mc::BlockProps* bp = mc::BlockById(it->second);
    return !(bp && bp->noCollision);
}


bool DetachTridentIfSupportLost(Arrow& a) {
    if (!a.stuckOnBlock) return false;
    auto& world = a.bg ? g_worldBg : g_world;
    if (world.find(CellKey(a.stuckCol, a.stuckRow)) != world.end()) return false;
    a.stuck = 0.0f;
    a.inGroundT = 0.0f;
    a.shakeT = 0.0f;
    a.lifeT = 0.0f;
    a.vx = 0.0f;
    a.vy = 0.0f;
    a.dvel = 0.0f;
    a.axisS = 1.0f;
    a.stuckOnBlock = false;
    return true;
}

void UpdateRestingProjectile(Arrow& a, float dt, float bs) {
    if (a.shakeT > 0.0f) a.shakeT = std::max(0.0f, a.shakeT - dt);
    if (!a.trident) {
        a.stuck -= dt;
        if (a.stuck <= 0.0f) a.stuck = -1.0f;
        return;
    }
    a.inGroundT += dt * 20.0f;
    if (a.inGroundT > kEmbedPickupTicks) a.dealtDamage = true;
    if (DetachTridentIfSupportLost(a)) return;
    a.lifeT += dt * 20.0f;
    if (a.lifeT >= kTridentRestTicks) {
        a.stuck = -1.0f;
        return;
    }
    const int curSlot = (g_ctrlSlot >= 0 && g_ctrlSlot < PET_MAX) ? g_ctrlSlot : 0;
    const bool owned = (a.ownerPet < 0 || a.ownerPet == curSlot);
    const float pdx = a.x - g_p.x;
    const float pdy = a.y - (g_p.y - 0.9f * bs);
    if (owned && a.shakeT <= 0.0f && pdx * pdx + pdy * pdy <= (0.5f * bs) * (0.5f * bs)) {
        Sound::PlayEvent("entity.item.pickup", 0.2f, (Pr01() - Pr01()) * 1.4f + 2.0f);
        a.stuck = -1.0f;
    }
}

void SeatProjectile(Arrow& a, float nx, float ny, int col, int row,
                    bool isBg, float bx0, float bx1, float byT, float byB,
                    bool anchoredToBlock, float bs) {
    if (a.trident && anchoredToBlock) {
        
        float hx = nx, hy = ny;
        bool hitXFace = false;
        if (a.x < bx0 && a.vx > 0.0f) {
            const float t = (bx0 - a.x) / std::max(1e-3f, nx - a.x);
            hx = bx0;
            hy = a.y + (ny - a.y) * t;
            hitXFace = true;
        } else if (a.x > bx1 && a.vx < 0.0f) {
            const float t = (bx1 - a.x) / std::min(-1e-3f, nx - a.x);
            hx = bx1;
            hy = a.y + (ny - a.y) * t;
            hitXFace = true;
        }
        if (!hitXFace) {
            if (a.y < byT && a.vy > 0.0f) {
                const float t = (byT - a.y) / std::max(1e-3f, ny - a.y);
                hy = byT;
                hx = a.x + (nx - a.x) * t;
            } else if (a.y > byB && a.vy < 0.0f) {
                const float t = (byB - a.y) / std::min(-1e-3f, ny - a.y);
                hy = byB;
                hx = a.x + (nx - a.x) * t;
            }
        }
        hx = std::clamp(hx, bx0, bx1);
        hy = std::clamp(hy, byT, byB);
        const float sx = (a.vx > 0.0f) ? 1.0f : (a.vx < 0.0f ? -1.0f : 0.0f);
        const float sy = (a.vy > 0.0f) ? 1.0f : (a.vy < 0.0f ? -1.0f : 0.0f);
        a.x = hx - sx * 0.05f * bs;
        a.y = hy - sy * 0.05f * bs;
    } else {
        a.x = std::clamp(nx, bx0, bx1 - 0.5f);
        a.y = std::clamp(ny, byT + 0.5f, byB);
    }
    a.stuck = a.trident ? 1.0e9f : kArrowRestSeconds;
    a.shakeT = kQuiverSeconds;
    Sound::PlayEvent(a.trident ? "item.trident.hit_ground" : "entity.arrow.hit",
                     1.0f, 1.2f / (Pr01() * 0.2f + 0.9f));
    a.bg = isBg;
    if (a.trident) {
        a.inGroundT = 0.0f;
        a.lifeT = 0.0f;
        a.stuckOnBlock = anchoredToBlock;
        a.stuckCol = col;
        a.stuckRow = row;
        a.dvel = 0.0f;
        a.axisS = 1.0f;
    }
    Glog("[arrow] stuck cell=(%d,%d) depth=%.1f %s\n", col, row, a.depth,
         isBg ? (a.depth >= 2.4f ? "wallpaper" : "bg") : "fg");
}

void AdvanceFlightSubstep(Arrow& a, float dt, float bs) {
    const float subDt = dt / (float)kFlightSubsteps;
    if (a.dvel > 0.0f && a.depth < a.dEnd) {
        a.depth = std::min(a.dEnd, a.depth + a.dvel * subDt);
    } else if (a.dvel < 0.0f) {
        a.depth += a.dvel * subDt;
        if (a.depth <= 0.15f) a.stuck = 0.01f;
    }
    const float nx = a.x + a.vx * subDt;
    const float ny = a.y + a.vy * subDt;
    const int col = (int)std::floor((nx - g_worldOx) / bs);
    const int row = (int)std::floor((g_worldGround - ny) / bs);
    const long long key = CellKey(col, row);
    const bool hitFg = row >= 0 && IsSolidCell(g_world, key);
    const bool hitBg = row >= 0 && IsSolidCell(g_worldBg, key) && !hitFg;

    const float bx0 = g_worldOx + col * bs;
    const float bx1 = bx0 + bs;
    const float byB = g_worldGround - row * bs;
    const float byT = byB - bs;

    bool landed = false;
    if (a.dvel > 0.0f) {
        if (a.depth < 1.5f) {
            if (hitFg) {
                SeatProjectile(a, nx, ny, col, row, false, bx0, bx1, byT, byB, true, bs);
                landed = true;
            }
        } else if (hitBg) {
            a.depth = 1.5f;
            SeatProjectile(a, nx, ny, col, row, true, bx0, bx1, byT, byB, true, bs);
            landed = true;
        } else if (a.depth >= 2.5f) {
            SeatProjectile(a, nx, ny, col, row, true, nx, nx + 1.0f, ny - 1.0f, ny, false, bs);
            landed = true;
        }
    } else if (row >= 0 && (hitFg || hitBg)) {
        SeatProjectile(a, nx, ny, col, row, hitBg, bx0, bx1, byT, byB, true, bs);
        landed = true;
    }

    if (!landed && a.y < g_worldGround && ny >= g_worldGround) {
        float groundNx = nx;
        if (a.trident) {
            const float t = (g_worldGround - a.y) / std::max(1e-3f, ny - a.y);
            a.x += (nx - a.x) * t;
            const float sx = (a.vx > 0.0f) ? 1.0f : (a.vx < 0.0f ? -1.0f : 0.0f);
            a.x -= sx * 0.05f * bs;
            groundNx = a.x;
        }
        SeatProjectile(a, groundNx, ny, col, row, a.depth >= 1.5f,
                       groundNx, groundNx + 1.0f,
                       g_worldGround - 0.5f, g_worldGround + 0.5f, false, bs);
        landed = true;
    }
    if (!landed) {
        a.x = nx;
        a.y = ny;
        a.ang = atan2f(a.vy, a.vx);
    }
}

void RecordTrailPoint(Arrow& a) {
    if (a.trail.size() >= 240) a.trail.erase(a.trail.begin(), a.trail.begin() + 2);
    a.trail.push_back(a.x);
    a.trail.push_back(a.y);
    if (a.trail.size() == 2)
        Glog("[trail] record start x=%d y=%d dvel=%.1f hitbox=%d ipcAlive=%d\n",
             (int)a.x, (int)a.y, a.dvel, (int)g_showHitbox,
             (int)(g_ipcHwnd && IsWindow(g_ipcHwnd)));
}

void RunFreeFlight(Arrow& a, float dt, float bs, float drag, float gravity) {
    for (int s = 0; s < kFlightSubsteps && a.stuck <= 0.0f; ++s)
        AdvanceFlightSubstep(a, dt, bs);
    if (a.stuck <= 0.0f) {
        a.vx *= drag;
        a.vy *= drag;
        a.vy += gravity * dt;
        RecordTrailPoint(a);
    }
}

}   


void UpdateArrows(float dt) {
    if (g_arrows.empty()) return;
    const float bs = BLOCK_PX * g_scale;
    const float gravity = kGravityTicks2 * 20.0f * 20.0f * bs;
    const float drag = powf(kDragPerTick, dt * 20.0f);
    for (Arrow& a : g_arrows) {
        if (a.stuck > 0.0f) {
            UpdateRestingProjectile(a, dt, bs);
            continue;
        }
        if (a.stuck < 0.0f) continue;
        if (a.crit) SpawnCritParts(a, bs, dt);
        RunFreeFlight(a, dt, bs, drag, gravity);
    }
    g_arrows.erase(std::remove_if(g_arrows.begin(), g_arrows.end(), [&](const Arrow& a) {
        if (a.stuck < 0.0f) return true;
        if (a.stuck > 0.0f) return false;
        const int sw = GetSystemMetrics(SM_CXSCREEN);
        const int sh = GetSystemMetrics(SM_CYSCREEN);
        return a.x < -200 || a.x > sw + 200 || a.y > sh + 200 || a.y < -200;
    }), g_arrows.end());
}
