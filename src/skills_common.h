
#pragma once
#include <cmath>
#include "globals.h"
#include "caps.h"
#include "log.h"

inline float PetBS()          { return BLOCK_PX * g_scale; }                        
inline int   PetDeep()        { return g_p.z >= 1.0f ? 1 : 0; }                     
inline int   PetFootRow()     { return (int)std::floor((g_worldGround - g_p.y - 0.01f) / PetBS()); } 
inline float BlockX0(int col) { return g_worldOx + col * PetBS(); }                 
inline float BlockTopY(int row) { return g_worldGround - (row + 1) * PetBS(); }     




inline bool AiInReach(int col, int row, int deep) {
    return g_cur && mining::InBlockInteractionRange(*g_cur, col, row, deep);
}




inline int AlignAdj(float d, bool* slow) {
    float a = std::fabs(d);
    if (a <= 12.0f) { *slow = false; return 0; }
    *slow = a <= 24.0f;
    return d > 0 ? 1 : -1;
}



bool FbForceForeground(HWND h);





namespace pillarreg {
int  Col();
int  N();
int  Band();                
bool Valid();
void Set(int col, int n, int band);   
void Touch();               
void Invalidate();          
void ArmRecycle();          
}





struct PillarDown {
    int col = 0, row = 0, deep = 0;    
    int stop_ = 0;                     
    int phase = 0;                     
    float t = 0;
    bool  active = false;
    void begin(int c, int builtRows, int d, int stopRow = 0) {
        col = c; row = builtRows - 1; deep = d; stop_ = stopRow; phase = 0; t = 0;
        active = builtRows > stopRow && g_caps.pillarPop != nullptr;   
    }
    
    bool step(float dt) {
        if (!active) return true;
        t += dt;
        if (phase == 0) {              
            g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
            int r = g_caps.pillarPop(col, row, deep);
            if (r == 1) { phase = 1; t = 0; return false; }     
            if (r == -1) { active = false; return true; }       
            
            const float popLimit = (g_cur && g_cur->gameMode == GameMode::Survival) ? 240.0f : 1.5f;
            if (t > popLimit) { active = false; return true; }  
            return false;
        }
        
        g_p.AimAt(g_p.x, g_p.y + 8.0f, 0.0f);
        if (g_p.onGround) {
            --row;
            if (row < stop_) { active = false; return true; }   
            phase = 0; t = 0;
            return false;
        }
        if (t > 2.5f) { active = false; return true; }          
        return false;
    }
};







struct SmartWalk {
    enum St { Go, Escape, Detour, Back, Demolish, Slide };
    St st = Go;
    int dir_ = 0;                
    int band_ = 0;               
    int opBand_ = -1;            
    int col_ = 0, rowFoot_ = 0;  
    int detourCol_ = -1000000;   
    float z0_ = 0.5f;            
    float t_ = 0, stuckT_ = 0, stuckX_ = 0;
    int tries_ = 0;
    float swingT_ = -10.0f;      
    int demolishFail_ = 0;       
    bool busy_ = false;
    int logged_ = -1;            

    bool busy() const { return busy_; }   
    void reset() { st = Go; busy_ = false; t_ = stuckT_ = 0; tries_ = 0; swingT_ = -10.0f; }

    bool blockedAt(int col, int row, int band) const {
        return g_caps.blockAt && g_caps.blockAt(col, row, band) >= 0;
    }
    bool bandBlocked(int col, int fr, int band) const {
        return blockedAt(col, fr + 1, band) || blockedAt(col, fr + 2, band);   
    }
    
    
    void tick(float dt, int dir, int opBand = -1) {
        t_ += dt;
        dir_ = dir;
        opBand_ = opBand;
        if (st != logged_) { Glog("[nav] st=%d x=%.0f z=%.2f\n", (int)st, (double)g_p.x, (double)g_p.z); logged_ = st; }
        switch (st) {
        case Escape:      
            g_p.AimAt(g_p.x, g_p.y + 8.0f, 2.0f);          
            if ((g_p.layer == 0 && g_p.onGround) || t_ > 3.0f) { st = Go; busy_ = false; }
            return;
        case Go: {
            busy_ = false;
            if (g_p.layer == 1) {                          
                st = Escape; t_ = 0; busy_ = true; return;
            }
            if (dir_ == 0) return;
            int ahead = (g_caps.petCol ? g_caps.petCol() : 0) + dir_;
            int fr = PetFootRow();
            int band = PetDeep();
            if (!bandBlocked(ahead, fr, band)) {
                
                if (std::fabs(g_p.x - stuckX_) < 1.0f) {
                    if ((stuckT_ += dt) > 1.2f) { st = Slide; t_ = 0; busy_ = true; }
                } else { stuckX_ = g_p.x; stuckT_ = 0; }
                return;
            }
            stuckX_ = g_p.x; stuckT_ = 0;
            int other = 1 - band;
            
            
            rowFoot_ = blockedAt(ahead, fr + 1, band) ? fr + 1
                     : (blockedAt(ahead, fr + 2, band) ? fr + 2 : fr + 1);
            
            
            if (demolishFail_ < 2) {
                col_ = ahead; st = Demolish; tries_ = 0; t_ = 0; swingT_ = -10.0f;   
                Glog("[nav] demolish col=%d row=%d band=%d\n", ahead, rowFoot_, band);
            } else if (ahead != detourCol_ && !bandBlocked(ahead, fr, other)) {   
                detourCol_ = ahead;
                band_ = other; col_ = ahead; z0_ = g_p.z; st = Detour;
                Glog("[nav] detour col=%d band %d->%d\n", ahead, band, other);
            } else {                                       
                col_ = ahead; st = Demolish; tries_ = 0; t_ = 0; swingT_ = -10.0f;
            }
            busy_ = true;
            return; }
        case Detour: {    
            if (dir_ == 0) { st = Go; busy_ = false; return; }
            int ahead = (g_caps.petCol ? g_caps.petCol() : 0) + dir_;
            if (bandBlocked(ahead, PetFootRow(), band_)) {
                st = Go; busy_ = false; return;            
            }
            if (bandBlocked(ahead, PetFootRow(), 1 - band_))
                col_ = ahead;                              
            float farX = BlockX0(col_ + 1) + dir_ * 2.0f * PetBS();
            bool inBand = band_ == 1 ? g_p.z >= 1.2f : g_p.z <= 0.8f;   
            bool passed = dir_ > 0 ? g_p.x >= farX : g_p.x <= farX;     
            if (passed && inBand) {
                demolishFail_ = 0;                                
                if (band_ == opBand_) { st = Go; busy_ = false; }   
                else { st = Back; t_ = 0; }                          
            }
            return; }
        case Back:        
            if (std::fabs(g_p.z - z0_) < 0.25f || t_ > 2.0f) { st = Go; busy_ = false; }
            return;
        case Demolish: {  
            g_p.AimAt(BlockX0(col_) + PetBS() * 0.5f, BlockTopY(rowFoot_) + PetBS() * 0.5f, 0.0f);
            bool hit = g_p.AimReady() || t_ > 0.8f;
            
            
            if (hit && t_ - swingT_ >= 0.25f && AiInReach(col_, rowFoot_, PetDeep()) &&
                g_caps.breakAt && g_caps.breakAt(col_, rowFoot_, PetDeep() == 1)) {
                swingT_ = t_;
                Glog("[nav] demolished col=%d row=%d\n", col_, rowFoot_);
                demolishFail_ = 0;
                if (blockedAt(col_, rowFoot_ + 1, PetDeep())) { rowFoot_++; return; }  
                st = Go; busy_ = false; stuckX_ = g_p.x; stuckT_ = 0;
                return;
            }
            
            
            if (t_ > 4.0f) {
                ++demolishFail_;
                st = Go; busy_ = false;
            }
            return; }
        case Slide:       
            if (std::fabs(g_p.x - stuckX_) > 4.0f || t_ > 1.5f) {
                st = Go; busy_ = false; stuckX_ = g_p.x; stuckT_ = 0;
            }
            return;
        }
    }
    void input(ManualInput& in) const {
        switch (st) {
        case Escape:
            in.jump = true; in.moveOut = true; break;      
        case Go:                                           
            if (dir_ > 0) in.right = true; else if (dir_ < 0) in.left = true;
            break;
        case Detour:                                       
            if (band_ == 1) in.moveIn = true; else in.moveOut = true;
            if (dir_ > 0) in.right = true; else if (dir_ < 0) in.left = true;
            break;
        case Back:                                         
            if (z0_ >= 1.0f) in.moveIn = true; else in.moveOut = true;
            if (dir_ > 0) in.right = true; else if (dir_ < 0) in.left = true;
            break;
        case Demolish: break;                              
        case Slide:                                        
            in.moveOut = true;
            if (dir_ > 0) in.right = true; else if (dir_ < 0) in.left = true;
            break;
        }
    }
};
