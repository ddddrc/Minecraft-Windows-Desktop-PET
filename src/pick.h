



#pragma once

struct PickHit {
    bool  hit = false;      
    bool  isBg = false;     
    bool  ground = false;   
    int   col = 0, row = 0, kind = 0;   
    int   fdx = 0, fdy = 0;             
    int   fdz = 0;                      
    float hx = 0, hy = 0;               
    float hz = 0;                       
    
    bool  fHit = false;   int fCol = 0, fRow = 0, fKind = 0, fFdx = 0, fFdy = 0, fFdz = 0, fIdx = 0x7fffffff;
    float fHx = 0, fHy = 0, fHz = 0;
    bool  bHit = false;   int bCol = 0, bRow = 0, bKind = 0, bFdx = 0, bFdy = 0, bFdz = 0, bIdx = 0x7fffffff;
    float bHx = 0, bHy = 0, bHz = 0;
    bool  wall = false;   
    bool  gHit = false;   int gCol = 0;   
};


PickHit ClipView(float eyeX, float eyeY, float vx, float vy, float vz, float reach, float bs,
                 float eyeZ);


float CursorTargetDepth(int sx, int sy);
