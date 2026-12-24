



#pragma once
#include <unordered_map>

struct CellLight {
    uint8_t sky = 15, block = 0;     
    bool    solid = false;           
    uint8_t nSky = 15, nBlock = 0;   
                                     
    float   vCol[4][3];              
    float   vc[6][4][3];             
    float   fCol[3];                 
};

extern std::unordered_map<long long, CellLight> g_lightFg, g_lightBg;
extern bool g_lightDirty;

void MarkLightDirty();
int  LightEmit(int id);              
void LightColor(float skyL, float blockL, float out[3]);   
void ComputeLightField();            
void CellLightRGB(float x, float y, int layer, float out[3]);   
