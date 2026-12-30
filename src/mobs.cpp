#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <vector>
#include <initializer_list>
#include <algorithm>
#include "globals.h"
#include "log.h"
#include "sound.h"
#include "particles.h"
#include "dropitems.h"
#include "lighting.h"
#include "arrows.h"
#include "survival.h"
#include "mobs.h"

std::vector<Mob> g_mobs;
static constexpr int kMobCap = 16;


static const float kMobSpeed[N_MOB_DEF]    = { 0.25f, 0.2f, 0.25f, 0.25f, 0.23f };
static const float kMobSpeedMod[N_MOB_DEF] = { 1.0f, 1.0f, 1.0f, 0.8f, 1.0f };   
static const float kMobPanicMod[N_MOB_DEF] = { 1.25f, 2.0f, 1.4f, 1.0f, 1.0f };  
static const float kMobW[N_MOB_DEF]        = { 0.9f, 0.9f, 0.4f, 0.6f, 0.6f };   
static const float kMobH[N_MOB_DEF]        = { 0.9f, 1.4f, 0.7f, 1.7f, 1.95f };  
static const float kMobShadow[N_MOB_DEF]   = { 0.7f, 0.7f, 0.3f, 0.5f, 0.5f };   
static const float kMobLookDist[N_MOB_DEF] = { 6.0f, 6.0f, 6.0f, 8.0f, 8.0f };   
static const char* const kMobAmbient[N_MOB_DEF] = { "entity.pig.ambient", "entity.cow.ambient",
    "entity.chicken.ambient", nullptr, "entity.zombie.ambient" };                
static const char* const kMobHurt[N_MOB_DEF]    = { "entity.pig.hurt", "entity.cow.hurt",
    "entity.chicken.hurt", "entity.creeper.hurt", "entity.zombie.hurt" };
static constexpr float kCreeperMaxSwell = 30.0f;   
static constexpr float kCreeperRadius   = 3.0f;    
static constexpr float kZombieFollow    = 35.0f;   
static constexpr float kZombieReachB    = 1.428f;  

static const float kMobMaxHealth[N_MOB_DEF] = { 10.0f, 10.0f, 4.0f, 20.0f, 20.0f };
static const float kMobArmor[N_MOB_DEF]     = { 0.0f, 0.0f, 0.0f, 0.0f, 2.0f };   
static const float kZombieAttackDmg         = 3.0f;   
static const float kInvulnDuration          = 1.0f;   
static const float kDeathDuration           = 1.0f;   
static const char* const kMobDeath[N_MOB_DEF] = { "entity.pig.death", "entity.cow.death",
    "entity.chicken.death", "entity.creeper.death", "entity.zombie.death" };

static unsigned int s_mobNextUid = 1;
static unsigned int s_mobGrabUid = 0;
static float s_mobGrabOffX = 0.0f, s_mobGrabOffY = 0.0f;
static bool MobIsGrabbed(const Mob& mb) {
    return s_mobGrabUid != 0 && mb.uid == s_mobGrabUid && mb.deathT <= 0.0f;
}

float MobMaxHealth(int type) {
    return (type >= 0 && type < N_MOB_DEF) ? kMobMaxHealth[type] : 10.0f;
}


static int RollLootCount(int a, int b) {
    const int v = a + (int)(Pr01() * (float)(b - a + 1));
    return std::clamp(v, a, b);
}


static void ReleaseMobLoot(const Mob& mb, float bs, bool byPlayer) {
    const int band = mb.fgLayer ? 0 : 1;
    const float hpx = kMobH[mb.type] * bs;
    auto drop = [&](int item, int cnt) {
        if (cnt > 0) DropMobLootAt(mb.x, mb.y, hpx, bs, band, item, cnt);
    };
    switch (mb.type) {
    case MOB_PIG:
        drop(2026, RollLootCount(1, 3));
        break;
    case MOB_COW:
        drop(2034, RollLootCount(0, 2));
        drop(2024, RollLootCount(1, 3));
        break;
    case MOB_CHICKEN:
        drop(2033, RollLootCount(0, 2));
        drop(2028, 1);
        break;
    case MOB_CREEPER:
        drop(2035, RollLootCount(0, 2));
        break;
    case MOB_ZOMBIE:
        drop(2030, RollLootCount(0, 2));
        if (byPlayer && Pr01() < 0.025f) {
            static const int rare[3] = { 2003, 2036, 2037 };
            drop(rare[std::clamp((int)(Pr01() * 3.0f), 0, 2)], 1);
        }
        break;
    default:
        break;
    }
}

static void ReactToHit(Mob& mb, float dirFromSource, float bs, int actorPetId) {
    mb.hurtT = 0.5f;
    mb.limbAmount = 1.5f;
    mb.vx = mb.vx * 0.5f + dirFromSource * 0.4f * 20.0f * bs;
    if (mb.onGround)
        mb.vy = std::min(mb.vy * 0.5f - 0.4f * 20.0f * bs, 0.0f);
    if (kMobHurt[mb.type])
        Sound::PlayEvent(kMobHurt[mb.type], 1.0f, (Pr01() - Pr01()) * 0.2f + 1.0f);
    PetEventPush(PET_EV_MOB_HIT, actorPetId, 0, mb.x, mb.y - kMobH[mb.type] * bs * 0.5f, mb.type);
    if (mb.type == MOB_PIG || mb.type == MOB_COW || mb.type == MOB_CHICKEN) {
        mb.panicT = 4.0f;
        mb.panicDir = dirFromSource >= 0 ? 1 : -1;
        mb.walking = false;
        mb.lookT = 0;
    } else if (mb.type == MOB_ZOMBIE && actorPetId != 0) {
        mb.hasTarget = true;
        mb.aggressive = true;
    }
}

static void BeginMobDeath(Mob& mb, float bs, bool byPlayer) {
    if (mb.deathT > 0.0f) return;
    mb.health = 0.0f;
    mb.deathT = kDeathDuration;
    mb.attackCd = 1.0f;
    mb.attackT = 0.0f;
    mb.aggressive = false;
    mb.hurtT = 0.5f;
    if (kMobDeath[mb.type])
        Sound::PlayEvent(kMobDeath[mb.type], 1.0f, (Pr01() - Pr01()) * 0.2f + 1.0f);
    ReleaseMobLoot(mb, bs, byPlayer);
    Glog("[mob] death type=%d cellX=%.0f y=%.0f byPlayer=%d\n", mb.type, mb.x, mb.y, (int)byPlayer);
}


float WrapAngle(float a) {
    a = std::fmod(a + 3.14159265f, 6.2831853f);
    if (a < 0.0f) a += 6.2831853f;
    return a - 3.14159265f;
}


float TurnToward(float cur, float tgt, float maxDeg, float dt) {
    const float diff = WrapAngle(tgt - cur);
    const float step = maxDeg * (3.14159265f / 180.0f) * std::max(dt * 20.0f, 1e-4f);
    if (std::abs(diff) <= step) return tgt;
    return cur + (diff > 0.0f ? step : -step);
}


float LimitHeadOffset(float head, float body, float limRad) {
    return body + std::clamp(WrapAngle(head - body), -limRad, limRad);
}


void SteerBodyToDir(Mob& mb, int dir, float dt) {
    mb.dir = dir;
    mb.yaw = TurnToward(mb.yaw, dir > 0 ? -1.5707963f : 1.5707963f, 20.0f, dt);
}


enum class MotionKind { None, LegSwing, RightArm, LeftArm, RightWing, LeftWing };
struct RigBoxSpec { int u, v; float x, y, z, w, h, d; bool mirror; };
struct RigPart {
    PartMesh mesh;
    float px = 0, py = 0, pz = 0;
    float baseRx = 0;
    MotionKind motion = MotionKind::None;
    float phase = 0;
    bool head = false;
};
struct RigModel {
    std::vector<RigPart> parts;
    int tex = 0;
    float invU = 1.0f / 64.0f, invV = 1.0f / 64.0f;
};
static RigModel g_rigModels[N_MOB_DEF];
static bool g_rigBuilt = false;

constexpr float kRigQuarter = 3.14159265f * 0.5f;
constexpr float kRigHalf = 3.14159265f;

void AppendRigBoxes(RigPart& part, const RigModel& model, std::initializer_list<RigBoxSpec> boxes) {
    for (const RigBoxSpec& spec : boxes) {
        PartMesh box = BuildBox(spec.u, spec.v, spec.x, spec.y, spec.z,
                                spec.w, spec.h, spec.d, spec.mirror, model.invU, model.invV);
        part.mesh.verts.insert(part.mesh.verts.end(), box.verts.begin(), box.verts.end());
    }
}

void AddRigNode(RigModel& model, float px, float py, float pz, float baseRx,
                MotionKind motion, float phase, bool head, std::initializer_list<RigBoxSpec> boxes) {
    RigPart part;
    part.px = px;
    part.py = py;
    part.pz = pz;
    part.baseRx = baseRx;
    part.motion = motion;
    part.phase = phase;
    part.head = head;
    AppendRigBoxes(part, model, boxes);
    model.parts.push_back(std::move(part));
}

void AddRigLeg(RigModel& model, float px, float pz, float h, bool mirror, float phase) {
    AddRigNode(model, px, 24.0f - h, pz, 0.0f, MotionKind::LegSwing, phase, false,
               { { 0, 16, -2.0f, 0.0f, -2.0f, 4.0f, h, 4.0f, mirror } });
}

void BuildRigModels() {
    
    {
        RigModel m; m.tex = MOB_PIG;
        AddRigNode(m, 0, 12, -6, 0.0f, MotionKind::None, 0.0f, true, {
            { 0, 0, -4.0f, -4.0f, -8.0f, 8.0f, 8.0f, 8.0f, false },
            { 16, 16, -2.0f, 0.0f, -9.0f, 4.0f, 3.0f, 1.0f, false },
        });
        AddRigNode(m, 0, 11, 2, kRigQuarter, MotionKind::None, 0.0f, false, {
            { 28, 8, -5.0f, -10.0f, -7.0f, 10.0f, 16.0f, 8.0f, false },
        });
        AddRigLeg(m, -3,  7, 6, false, 0.0f);
        AddRigLeg(m,  3,  7, 6, true,  kRigHalf);
        AddRigLeg(m, -3, -5, 6, false, kRigHalf);
        AddRigLeg(m,  3, -5, 6, true,  0.0f);
        g_rigModels[MOB_PIG] = std::move(m);
    }
    
    {
        RigModel m; m.tex = MOB_COW;
        AddRigNode(m, 0, 4, -8, 0.0f, MotionKind::None, 0.0f, true, {
            { 0, 0, -4.0f, -4.0f, -6.0f, 8.0f, 8.0f, 6.0f, false },
            { 1, 33, -3.0f, 1.0f, -7.0f, 6.0f, 3.0f, 1.0f, false },
            { 22, 0, -5.0f, -5.0f, -5.0f, 1.0f, 3.0f, 1.0f, false },
            { 22, 0, 4.0f, -5.0f, -5.0f, 1.0f, 3.0f, 1.0f, true },
        });
        AddRigNode(m, 0, 5, 2, kRigQuarter, MotionKind::None, 0.0f, false, {
            { 18, 4, -6.0f, -10.0f, -7.0f, 12.0f, 18.0f, 10.0f, false },
            { 52, 0, -2.0f, 2.0f, -8.0f, 4.0f, 6.0f, 1.0f, false },
        });
        AddRigLeg(m, -4,  7, 12, false, 0.0f);
        AddRigLeg(m,  4,  7, 12, true,  kRigHalf);
        AddRigLeg(m, -4, -5, 12, false, kRigHalf);
        AddRigLeg(m,  4, -5, 12, true,  0.0f);
        g_rigModels[MOB_COW] = std::move(m);
    }
    
    {
        RigModel m; m.tex = MOB_CHICKEN; m.invV = 1.0f / 32.0f;
        AddRigNode(m, 0, 15, -4, 0.0f, MotionKind::None, 0.0f, true, {
            { 0, 0, -2.0f, -6.0f, -2.0f, 4.0f, 6.0f, 3.0f, false },
            { 14, 0, -2.0f, -4.0f, -4.0f, 4.0f, 2.0f, 2.0f, false },
            { 14, 4, -1.0f, -2.0f, -3.0f, 2.0f, 2.0f, 2.0f, false },
        });
        AddRigNode(m, 0, 16, 0, kRigQuarter, MotionKind::None, 0.0f, false, {
            { 0, 9, -3.0f, -4.0f, -3.0f, 6.0f, 8.0f, 6.0f, false },
        });
        AddRigNode(m, -2, 19, 1, 0.0f, MotionKind::LegSwing, 0.0f, false, {
            { 26, 0, -1.0f, 0.0f, -3.0f, 3.0f, 5.0f, 3.0f, false },
        });
        AddRigNode(m, 1, 19, 1, 0.0f, MotionKind::LegSwing, kRigHalf, false, {
            { 26, 0, -1.0f, 0.0f, -3.0f, 3.0f, 5.0f, 3.0f, true },
        });
        AddRigNode(m, -4, 13, 0, 0.0f, MotionKind::RightWing, 0.0f, false, {
            { 24, 13, 0.0f, 0.0f, -3.0f, 1.0f, 4.0f, 6.0f, false },
        });
        AddRigNode(m, 4, 13, 0, 0.0f, MotionKind::LeftWing, 0.0f, false, {
            { 24, 13, -1.0f, 0.0f, -3.0f, 1.0f, 4.0f, 6.0f, true },
        });
        g_rigModels[MOB_CHICKEN] = std::move(m);
    }
    
    {
        RigModel m; m.tex = MOB_CREEPER; m.invV = 1.0f / 32.0f;
        AddRigNode(m, 0, 6, 0, 0.0f, MotionKind::None, 0.0f, true, {
            { 0, 0, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, false },
        });
        AddRigNode(m, 0, 6, 0, 0.0f, MotionKind::None, 0.0f, false, {
            { 16, 16, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, false },
        });
        AddRigLeg(m, -2,  4, 6, false, 0.0f);
        AddRigLeg(m,  2,  4, 6, true,  kRigHalf);
        AddRigLeg(m, -2, -4, 6, false, kRigHalf);
        AddRigLeg(m,  2, -4, 6, true,  0.0f);
        g_rigModels[MOB_CREEPER] = std::move(m);
    }
    
    {
        RigModel m; m.tex = MOB_ZOMBIE;
        AddRigNode(m, 0, 0, 0, 0.0f, MotionKind::None, 0.0f, true, {
            { 0, 0, -4.0f, -8.0f, -4.0f, 8.0f, 8.0f, 8.0f, false },
        });
        AddRigNode(m, 0, 0, 0, 0.0f, MotionKind::None, 0.0f, false, {
            { 16, 16, -4.0f, 0.0f, -2.0f, 8.0f, 12.0f, 4.0f, false },
        });
        AddRigNode(m, -5, 2, 0, 0.0f, MotionKind::RightArm, 0.0f, false, {
            { 40, 16, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, false },
        });
        AddRigNode(m, 5, 2, 0, 0.0f, MotionKind::LeftArm, 0.0f, false, {
            { 40, 16, -3.0f, -2.0f, -2.0f, 4.0f, 12.0f, 4.0f, true },
        });
        AddRigNode(m, -1.9f, 12, 0, 0.0f, MotionKind::LegSwing, 0.0f, false, {
            { 0, 16, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, false },
        });
        AddRigNode(m, 1.9f, 12, 0, 0.0f, MotionKind::LegSwing, kRigHalf, false, {
            { 0, 16, -2.0f, 0.0f, -2.0f, 4.0f, 12.0f, 4.0f, true },
        });
        g_rigModels[MOB_ZOMBIE] = std::move(m);
    }
    g_rigBuilt = true;
}






void SpawnMobAt(int type, int col, int row, bool fg) {
    if (type < 0 || type >= N_MOB_DEF) return;
    if (!g_rigBuilt) BuildRigModels();
    if (g_mobs.size() >= kMobCap) g_mobs.erase(g_mobs.begin());   
    float bs = BLOCK_PX * g_scale;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    col = std::clamp(col, 0, std::max(0, (int)((float)sw / bs) - 1));
    row = std::clamp(row, 0, 64);
    
    
    auto solidMobCell = [&](const std::unordered_map<long long, int>& wm, long long key) {
        auto it = wm.find(key);
        if (it == wm.end()) return false;
        const mc::BlockProps* bp = mc::BlockById(it->second);
        return !(bp && bp->noCollision);   
    };
    while (row < 64 && (solidMobCell(g_world, CellKey(col, row)) || solidMobCell(g_worldBg, CellKey(col, row)))) ++row;
    Mob mb;
    mb.type = type;
    mb.fgLayer = fg;
    mb.x = std::clamp(g_worldOx + ((float)col + 0.5f) * bs, 8.0f, (float)sw - 8.0f);
    mb.y = g_worldGround - (float)row * bs;          
    mb.dir = Pr01() < 0.5f ? 1 : -1;
    mb.yaw = mb.headYaw = mb.dir > 0 ? -1.5707963f : 1.5707963f;   
    mb.wanderT = 2.0f + Pr01() * 4.0f;
    mb.ambientT = 4.0f + Pr01() * 2.0f;
    mb.health = MobMaxHealth(type);
    g_mobs.push_back(mb);
    Glog("[mob] spawn type=%d cell=(%d,%d) %s hp=%.0f\n", type, col, row, fg ? "fg" : "bg",
         (double)mb.health);
    if (kMobAmbient[type])                           
        Sound::PlayEvent(kMobAmbient[type], 1.0f, 0.8f + Pr01() * 0.4f);
}

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kHeadYawStep = 10.0f;     
constexpr float kHeadPitchStep = 40.0f;   
constexpr float kHeadOffsetLimit = 75.0f; 
constexpr float kFaceRight = -1.5707963f;
constexpr float kFaceLeft = 1.5707963f;
constexpr float kPitchClamp = 0.3490658f; 
constexpr float kJumpSpeed = -8.4f;
constexpr float kGravityAccel = 32.0f;

struct MobSense {
    float speedBps = 0.0f;
    float halfW = 0.0f;
    float height = 0.0f;
    float dx = 0.0f;
    float distB = 0.0f;
    float eyeDy = 0.0f;
};

MobSense SenseMob(const Mob& mb, float bs) {
    MobSense s;
    s.speedBps = kMobSpeed[mb.type] * 20.0f * kMobSpeedMod[mb.type] * bs;
    s.halfW = kMobW[mb.type] * 0.5f * bs;
    s.height = kMobH[mb.type] * bs;
    s.dx = g_p.x - mb.x;
    const float centerDy = (g_p.y - 0.9f * bs) - (mb.y - s.height * 0.5f * bs);
    s.distB = std::sqrt(s.dx * s.dx + centerDy * centerDy) / bs;
    s.eyeDy = (g_p.y - 1.62f * bs) - (mb.y - s.height * 0.8f);
    return s;
}

void AimHeadAtPlayer(Mob& mb, const MobSense& s, float bs) {
    if (std::abs(s.dx) >= 0.3f * bs)
        mb.headYawTgt = s.dx >= 0.0f ? kFaceRight : kFaceLeft;
    mb.headRxTgt = std::clamp(std::atan2(s.eyeDy, std::max(std::abs(s.dx), 0.01f)),
                              -kPitchClamp, kPitchClamp);
}

void RunPanicGoal(Mob& mb, const MobSense& s, float dt, float bs) {
    mb.panicT -= dt;
    mb.walking = false;
    SteerBodyToDir(mb, mb.panicDir, dt);
    mb.vx = mb.dir * kMobSpeed[mb.type] * 20.0f * kMobPanicMod[mb.type] * bs;
}

bool AcquireZombieTarget(Mob& mb, const MobSense& s) {
    if (!mb.hasTarget) {
        if (Pr01() < 0.1f && s.distB < kZombieFollow) mb.hasTarget = true;
    } else if (s.distB > kZombieFollow) {
        mb.hasTarget = false;
        mb.aggressive = false;
    }
    return mb.hasTarget;
}

void RunZombieAttack(Mob& mb, const MobSense& s, float dt, float bs) {
    mb.attackCd -= dt;
    mb.aggressive = mb.attackCd > 0.0f && mb.attackCd < 0.5f;
    if (mb.attackCd > 0.0f) return;
    mb.attackCd = 1.0f;
    mb.attackT = 0.3f;
    if (!g_cur || !g_cur->alive || g_cur->surv.dead) return;
    if (survival::Hurt(*g_cur, kZombieAttackDmg, 0.0f, survival::DamageCause::Zombie)) {
        const float kdir = (g_cur->p.x >= mb.x) ? 1.0f : -1.0f;
        g_cur->p.vx += kdir * 0.4f * 20.0f * bs;
    }
}

void RunZombieGoal(Mob& mb, const MobSense& s, float dt, float bs, bool& chasing) {
    if (!AcquireZombieTarget(mb, s)) {
        mb.aggressive = false;
        return;
    }
    chasing = true;
    mb.walking = false;
    SteerBodyToDir(mb, s.dx >= 0.0f ? 1 : -1, dt);
    mb.lookCd = 2;
    AimHeadAtPlayer(mb, s, bs);
    if (s.distB < kZombieReachB) {
        const float ydB = (mb.y - g_p.y) / bs;
        if (!mb.onGround || (ydB > 0.6f && std::abs(s.dx) < 1.0f * bs))
            mb.vx = mb.dir * s.speedBps;
        else
            mb.vx = 0.0f;
        RunZombieAttack(mb, s, dt, bs);
    } else {
        mb.vx = mb.dir * s.speedBps;
        mb.attackCd -= dt;
        mb.aggressive = false;
    }
}

void RunWanderGoal(Mob& mb, const MobSense& s, float dt, float bs, int sw) {
    if (!mb.walking) {
        mb.wanderT -= dt;
        if (mb.wanderT <= 0.0f) {
            mb.wanderT = 2.0f + Pr01() * 8.0f;
            mb.targetX = mb.x + (Pr01() * 2.0f - 1.0f) * 10.0f * bs;
            mb.targetX = std::clamp(mb.targetX, 6.0f, (float)sw - 6.0f);
            mb.walking = true;
            mb.walkT = 10.0f;
        }
        return;
    }
    const float dx = mb.targetX - mb.x;
    mb.walkT -= dt;
    if (std::abs(dx) < 0.5f * bs || mb.walkT <= 0.0f) {
        mb.walking = false;
        mb.vx = 0.0f;
        return;
    }
    SteerBodyToDir(mb, dx > 0.0f ? 1 : -1, dt);
    mb.vx = mb.dir * s.speedBps;
}

void RunMobIntent(Mob& mb, const MobSense& s, float dt, float bs, int sw, bool& chasing) {
    if (mb.panicT > 0.0f) RunPanicGoal(mb, s, dt, bs);
    else if (mb.type == MOB_ZOMBIE) RunZombieGoal(mb, s, dt, bs, chasing);
    else RunWanderGoal(mb, s, dt, bs, sw);
}

void RefreshGaze(Mob& mb, const MobSense& s, float dt, float bs, bool chasing) {
    if (mb.lookT > 0.0f) {
        mb.lookT -= dt;
        mb.lookCd = 2;
        if (mb.lookPlayer) {
            AimHeadAtPlayer(mb, s, bs);
        } else {
            mb.headYawTgt = mb.rndYaw;
            mb.headRxTgt = 0.0f;
        }
    } else if (!chasing && mb.panicT <= 0.0f) {
        const float roll = Pr01();
        if (roll < 0.02f && std::abs(s.dx) < kMobLookDist[mb.type] * bs) {
            mb.lookT = (40.0f + Pr01() * 40.0f) / 20.0f;
            mb.lookPlayer = true;
        } else if (roll < 0.04f) {
            mb.lookT = (20.0f + Pr01() * 20.0f) / 20.0f;
            mb.lookPlayer = false;
            mb.rndYaw = (Pr01() * 2.0f - 1.0f) * kPi;
            mb.headYawTgt = mb.rndYaw;
            mb.headRxTgt = 0.0f;
        }
    }
    if (mb.lookCd > 0) {
        mb.lookCd--;
        mb.headYaw = TurnToward(mb.headYaw, mb.headYawTgt, kHeadYawStep, dt);
        mb.headRx = TurnToward(mb.headRx, mb.headRxTgt, kHeadPitchStep, dt);
    } else {
        mb.headYaw = TurnToward(mb.headYaw, mb.yaw, kHeadYawStep, dt);
        mb.headRx = TurnToward(mb.headRx, 0.0f, kHeadPitchStep, dt);
    }
    if (mb.walking || chasing || mb.panicT > 0.0f)
        mb.headYaw = LimitHeadOffset(mb.headYaw, mb.yaw, kHeadOffsetLimit * kPi / 180.0f);
    if (!mb.walking && !chasing && mb.panicT <= 0.0f) {
        const float diff = WrapAngle(mb.headYaw - mb.yaw);
        const float step = 15.0f * (kPi / 180.0f) * std::max(dt * 20.0f, 1e-4f);
        mb.yaw += std::clamp(diff * 0.3f, -step, step);
    }
}

void TickMobTraits(Mob& mb, const MobSense& s, float dt, float bs, bool& exploded) {
    mb.ambientT -= dt;
    if (mb.ambientT <= 0.0f) {
        mb.ambientT = 4.0f + Pr01() * 2.0f;
        if (kMobAmbient[mb.type])
            Sound::PlayEvent(kMobAmbient[mb.type], 1.0f, 0.8f + Pr01() * 0.4f);
    }
    if (mb.hurtT > 0.0f) mb.hurtT -= dt;
    if (mb.attackT > 0.0f) mb.attackT -= dt;
    if (mb.type == MOB_CREEPER) {
        if (s.distB < 3.0f) mb.swellDir = 1;
        else if (s.distB > 7.0f) mb.swellDir = -1;
        if (mb.swellDir > 0 && mb.swell <= 0.0f)
            Sound::PlayEvent("entity.creeper.primed", 1.0f, 0.5f);
        mb.swell += mb.swellDir * dt * 20.0f;
        if (mb.swell < 0.0f) mb.swell = 0.0f;
        if (mb.swell >= kCreeperMaxSwell) {
            ExplodeMob(mb.x, mb.y - s.height * 0.5f * bs, bs);
            exploded = true;
        }
    }
    if (mb.type == MOB_CHICKEN) {
        const float ticks = dt * 20.0f;
        mb.flapSpeed = std::clamp(mb.flapSpeed + (mb.onGround ? -1.0f : 4.0f) * 0.3f * ticks, 0.0f, 1.0f);
        if (!mb.onGround && mb.flapping < 1.0f) mb.flapping = 1.0f;
        mb.flapping *= std::pow(0.9f, ticks);
        mb.flap += mb.flapping * 2.0f * ticks;
    }
}

void ResolveMobSupport(Mob& mb, const std::unordered_map<long long, int>& world,
                       float bs, float halfW) {
    float support = g_worldGround;
    for (const auto& kv : world) {
        const mc::BlockProps* bp = mc::BlockById(kv.second);
        if (bp && bp->noCollision) continue;
        const int col = (int)(kv.first >> 32);
        const int row = (int)(kv.first & 0xffffffff);
        const float bx0 = g_worldOx + col * bs;
        const float bx1 = bx0 + bs;
        const float byTop = g_worldGround - (row + 1) * bs;
        if (mb.x + halfW <= bx0 || mb.x - halfW >= bx1) continue;
        if (byTop <= mb.y + 1.0f && byTop > support) support = byTop;
    }
    mb.groundY = support;
    if (mb.y >= support && mb.vy >= 0.0f) {
        mb.y = support;
        mb.vy = 0.0f;
        mb.onGround = true;
    } else {
        mb.onGround = false;
    }
}

void ResolveMobHorizontal(Mob& mb, const std::unordered_map<long long, int>& world,
                          float dt, float bs, int sw, float halfW, float height) {
    float nx = mb.x + mb.vx * dt;
    bool blocked = false;
    float stepTop = 0.0f;
    for (const auto& kv : world) {
        const mc::BlockProps* bp = mc::BlockById(kv.second);
        if (bp && bp->noCollision) continue;
        const int col = (int)(kv.first >> 32);
        const int row = (int)(kv.first & 0xffffffff);
        const float bx0 = g_worldOx + col * bs;
        const float bx1 = bx0 + bs;
        const float byTop = g_worldGround - (row + 1) * bs;
        const float byBot = g_worldGround - row * bs;
        if (nx + halfW <= bx0 || nx - halfW >= bx1) continue;
        if (mb.y - height + 1.0f >= byBot || mb.y - 1.0f <= byTop) continue;
        blocked = true;
        if (mb.onGround && byTop >= mb.y - 1.05f * bs) stepTop = std::max(stepTop, byTop);
        if (mb.vx > 0.0f) nx = std::min(nx, bx0 - halfW);
        else if (mb.vx < 0.0f) nx = std::max(nx, bx1 + halfW);
    }
    if (blocked && mb.onGround) {
        mb.vy = kJumpSpeed * bs;
        if (stepTop <= 0.0f) {
            if (mb.walking) {
                mb.walking = false;
                mb.vx = 0.0f;
            }
            if (mb.panicT > 0.0f) mb.panicDir = -mb.panicDir;
        }
    }
    mb.x = std::clamp(nx, halfW, (float)sw - halfW);
}

void UpdateMobStride(Mob& mb, float dt, float bs) {
    const float deltaDist = std::abs(mb.vx) / (20.0f * bs);
    const float target = std::clamp(deltaDist * 4.0f, 0.0f, 1.0f);
    mb.limbAmount += (target - mb.limbAmount) * std::min(1.0f, 0.4f * dt * 20.0f);
    mb.limbSwing += mb.limbAmount * dt * 20.0f;
}

void SimulateMobBody(Mob& mb, const MobSense& s, float dt, float bs, int sw, bool chasing) {
    const auto& world = mb.fgLayer ? g_world : g_worldBg;
    if (!mb.onGround) mb.vy += kGravityAccel * bs * dt;
    if (mb.type == MOB_CHICKEN && mb.vy > 1.2f * bs) mb.vy = 1.2f * bs;
    mb.y += mb.vy * dt;
    ResolveMobSupport(mb, world, bs, s.halfW);
    ResolveMobHorizontal(mb, world, dt, bs, sw, s.halfW, s.height);
    if (!mb.walking && !chasing && mb.panicT <= 0.0f && !(mb.type == MOB_ZOMBIE && mb.hasTarget))
        mb.vx *= std::pow(0.6f, dt * 20.0f);
    UpdateMobStride(mb, dt, bs);
}

void SeparateMobs(float bs) {
    for (size_t i = 0; i < g_mobs.size(); ++i) {
        Mob& a = g_mobs[i];
        if (a.deathT > 0.0f || MobIsGrabbed(a)) continue;
        const float ah = kMobH[a.type] * bs;
        const float ahw = kMobW[a.type] * 0.5f * bs;
        for (size_t j = i + 1; j < g_mobs.size(); ++j) {
            Mob& b = g_mobs[j];
            if (b.deathT > 0.0f || MobIsGrabbed(b)) continue;
            if (a.fgLayer != b.fgLayer) continue;
            const float bh = kMobH[b.type] * bs;
            const float bhw = kMobW[b.type] * 0.5f * bs;
            if (!(a.x + ahw > b.x - bhw && b.x + bhw > a.x - ahw)) continue;
            if (!(a.y - ah < b.y && b.y - bh < a.y)) continue;
            float xa = (b.x - a.x) / bs;
            float dd = std::abs(xa);
            if (dd < 0.01f) {
                xa = 0.05f;
            } else {
                dd = std::sqrt(dd);
                xa /= dd;
                float pw = 1.0f / dd;
                if (pw > 1.0f) pw = 1.0f;
                xa *= pw * 0.05f;
            }
            const float push = xa * 2.0f * bs * 20.0f;
            a.vx -= push;
            b.vx += push;
        }
        const float phw = 0.3f * bs;
        const float ptop = g_p.y - 1.8f * bs;
        if (g_p.x + phw > a.x - ahw && a.x + ahw > g_p.x - phw &&
            ptop < a.y && a.y - ah < g_p.y) {
            float xa = (a.x - g_p.x) / bs;
            float dd = std::abs(xa);
            if (dd < 0.01f) {
                xa = 0.05f;
            } else {
                dd = std::sqrt(dd);
                xa /= dd;
                float pw = 1.0f / dd;
                if (pw > 1.0f) pw = 1.0f;
                xa *= pw * 0.05f;
            }
            a.vx += xa * bs * 20.0f;
        }
    }
}

void AdvanceMobClock(Mob& mb, float dt) {
    if (mb.invulnT > 0.0f) mb.invulnT = std::max(0.0f, mb.invulnT - dt);
    mb.age += dt * 20.0f;
}

}   



void UpdateMobs(float dt, float bs) {
    int sw = GetSystemMetrics(SM_CXSCREEN);
    for (size_t mi = 0; mi < g_mobs.size(); ) {
        Mob& mb = g_mobs[mi];
        if (mb.deathT > 0.0f) {
            mb.deathT -= dt;
            if (mb.deathT <= 0.0f) g_mobs.erase(g_mobs.begin() + mi);
            else ++mi;
            continue;
        }
        AdvanceMobClock(mb, dt);
        
        if (MobIsGrabbed(mb)) {
            mb.vx = 0.0f; mb.vy = 0.0f;
            mb.onGround = false;
            mb.walking = false;
            mb.attackT = 0.0f;
            mb.aggressive = false;
            mb.limbAmount = 1.0f;
            mb.limbSwing += dt * 12.0f;
            ++mi;
            continue;
        }
        const MobSense sense = SenseMob(mb, bs);
        bool chasing = false;
        bool exploded = false;

        RunMobIntent(mb, sense, dt, bs, sw, chasing);

        RefreshGaze(mb, sense, dt, bs, chasing);

        TickMobTraits(mb, sense, dt, bs, exploded);

        SimulateMobBody(mb, sense, dt, bs, sw, chasing);

        if (exploded) g_mobs.erase(g_mobs.begin() + mi);   
        else ++mi;
    }
    SeparateMobs(bs);
    ArrowMobHits(bs);
}

namespace {

struct HitResolution {
    float afterArmor = 0.0f;
    float applied = 0.0f;
    bool fresh = true;
    bool ignored = false;
};

float MitigateByArmor(const Mob& mb, float damage) {
    const float armor = kMobArmor[mb.type];
    if (armor <= 0.0f) return damage;
    const float absorbed = std::clamp(armor - damage / 2.0f, armor * 0.2f, 20.0f);
    return damage * (1.0f - absorbed / 25.0f);
}

HitResolution ResolveMobHit(Mob& mb, float damage) {
    HitResolution out;
    out.afterArmor = MitigateByArmor(mb, damage);
    if (out.afterArmor <= 0.0f) {
        out.ignored = true;
        return out;
    }
    out.applied = out.afterArmor;
    if (mb.invulnT > 0.5f) {
        if (out.afterArmor <= mb.lastDamage) {
            out.ignored = true;
            return out;
        }
        out.applied = out.afterArmor - mb.lastDamage;
        mb.lastDamage = out.afterArmor;
        out.fresh = false;
    } else {
        mb.invulnT = kInvulnDuration;
        mb.lastDamage = out.afterArmor;
    }
    if (out.applied <= 0.0f) out.ignored = true;
    return out;
}

void CommitMobHit(Mob& mb, const HitResolution& hit, float dirFromSource, float bs,
                  int actorPetId, bool byPlayer) {
    mb.health -= hit.applied;
    if (hit.fresh) ReactToHit(mb, dirFromSource, bs, actorPetId);
    else mb.hurtT = 0.5f;
    Glog("[mob] hurt type=%d dmg=%.2f applied=%.2f hp=%.2f invuln=%.2f actor=%d\n",
         mb.type, (double)hit.afterArmor, (double)hit.applied, (double)mb.health,
         (double)mb.invulnT, actorPetId);
    if (mb.health <= 0.0f) BeginMobDeath(mb, bs, byPlayer);
}

}   


void DamageMob(Mob& mb, float damage, float dirFromSource, float bs, int actorPetId, bool byPlayer) {
    if (mb.deathT > 0.0f || damage <= 0.0f) return;
    const HitResolution hit = ResolveMobHit(mb, damage);
    if (hit.ignored) return;
    CommitMobHit(mb, hit, dirFromSource, bs, actorPetId, byPlayer);
}


void HurtMob(Mob& mb, float dirFromSource, float bs, int actorPetId) {
    DamageMob(mb, 1.0f, dirFromSource, bs, actorPetId, actorPetId != 0);
}


static Mob* FindMobAtCursor(float screenX, float screenY, float bs) {
    Mob* best = nullptr;
    float bestD2 = 1e30f;
    for (Mob& mb : g_mobs) {
        if (mb.deathT > 0.0f) continue;
        const float hw = kMobW[mb.type] * 0.5f * bs;
        const float h = kMobH[mb.type] * bs;
        if (screenX < mb.x - hw || screenX > mb.x + hw || screenY > mb.y || screenY < mb.y - h) continue;
        const float dx = screenX - mb.x, dy = screenY - (mb.y - h * 0.5f);
        const float d2 = dx * dx + dy * dy;
        if (d2 < bestD2) { bestD2 = d2; best = &mb; }
    }
    return best;
}


bool MobAimTargetAtCursor(float screenX, float screenY, float bs,
                          float& outX, float& outY, float& outDz) {
    const Mob* best = FindMobAtCursor(screenX, screenY, bs);
    if (!best) return false;
    const float h = kMobH[best->type] * bs;
    outX = best->x;
    outY = best->y - h * 0.5f;   
    
    const bool petBg = g_p.z >= 1.0f;
    const bool mobBg = !best->fgLayer;
    outDz = (petBg == mobBg) ? 0.0f : (mobBg ? -1.0f : 0.5f);
    return true;
}


unsigned MobGrabHitAtCursor(float screenX, float screenY, float bs) {
    Mob* best = FindMobAtCursor(screenX, screenY, bs);
    if (!best) return 0;
    if (best->uid == 0) best->uid = s_mobNextUid++;
    return best->uid;
}

void MobGrabStart(unsigned uid, float cursorX, float cursorY) {
    for (Mob& mb : g_mobs) {
        if (mb.uid != uid || mb.deathT > 0.0f) continue;
        s_mobGrabUid = uid;
        s_mobGrabOffX = mb.x - cursorX;
        s_mobGrabOffY = mb.y - cursorY;
        mb.vx = 0.0f; mb.vy = 0.0f;
        mb.walking = false;
        mb.onGround = false;
        mb.attackT = 0.0f;
        mb.aggressive = false;
        return;
    }
}

void MobGrabMove(float cursorX, float cursorY) {
    if (!s_mobGrabUid) return;
    for (Mob& mb : g_mobs) {
        if (mb.uid != s_mobGrabUid) continue;
        if (mb.deathT > 0.0f) { s_mobGrabUid = 0; return; }
        const float hw = kMobW[mb.type] * 0.5f * BLOCK_PX * g_scale;
        const int scrW = GetSystemMetrics(SM_CXSCREEN);
        mb.x = std::clamp(cursorX + s_mobGrabOffX, hw, (float)scrW - hw);
        mb.y = cursorY + s_mobGrabOffY;
        mb.vx = 0.0f; mb.vy = 0.0f;
        mb.onGround = false;
        return;
    }
    s_mobGrabUid = 0;   
}

void MobGrabRelease(float throwVx, float throwVy) {
    if (!s_mobGrabUid) return;
    for (Mob& mb : g_mobs) {
        if (mb.uid != s_mobGrabUid) continue;
        if (mb.deathT <= 0.0f) {
            mb.vx = throwVx;
            mb.vy = throwVy;
            mb.onGround = false;
        }
        break;
    }
    s_mobGrabUid = 0;
}

bool MobGrabActive() {
    return s_mobGrabUid != 0;
}


bool MobMeleeAttackAt(float screenX, float screenY, float reachPx, float bs,
                      float damage, int actorPetId) {
    Mob* best = nullptr;
    float bestD2 = 1e30f;
    for (Mob& mb : g_mobs) {
        if (mb.deathT > 0.0f) continue;
        const float hw = kMobW[mb.type] * 0.5f * bs;
        const float h = kMobH[mb.type] * bs;
        if (screenX < mb.x - hw || screenX > mb.x + hw || screenY > mb.y || screenY < mb.y - h) continue;
        if (std::fabs(mb.x - g_p.x) > reachPx || std::fabs(mb.y - g_p.y) > reachPx * 1.5f) continue;
        const float dx = screenX - mb.x, dy = screenY - (mb.y - h * 0.5f);
        const float d2 = dx * dx + dy * dy;
        if (d2 < bestD2) { bestD2 = d2; best = &mb; }
    }
    if (!best) return false;
    DamageMob(*best, damage, (best->x >= g_p.x) ? 1.0f : -1.0f, bs, actorPetId, true);
    return true;
}

namespace {

constexpr float kArrowHitDamage = 2.0f;
constexpr float kTridentHitDamage = 8.0f;

bool ProjectileOverlapsMob(const Arrow& a, const Mob& mb, float bs) {
    const float hw = kMobW[mb.type] * 0.5f * bs;
    const float h = kMobH[mb.type] * bs;
    return a.x > mb.x - hw && a.x < mb.x + hw && a.y > mb.y - h && a.y < mb.y;
}

int ThrowerPetId(const Arrow& a) {
    if (a.ownerPet >= 0 && a.ownerPet < PET_MAX && g_pets[a.ownerPet].alive)
        return g_pets[a.ownerPet].id;
    return 0;
}

void ReboundTrident(Arrow& a) {
    a.dealtDamage = true;
    a.vx *= -0.01f;
    a.vy *= -0.1f;
    a.ang = atan2f(a.vy, a.vx);
    Sound::PlayEvent("item.trident.hit", 1.0f, 1.0f);
}

}   


void ArrowMobHits(float bs) {
    for (Arrow& a : g_arrows) {
        if (a.stuck != 0.0f) continue;
        if (a.trident && a.dealtDamage) continue;
        bool discard = false;
        for (Mob& mb : g_mobs) {
            if (mb.deathT > 0.0f || !ProjectileOverlapsMob(a, mb, bs)) continue;
            const int actorId = ThrowerPetId(a);
            const float dmg = a.trident ? kTridentHitDamage : kArrowHitDamage;
            DamageMob(mb, dmg, a.vx >= 0.0f ? 1.0f : -1.0f, bs, actorId, actorId != 0);
            if (a.trident) ReboundTrident(a);
            else discard = true;
            break;
        }
        if (discard) a.stuck = -1.0f;
    }
}






void PushMobEntity(const Mob& mb, Renderer& r, float S, float stripTop, float zBase) {
    if (!g_rigBuilt) BuildRigModels();   
    if (mb.type < 0 || mb.type >= N_MOB_DEF) return;
    const RigModel& mdl = g_rigModels[mb.type];
    if (mdl.parts.empty()) return;
    Mat4 base = MatMul(MatTranslation(mb.x, mb.y - stripTop - 24.0f * S, 0.0f), MatScale(S, S, S));
    base = MatMul(base, MatRotationY(mb.yaw));   
    base = MatMul(base, MatScale(-1.0f, 1.0f, 1.0f));
    const float zScale = 1.0f / (64.0f * S);
    const float limbPos = mb.limbSwing * 0.6662f;
    
    float vr = 1.0f, vg = 1.0f, vb = 1.0f;
    if (mb.hurtT > 0) {
        float f1 = mb.hurtT / 0.5f * 10.0f;
        vg = vb = 1.0f / (f1 * 0.1f + 1.0f);
    }
    
    if (mb.type == MOB_CREEPER) {
        float g0 = mb.swell / (kCreeperMaxSwell - 2.0f);          
        float wobble = 1.0f + std::sin(g0 * 100.0f) * g0 * 0.01f;
        float g4 = std::clamp(g0, 0.0f, 1.0f); g4 *= g4; g4 *= g4;
        float s  = (1.0f + g4 * 0.4f) * wobble;
        float hs = (1.0f + g4 * 0.1f) / wobble;
        base = MatMul(base, MatScale(s, hs, s));
        
        if ((int)(g0 * 10.0f) % 2 != 0) {
            float w = std::clamp(g0, 0.5f, 1.0f);
            vr += w; vg += w; vb += w;
        }
    }
    
    float lrgb[3];
    CellLightRGB(mb.x, mb.y, 0, lrgb);
    vr *= lrgb[0]; vg *= lrgb[1]; vb *= lrgb[2];
    for (const RigPart& part : mdl.parts) {
        float rx = part.baseRx, ry = 0, rz = 0;
        if (part.head) {                       
            rx = mb.headRx;
            ry = WrapAngle(mb.headYaw - mb.yaw);
        }
        switch (part.motion) {
        case MotionKind::LegSwing:     
            rx += std::cos(limbPos + part.phase) * 1.4f * mb.limbAmount; break;
        case MotionKind::RightArm:  
        case MotionKind::LeftArm: {
            float at = mb.attackT > 0 ? 1.0f - mb.attackT / 0.3f : 0.0f;   
            float yMod = std::sin(at * 3.14159265f);                       
            float xMod = std::sin((1.0f - (1.0f - at) * (1.0f - at)) * 3.14159265f);
            float armDrop = -3.14159265f / (mb.aggressive ? 1.5f : 2.25f);
            rx = armDrop + yMod * 1.2f - xMod * 0.4f;
            rx += (part.motion == MotionKind::RightArm ? 1.0f : -1.0f) * std::sin(mb.age * 0.067f) * 0.05f;
            ry = (part.motion == MotionKind::RightArm ? -1.0f : 1.0f) * (0.1f - yMod * 0.6f);
            rz = (part.motion == MotionKind::RightArm ? 1.0f : -1.0f) * (std::cos(mb.age * 0.09f) * 0.05f + 0.05f);
            break;
        }
        case MotionKind::RightWing:  
            rx += (std::sin(mb.flap) + 1.0f) * mb.flapSpeed; break;
        case MotionKind::LeftWing:
            rx -= (std::sin(mb.flap) + 1.0f) * mb.flapSpeed; break;
        }
        Mat4 m = MatMul(base, MatTranslation(part.px, part.py, part.pz));
        m = MatMul(m, MatRotationZ(rz));
        m = MatMul(m, MatRotationY(ry));
        m = MatMul(m, MatRotationX(rx));
        r.PushMobBox(part.mesh, m, zScale, mdl.tex, vr, vg, vb, zBase);
    }
}




void PushMobEntityWorld(const Mob& mb, Renderer& r, float bs, float zDepth) {
    if (!g_rigBuilt) BuildRigModels();   
    if (mb.type < 0 || mb.type >= N_MOB_DEF) return;
    const RigModel& mdl = g_rigModels[mb.type];
    if (mdl.parts.empty() || bs <= 1.0f) return;
    
    
    
    const float k = (0.9f / 0.9375f) / 16.0f;
    const float wx = mb.x / bs;
    const float wy = (g_worldGround - mb.y) / bs;
    Mat4 base = MatTranslation(wx, wy, zDepth);
    base = MatMul(base, MatScale(k, -k, -k));
    base = MatMul(base, MatRotationY(mb.yaw));
    base = MatMul(base, MatScale(-1.0f, 1.0f, 1.0f));
    if (mb.deathT > 0.0f) {
        float f = std::sqrt(std::clamp((1.0f - mb.deathT / kDeathDuration) * 1.6f, 0.0f, 1.0f));
        base = MatMul(base, MatRotationZ(-f * 1.5707964f));
    }
    const float limbPos = mb.limbSwing * 0.6662f;
    float vr = 1.0f, vg = 1.0f, vb = 1.0f;
    if (mb.hurtT > 0.0f) {
        float f1 = mb.hurtT / 0.5f * 10.0f;
        vg = vb = 1.0f / (f1 * 0.1f + 1.0f);
    }
    if (mb.type == MOB_CREEPER) {
        float g0 = mb.swell / (kCreeperMaxSwell - 2.0f);
        float wobble = 1.0f + std::sin(g0 * 100.0f) * g0 * 0.01f;
        float g4 = std::clamp(g0, 0.0f, 1.0f); g4 *= g4; g4 *= g4;
        float s  = (1.0f + g4 * 0.4f) * wobble;
        float hs = (1.0f + g4 * 0.1f) / wobble;
        base = MatMul(base, MatScale(s, hs, s));   
        if ((int)(g0 * 10.0f) % 2 != 0) {
            float w = std::clamp(g0, 0.5f, 1.0f);
            vr += w; vg += w; vb += w;
        }
    }
    base = MatMul(base, MatTranslation(0.0f, -24.0f, 0.0f));
    float lrgb[3];
    CellLightRGB(mb.x, mb.y, 0, lrgb);
    vr *= lrgb[0]; vg *= lrgb[1]; vb *= lrgb[2];
    for (const RigPart& part : mdl.parts) {
        float rx = part.baseRx, ry = 0, rz = 0;
        if (part.head) {
            rx = mb.headRx;
            ry = WrapAngle(mb.headYaw - mb.yaw);
        }
        switch (part.motion) {
        case MotionKind::LegSwing:
            rx += std::cos(limbPos + part.phase) * 1.4f * mb.limbAmount; break;
        case MotionKind::RightArm:
        case MotionKind::LeftArm: {
            float at = mb.attackT > 0 ? 1.0f - mb.attackT / 0.3f : 0.0f;
            float yMod = std::sin(at * 3.14159265f);
            float xMod = std::sin((1.0f - (1.0f - at) * (1.0f - at)) * 3.14159265f);
            float armDrop = -3.14159265f / (mb.aggressive ? 1.5f : 2.25f);
            rx = armDrop + yMod * 1.2f - xMod * 0.4f;
            rx += (part.motion == MotionKind::RightArm ? 1.0f : -1.0f) * std::sin(mb.age * 0.067f) * 0.05f;
            ry = (part.motion == MotionKind::RightArm ? -1.0f : 1.0f) * (0.1f - yMod * 0.6f);
            rz = (part.motion == MotionKind::RightArm ? 1.0f : -1.0f) * (std::cos(mb.age * 0.09f) * 0.05f + 0.05f);
            break;
        }
        case MotionKind::RightWing:
            rx += (std::sin(mb.flap) + 1.0f) * mb.flapSpeed; break;
        case MotionKind::LeftWing:
            rx -= (std::sin(mb.flap) + 1.0f) * mb.flapSpeed; break;
        }
        Mat4 m = MatMul(base, MatTranslation(part.px, part.py, part.pz));
        m = MatMul(m, MatRotationZ(rz));
        m = MatMul(m, MatRotationY(ry));
        m = MatMul(m, MatRotationX(rx));
        r.PushWMobBox(part.mesh, m, mdl.tex, vr, vg, vb);
    }
}

namespace {

constexpr float kBlastReachScale = 1.05f;
constexpr float kBlastShove = 1.5f;
constexpr float kBlastLift = 0.4f;
constexpr float kBlastDamageScale = 7.0f;

void SweepBlastCells(std::unordered_map<long long, int>& cells, int layer,
                     float cx, float cy, float radiusSq, float bs) {
    for (auto it = cells.begin(); it != cells.end(); ) {
        const int col = (int)(it->first >> 32);
        const int row = (int)(it->first & 0xffffffff);
        const float bx = g_worldOx + (col + 0.5f) * bs;
        const float by = g_worldGround - (row + 0.5f) * bs;
        const float dx = bx - cx;
        const float dy = by - cy;
        if (dx * dx + dy * dy > radiusSq) {
            ++it;
            continue;
        }
        const int blockId = it->second;
        SpawnBreakBurst(g_worldOx + col * bs, g_worldGround - row * bs, bs, blockId, layer);
        SpawnBlockDrop(col, row, blockId, layer == 0, 1.0f / kCreeperRadius);
        it = cells.erase(it);
    }
}

void ShovePlayerFromBlast(float cx, float cy, float reachPx, float bs) {
    const float pdx = g_p.x - cx;
    const float pdy = (g_p.y - 0.9f * bs) - cy;
    const float d = std::sqrt(pdx * pdx + pdy * pdy);
    if (d >= reachPx) return;
    const float falloff = 1.0f - d / reachPx;
    if (d > 1.0f) g_p.x += pdx / d * falloff * kBlastShove * bs;
    g_p.vy -= falloff * kBlastLift * 20.0f * bs;
    const float impact = std::floor(falloff * (falloff * kBlastDamageScale * kCreeperRadius + 1.0f));
    if (impact > 0.0f && g_cur && g_cur->alive && !g_cur->surv.dead)
        survival::Hurt(*g_cur, impact, 0.0f, survival::DamageCause::Creeper);
}

}   


void ExplodeMob(float cx, float cy, float bs) {
    PetEventPush(PET_EV_EXPLODE, 0, 0, cx, cy, 0);
    const float reach = kCreeperRadius * kBlastReachScale;
    const float reachSq = reach * reach * bs * bs;
    SweepBlastCells(g_world, 1, cx, cy, reachSq, bs);
    SweepBlastCells(g_worldBg, 0, cx, cy, reachSq, bs);
    ShovePlayerFromBlast(cx, cy, 2.0f * reach * bs, bs);
    Sound::PlayEvent("entity.generic.explode", 4.0f, (1.0f + (Pr01() - Pr01()) * 0.2f) * 0.7f);
}




