

#pragma once
#include <vector>
#include "renderer.h"
#include "particles.h"

enum { MOB_PIG = 0, MOB_COW, MOB_CHICKEN, MOB_CREEPER, MOB_ZOMBIE, N_MOB_DEF };

struct Mob {
    int   type = 0;
    float x = 0, y = 0;         
    float vx = 0, vy = 0;
    int   dir = 1;              
    bool  onGround = false;
    float limbSwing = 0, limbAmount = 0;   
    bool  walking = false;      
    float wanderT = 2;          
    float targetX = 0;          
    float walkT = 0;            
    float lookT = 0;            
    bool  lookPlayer = false;   
    float ambientT = 4;         
    float age = 0;              
    float groundY = 0;          
    float hurtT = 0;            
    float panicT = 0;           
    int   panicDir = 1;         
    bool  hasTarget = false;    
    float attackCd = 0;         
    float attackT = 0;          
    bool  aggressive = false;   
    float swell = 0;            
    int   swellDir = -1;        
    float flap = 0, flapSpeed = 0, flapping = 1.0f;   
    float headRx = 0;           
    
    
    float yaw = -1.5707963f;    
    float headYaw = -1.5707963f;
    float headYawTgt = 0;       
    float headRxTgt = 0;        
    int   lookCd = 0;           
    float rndYaw = 0;           
    
    
    bool  fgLayer = true;       
    
    float health = 10.0f;       
    float invulnT = 0.0f;       
    float lastDamage = 0.0f;    
    float deathT = 0.0f;        
    unsigned int uid = 0;       
};

extern std::vector<Mob> g_mobs;

void BuildRigModels();
float MobMaxHealth(int type);
void SpawnMobAt(int type, int col, int row, bool fg);
void UpdateMobs(float dt, float bs);

void DamageMob(Mob& mb, float damage, float dirFromSource, float bs,
               int actorPetId = 0, bool byPlayer = false);
void HurtMob(Mob& mb, float dirFromSource, float bs, int actorPetId = 0);

bool MobMeleeAttackAt(float screenX, float screenY, float reachPx, float bs,
                      float damage, int actorPetId);


bool MobAimTargetAtCursor(float screenX, float screenY, float bs,
                          float& outX, float& outY, float& outDz);


unsigned MobGrabHitAtCursor(float screenX, float screenY, float bs);
void MobGrabStart(unsigned uid, float cursorX, float cursorY);
void MobGrabMove(float cursorX, float cursorY);
void MobGrabRelease(float throwVx, float throwVy);
bool MobGrabActive();
void ArrowMobHits(float bs);
void PushMobEntity(const Mob& mb, Renderer& r, float S, float stripTop, float zBase = 0.5f);

void PushMobEntityWorld(const Mob& mb, Renderer& r, float bs, float zDepth);
void ExplodeMob(float cx, float cy, float bs);
