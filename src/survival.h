


















#pragma once

struct Pet;

namespace survival {

constexpr float kMaxHealth = 20.0f;          
constexpr int   kMaxFood = 20;               
constexpr float kStartSaturation = 5.0f;     
constexpr float kMaxSaturation = 20.0f;      
constexpr float kExhaustionDrop = 4.0f;      
constexpr float kMaxExhaustion = 40.0f;      
constexpr float kSafeFallDistance = 3.0f;    
constexpr float kFallDamageMultiplier = 1.0f; 
constexpr int   kDeathTicks = 20;            
constexpr int   kInvulnerableTicks = 20;     

struct State {
    
    float health = kMaxHealth;               
    int   food = kMaxFood;                   
    float saturation = kStartSaturation;     
    float exhaustion = 0.0f;                 
    int   meterClock = 0;                    
    
    bool  eating = false;
    int   eatRemaining = 0;                  
    int   eatSlot = -1;                      
    int   eatItem = -1;                      
    
    int   invulnTicks = 0;                   
    float lastHurt = 0.0f;                   
    float hurtFlash = 0.0f;                  
    
    bool  dead = false;
    int   deathTicks = 0;                    
    float deathAnimT = 0.0f;                 
    
    int       hudLastHealth = 20;            
    int       hudDisplayHealth = 20;         
    long long hudLastHealthTime = 0;         
    long long hudBlinkUntil = 0;             
};

void Reset(State& s);                        
bool IsFoodItem(int itemId);                 
bool CanEat(const Pet& pt);                  
void AddExhaustion(Pet& pt, float amount);   
void OnJump(Pet& pt);                        
bool StartEating(Pet& pt);                   
void StopEating(Pet& pt);                    
bool Hurt(Pet& pt, float amount, float foodExhaustion = 0.0f); 
void Heal(Pet& pt, float amount);            
void OnLanded(Pet& pt, float fallDist, int blockId); 
void Tick20(Pet& pt);                        
void FrameUpdate(Pet& pt, float dt);         

void Respawn(Pet& pt);

void SetHealth(Pet& pt, float v);
void SetFood(Pet& pt, int v);
void SetSaturation(Pet& pt, float v);

} 
