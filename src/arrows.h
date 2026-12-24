
#pragma once
#include <vector>
#include "particles.h"

struct Arrow {
    float x, y;        
    float vx, vy;      
    float ang;         
    float stuck = 0;   
    bool  bg = false;  
    bool  crit = false;    
    bool  trident = false; 
    bool  dealtDamage = false;  
    int   ownerPet = -1;        
    float inGroundT = 0;        
    float lifeT = 0;            
    bool  stuckOnBlock = false; 
    int   stuckCol = 0, stuckRow = 0;
    
    
    float depth = 0.5f;
    float dvel = 0.0f;
    float dEnd = 2.5f;
    float axisS = 1.0f;    
    float shakeT = 0;      
    std::vector<float> trail;   
};

extern std::vector<Arrow> g_arrows;
extern float g_bowCharge;   
extern float g_trCharge;    

void ShootArrow(float chargeF);      
void ShootTrident();
void SpawnCritParts(const Arrow& a, float bs, float dt);   
void UpdateArrows(float dt);
