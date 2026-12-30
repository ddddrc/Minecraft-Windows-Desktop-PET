


#pragma once
#include <vector>
#include <random>

struct MCPart {
    float x, y;        
    float vx, vy;      
    float age, life;   
    float size;        
    float half;        
    float uo, vo;      
    int   tex;         
    int   win;         
    bool  stopped;     
    bool  crit = false; 
    float depth = 0;    
    float r = 0, g = 0, b = 0;   
    int   item = 0;     
};

extern std::vector<MCPart> g_parts;

float Pr01();                                    
void  PartVel(MCPart& p, float xa, float ya, float za, float bs);   
float PartLife();                                
float PartSize(float extra, float bs);
void  PartCap();                                 
void  SpawnBreakBurst(float bx0, float byB, float bs, int kind, int win);   
void  SpawnHitChip(float bx0, float byB, float bs, int kind, int win);      


void  SpawnEatCrumbs(const Pet& pt, int itemId, int count);
void  UpdateParts(float dt);                     
