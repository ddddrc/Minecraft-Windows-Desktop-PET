



#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include "skill.h"
#include "skills_common.h"
#include "dropitems.h"
#include "log.h"

namespace {


class WaveGoal : public Goal {
public:
    explicit WaveGoal(float dur) : dur_(dur) {}
    const char* name() const override { return "wave"; }
    void start() override { t_ = 0; g_p.Swing(); }
    bool tick(float dt) override {
        t_ += dt;
        if (t_ >= nextSwing_) { g_p.Swing(); nextSwing_ += 0.45f; }
        return t_ < dur_;
    }
private:
    float dur_, t_ = 0, nextSwing_ = 0.45f;
};


class SayGoal : public Goal {
public:
    SayGoal(std::wstring text, float dur, int depth = 0)
        : text_(std::move(text)), dur_(dur), depth_(depth) {}
    const char* name() const override { return "say"; }
    void start() override { BrainSay(text_, dur_, depth_); }
    bool tick(float dt) override { g_sayT -= dt; return g_sayT > 0.0f; }
    void stop() override { g_sayT = 0; }
private:
    std::wstring text_;
    float dur_;
    int depth_ = 0;
};



class LookGoal : public Goal {
public:
    LookGoal(std::wstring dir, float dur = 2.5f) : dir_(std::move(dir)), dur_(dur) {}
    const char* name() const override { return "look"; }
    void start() override {
        t_ = 0;
        int n = WideCharToMultiByte(CP_UTF8, 0, dir_.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string u((size_t)std::max(n, 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, dir_.c_str(), -1, u.data(), n, nullptr, nullptr);
        Glog("[look] %s\n", u.c_str());
        Aim();
    }
    bool tick(float dt) override {
        t_ += dt;
        Aim();
        return t_ < dur_;
    }
private:
    void Aim() {
        float bs = BLOCK_PX * g_scale;
        float px = g_p.x, z = g_p.z;
        
        
        float eyeY = g_p.y - 1.62f * bs;
        if (_wcsicmp(dir_.c_str(), L"CURSOR") == 0 || _wcsicmp(dir_.c_str(), L"MOUSE") == 0) {
            POINT c;
            if (GetCursorPos(&c)) { g_p.AimAt((float)c.x, (float)c.y, z); return; }   
        }
        if (_wcsicmp(dir_.c_str(), L"FRONT") == 0 || _wcsicmp(dir_.c_str(), L"OUT") == 0)
            { g_p.AimAt(px, eyeY, z + 1.0f); return; }        
        if (_wcsicmp(dir_.c_str(), L"BACK") == 0 || _wcsicmp(dir_.c_str(), L"IN") == 0)
            { g_p.AimAt(px, eyeY, z - 1.0f); return; }        
        if (_wcsicmp(dir_.c_str(), L"LEFT") == 0)  { g_p.AimAt(px - 3.0f * bs, eyeY, z); return; }
        if (_wcsicmp(dir_.c_str(), L"RIGHT") == 0) { g_p.AimAt(px + 3.0f * bs, eyeY, z); return; }
        if (_wcsicmp(dir_.c_str(), L"UP") == 0)    { g_p.AimAt(px, eyeY - 2.0f * bs, z); return; }
        if (_wcsicmp(dir_.c_str(), L"DOWN") == 0)  { g_p.AimAt(px, eyeY + 2.0f * bs, z); return; }
        if (_wcsicmp(dir_.c_str(), L"BEHIND") == 0) { g_p.AimAt(px - 6.0f * bs, eyeY, z - 1.0f); return; } 
        g_p.AimAt(px, eyeY, z + 1.0f);                     
    }
    std::wstring dir_;
    float dur_, t_ = 0;
};


class DanceGoal : public Goal {
public:
    const char* name() const override { return "dance"; }
    void start() override { t_ = 0; nextSwing_ = 0.0f; }
    bool tick(float dt) override {
        t_ += dt;
        if (t_ >= nextSwing_) { g_p.Swing(); nextSwing_ += 0.45f; }
        return t_ < 3.6f;
    }
    void input(ManualInput& in) const override { in.jump = true; }   
private:
    float t_ = 0, nextSwing_ = 0;
};






class SleepGoal : public Goal {
public:
    const char* name() const override { return "sleep"; }
    SleepGoal() = default;
    
    SleepGoal(int hc, int hr, int deep) : hc_(hc), hr_(hr), deep_(deep), direct_(true) {}
    void start() override {
        st_ = St::ZAlign; t_ = 0; tries_ = 0; zzzT_ = 0; fail_ = false;
        g_p.sleeping = false;                              
        if (direct_) {
            SetupBed();
            Glog("[sleep] direct head=(%d,%d) deep=%d top=%.1f\n",
                 hc_, hr_, deep_, (double)bedTop_);
            Lie();
            return;
        }
        if (!g_caps.bedFind(&hc_, &hr_, &deep_)) {
            
            
            Glog("[sleep] no bed, try place from hotbar\n");
            int fc = g_caps.petCol() + g_p.facing;
            int row = PetFootRow() + 1, deep = PetDeep();
            int r = g_caps.placeBed ? g_caps.placeBed(fc, row, deep, g_p.facing) : -2;
            if (r == -2) { BrainSay(L"手头没床…"); fail_ = true; return; }
            if (r != 1) {
                Glog("[sleep] bed place rejected (%d,%d)\n", fc, row);
                BrainSay(L"这里放不下床…"); fail_ = true; return;
            }
            if (!g_caps.bedFind(&hc_, &hr_, &deep_)) { fail_ = true; return; }
            Glog("[sleep] bed placed, head=(%d,%d) deep=%d\n", hc_, hr_, deep_);
        }
        SetupBed();
        Glog("[sleep] bed head=(%d,%d) deep=%d top=%.1f span=[%.1f,%.1f] pet=(%.1f,%.1f) z=%.2f\n",
             hc_, hr_, deep_, bedTop_, (double)bedL_, (double)bedR_, (double)g_p.x, (double)g_p.y, (double)g_p.z);
        if (OnBedTop() && PetDeep() == deep_) Lie();       
    }
    bool tick(float dt) override {
        if (fail_) return false;
        t_ += dt;
        if (st_ == St::Sleep) {                            
            if (g_p.grabbed) { Glog("[sleep] wake: grabbed\n"); return false; }
            if (std::fabs(g_p.y - bedTop_) > PetBS()) {    
                Glog("[sleep] wake: bed gone\n");
                BrainSay(L"床没了！"); return false;
            }
            zzzT_ += dt;
            if (zzzT_ >= 5.0f) { BrainSay(L"Zzz…", 3.5f); zzzT_ = 0; }
            return t_ < 90.0f;                             
        }
        switch (st_) {
        case St::ZAlign:                                   
            if (std::fabs(g_p.z - tz_) < 0.15f) { st_ = St::Walk; t_ = 0; break; }
            if (t_ > 3.0f) { BrainSay(L"挤不过去…"); return false; }
            break;
        case St::Walk:                                     
            if (OnBedTop()) { Lie(); break; }
            {
                float tx = (g_p.x < bedL_) ? bedL_ : ((g_p.x > bedR_) ? bedR_ : g_p.x);
                float d = std::fabs(g_p.x - tx);
                if (d <= PetBS() * 0.95f) { st_ = St::Hop; t_ = 0; break; }
                walkDir_ = tx > g_p.x ? 1 : -1;
                if (t_ > 10.0f) { BrainSay(L"走不过去…"); return false; }
            }
            break;
        case St::Hop:                                      
            if (OnBedTop()) { Glog("[sleep] landed t=%.2f\n", (double)t_); Lie(); break; }
            if (g_p.onGround && t_ > 2.0f) {               
                if (++tries_ >= 2) { BrainSay(L"爬不上去…"); return false; }
                st_ = St::Walk; t_ = 0; break;
            }
            if (t_ > 8.0f) { BrainSay(L"爬不上去…"); return false; }
            break;
        case St::Sleep: break;                             
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::ZAlign) {
            if (tz_ > g_p.z + 0.15f) in.moveIn = true;
            else if (tz_ < g_p.z - 0.15f) in.moveOut = true;
        } else if (st_ == St::Walk) {
            if (walkDir_ > 0) in.right = true; else if (walkDir_ < 0) in.left = true;
        } else if (st_ == St::Hop) {
            in.jump = true;                                
            if (cx_ > g_p.x + 4.0f) in.right = true;
            else if (cx_ < g_p.x - 4.0f) in.left = true;
        }
        
    }
    void stop() override { g_p.sleeping = false; }         
private:
    enum class St { ZAlign, Walk, Hop, Sleep };
    bool OnBedTop() const {
        return g_p.onGround && std::fabs(g_p.y - bedTop_) < 4.0f &&
               g_p.x > bedL_ - 6.0f && g_p.x < bedR_ + 6.0f;
    }
    void Lie() {
        st_ = St::Sleep; t_ = 0; zzzT_ = 3.0f;             
        g_p.ClearAim();
        g_p.Teleport(cx_, bedTop_);
        g_p.z = tz_;                                       
        g_p.EnterBlock(bedTop_, BlockX0(hc_), BlockX0(hc_ + 1));   
        g_p.x = cx_;
        g_p.facing = bedFacing_;                            
        g_p.sleeping = true;
        BrainSay(L"好困…", 2.5f);
        PetEventPush(PET_EV_SLEEP, g_cur->id, 0, g_p.x, g_p.y - PetBS(), 0);   
        Glog("[sleep] lying at (%.1f, %.1f)\n", (double)cx_, (double)bedTop_);
    }
    void SetupBed() {                                      
        bedTop_ = g_worldGround - (hr_ + 0.5625f) * PetBS();
        cx_ = BlockX0(hc_) + PetBS() * 0.5f;
        tz_ = deep_ + 0.5f;
        
        
        
        
        bedL_ = BlockX0(hc_); bedR_ = bedL_ + PetBS();
        if (g_caps.blockAt(hc_ - 1, hr_, deep_) == 131) {
            bedL_ -= PetBS();
            bedFacing_ = 1;                  
        } else if (g_caps.blockAt(hc_ + 1, hr_, deep_) == 131) {
            bedR_ += PetBS();
            bedFacing_ = -1;                 
        } else {
            bedFacing_ = (g_p.facing >= 0 ? 1 : -1);   
        }
    }
    St st_ = St::ZAlign;
    float t_ = 0, zzzT_ = 0, bedTop_ = 0, cx_ = 0, tz_ = 0, bedL_ = 0, bedR_ = 0;
    int hc_ = 0, hr_ = 0, deep_ = 0, walkDir_ = 0, tries_ = 0, bedFacing_ = 1;
    bool fail_ = false, direct_ = false;
};


class SitGoal : public Goal {
public:
    explicit SitGoal(float dur) : dur_(dur) {}
    const char* name() const override { return "sit"; }
    void start() override { t_ = 0; }
    bool tick(float dt) override { t_ += dt; return t_ < dur_; }
    void input(ManualInput& in) const override { in.sit = true; }
private:
    float dur_, t_ = 0;
};


class HoldGoal : public Goal {
public:
    explicit HoldGoal(std::wstring a) : a_(std::move(a)) {}
    const char* name() const override { return "hold"; }
    void start() override { PetHoldFromBackpack(a_); }
    bool tick(float) override { return false; }   
private:
    std::wstring a_;
};

class HotbarGoal : public Goal {
public:
    explicit HotbarGoal(std::wstring a) : a_(std::move(a)) {}
    const char* name() const override { return "hotbar"; }
    void start() override { PetHotbarCmd(a_); }
    bool tick(float) override { return false; }   
private:
    std::wstring a_;
};













class ApproachGoal : public Goal {
public:
    ApproachGoal(int tid, float faceDur, float followDur, int relLevel)
        : tid_(tid), faceDur_(faceDur), followDur_(followDur), rel_(relLevel) {}
    const char* name() const override { return "approach"; }
    void start() override {
        st_ = St::Walk; phT_ = 0; faceT_ = 0; followT_ = 0; sw_.reset();
        walkDir_ = 0; zdir_ = 0; stuckT_ = 0; lastX_ = g_p.x; gainDone_ = false; fail_ = false;
        
        want_ = 1.25f + 0.25f * (float)((g_cur->id + tid_) % 4);
        Pet* tg = Find();
        if (!tg || tg == g_cur) {
            Glog("[approach] pet%d target pet%d missing\n", g_cur ? g_cur->id : 0, tid_);
            fail_ = true;
            return;
        }
        const float bs = PetBS();
        float dx = tg->p.x - g_p.x;
        Glog("[approach] pet%d -> pet%d dist=%.2f want=%.2f face=%.1fs follow=%.1fs rel=%d\n",
             g_cur->id, tid_, std::fabs(dx) / bs, (double)want_, (double)faceDur_, (double)followDur_, rel_);
    }
    bool tick(float dt) override {
        if (fail_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) return false;
        phT_ += dt;
        const float bs = PetBS();
        float dx = tg->p.x - g_p.x;
        float dist = std::fabs(dx) / bs;
        
        
        bool canWalk = (g_p.layer == 0 || g_p.layer == 3) && tg->p.layer == 0 &&
                       std::fabs(tg->p.y - g_p.y) <= 2.5f * bs;
        const int targetDeep = tg->p.z >= 1.0f ? 1 : 0;
        const bool sameBand = PetDeep() == targetDeep;
        switch (st_) {
        case St::Walk:
            if (!canWalk || (dist <= want_ + 0.12f && sameBand)) { EnterFace(); break; }
            if (dist < 0.95f && sameBand) { st_ = St::Backoff; phT_ = 0; break; }   
            if (phT_ > 9.0f) { EnterFace(); break; }                    
            zdir_ = sameBand ? 0 : (targetDeep == 1 ? 1 : -1);          
            walkDir_ = std::fabs(dx) > 0.6f * bs ? (dx > 0 ? 1 : -1) : 0;
            sw_.tick(dt, walkDir_, targetDeep);
            if (std::fabs(g_p.x - lastX_) > 2.0f) { lastX_ = g_p.x; stuckT_ = 0; }
            else if ((stuckT_ += dt) > 1.6f) EnterFace();               
            break;
        case St::Backoff:
            walkDir_ = dx >= 0 ? -1 : 1;
            if (dist >= 1.2f || phT_ > 1.2f || std::fabs(g_p.x - lastX_) < 0.5f) EnterFace();
            break;
        case St::Face:
            if (dist < 0.72f && canWalk && sameBand) { st_ = St::Backoff; phT_ = 0; break; }   
            if (dx != 0.0f) g_p.facing = dx >= 0 ? 1 : -1;
            if (followDur_ > 0.0f) {   
                followT_ += dt;
                if ((dist > 3.2f || !sameBand) && canWalk) {
                    st_ = St::Walk; phT_ = 0; stuckT_ = 0; lastX_ = g_p.x;
                    break;
                }
            }
            faceT_ += dt;
            if (faceT_ >= faceDur_ && followT_ >= followDur_) {
                
                if (followDur_ <= 0.0f && rel_ <= 1 && ((g_cur->id + tid_) & 1)) {
                    st_ = St::Disperse; phT_ = 0;
                    break;
                }
                return false;
            }
            break;
        case St::Disperse: {
            walkDir_ = dx >= 0 ? -1 : 1;   
            if (phT_ > 1.4f || dist >= 3.6f) return false;
            break; }
        }
        
        
        if (st_ == St::Face) {
            g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
            tg->p.SocialGaze(g_p.x, g_p.y - 1.62f * bs, g_p.z);
            if (!gainDone_) {   
                gainDone_ = true;
                PetRelAdd(g_cur->id, tid_, 1, "approach");
            }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) {
            sw_.input(in);
            if (sw_.st == SmartWalk::Go) {   
                if (zdir_ > 0) in.moveIn = true;
                else if (zdir_ < 0) in.moveOut = true;
            }
        } else if (st_ == St::Backoff || st_ == St::Disperse) {
            if (walkDir_ > 0) in.right = true;
            else if (walkDir_ < 0) in.left = true;
        }
    }
    void stop() override { g_p.ClearAim(); }
private:
    enum class St { Walk, Backoff, Face, Disperse };
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    void EnterFace() { st_ = St::Face; phT_ = 0; faceT_ = 0; zdir_ = 0; sw_.reset(); }
    int tid_ = 0, rel_ = 0;
    float faceDur_ = 3.4f, followDur_ = 0.0f, want_ = 1.6f;
    St st_ = St::Walk;
    float phT_ = 0, faceT_ = 0, followT_ = 0, stuckT_ = 0, lastX_ = 0;
    int walkDir_ = 0, zdir_ = 0;
    bool fail_ = false, gainDone_ = false;
    SmartWalk sw_;
};












struct PetChaser {
    SmartWalk sw;
    int dir = 0;             
    int zdir = 0;            
    int blocked = 0;         
    float stuckT = 0, lastX = 0, lastZ = 0;

    void reset() {
        sw.reset(); dir = 0; zdir = 0; blocked = 0;
        stuckT = 0; lastX = g_p.x; lastZ = g_p.z;
    }
    
    static bool CanReach(const Pet* tg, float bs) {
        if (!(g_p.layer == 0 || g_p.layer == 3)) return false;
        if (tg->p.layer != 0) return false;
        if (tg->p.z >= 1.95f || tg->p.z <= 0.05f) return false;
        return std::fabs(tg->p.y - g_p.y) <= 2.5f * bs;
    }
    
    bool tick(float dt, Pet* tg, float stopDist) {
        const float bs = PetBS();
        const float dx = tg->p.x - g_p.x;
        const float dist = std::fabs(dx) / bs;
        const float dz = tg->p.z - g_p.z;
        if (!CanReach(tg, bs)) {
            dir = 0; zdir = 0; blocked = 1; sw.reset();
            return false;
        }
        zdir = 0;
        if (std::fabs(dz) > 0.30f) zdir = dz > 0.0f ? 1 : -1;
        const bool inBand = std::fabs(dz) <= 0.55f;
        if (dist <= stopDist && inBand) {
            dir = 0; zdir = 0; blocked = 0; sw.reset();
            return true;
        }
        blocked = 0;
        dir = dist <= stopDist ? 0 : (dx > 0.0f ? 1 : -1);
        if (dir == 0 && zdir == 0) return true;
        sw.tick(dt, dir);
        
        const bool zOnly = (dir == 0 && zdir != 0);
        if (!sw.busy()) {
            float moved = zOnly ? std::fabs(g_p.z - lastZ) : std::fabs(g_p.x - lastX);
            if (moved > (zOnly ? 0.04f : 2.0f)) {
                lastX = g_p.x; lastZ = g_p.z; stuckT = 0;
            } else if ((stuckT += dt) > 2.2f) {
                blocked = 2; dir = 0; zdir = 0; sw.reset();
                return false;
            }
        } else {
            lastX = g_p.x; lastZ = g_p.z; stuckT = 0;
        }
        return false;
    }
    void input(ManualInput& in) const {
        sw.input(in);
        
        if (zdir != 0 && sw.st == SmartWalk::Go) {
            if (zdir > 0) in.moveIn = true; else in.moveOut = true;
        }
    }
};


class ComeToGoal : public Goal {
public:
    ComeToGoal(int tid, float dist) : tid_(tid), want_(dist) {}
    const char* name() const override { return "come_to"; }
    void start() override {
        ch_.reset(); t_ = 0; faceT_ = 0; arrived_ = false; fail_ = false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) {
            Glog("[come_to] pet%d target pet%d missing\n", g_cur ? g_cur->id : 0, tid_);
            fail_ = true;
            return;
        }
        Glog("[come_to] pet%d -> pet%d want=%.1f\n", g_cur->id, tid_, (double)want_);
    }
    bool tick(float dt) override {
        if (fail_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) return false;
        t_ += dt;
        const float bs = PetBS();
        if (!arrived_) {
            bool atGoal = ch_.tick(dt, tg, want_);
            if (atGoal) {
                arrived_ = true; faceT_ = 0; ch_.reset();
            } else if (ch_.blocked == 1) {            
                arrived_ = true; faceT_ = 0.4f; ch_.reset();
            } else if (ch_.blocked == 2 || t_ > 15.0f) {
                Glog("[come_to] pet%d give up blocked=%d t=%.1f\n", g_cur->id, ch_.blocked, (double)t_);
                BrainSay(L"我过不去…", 2.0f);
                return false;
            }
        } else {
            faceT_ += dt;
            if (faceT_ >= 1.2f) return false;
        }
        if (arrived_) {
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
            tg->p.SocialGaze(g_p.x, g_p.y - 1.62f * bs, g_p.z);
        }
        return true;
    }
    void input(ManualInput& in) const override { if (!arrived_) ch_.input(in); }
    void stop() override { g_p.ClearAim(); }
private:
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    int tid_ = 0; float want_ = 1.6f;
    PetChaser ch_;
    float t_ = 0, faceT_ = 0;
    bool arrived_ = false, fail_ = false;
};


class FollowPetGoal : public Goal {
public:
    FollowPetGoal(int tid, float dur) : tid_(tid), dur_(dur) {}
    const char* name() const override { return "follow_pet"; }
    void start() override {
        ch_.reset(); t_ = 0; gainT_ = 0; fail_ = false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) {
            Glog("[follow_pet] pet%d target pet%d missing\n", g_cur ? g_cur->id : 0, tid_);
            fail_ = true;
            return;
        }
        Glog("[follow_pet] pet%d -> pet%d dur=%.0fs\n", g_cur->id, tid_, (double)dur_);
    }
    bool tick(float dt) override {
        if (fail_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        Pet* tg = Find();
        if (!tg || tg == g_cur || tg->p.grabbed) return false;
        t_ += dt;
        if (t_ >= dur_) return false;
        const float bs = PetBS();
        bool atGoal = ch_.tick(dt, tg, 2.0f);
        if (ch_.blocked == 1) {           
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
            gainT_ = std::max(0.0f, gainT_ - dt);
            return true;
        }
        if (ch_.blocked == 2) ch_.reset();   
        if (atGoal) {
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
            tg->p.SocialGaze(g_p.x, g_p.y - 1.62f * bs, g_p.z);
            gainT_ += dt;
            if (gainT_ >= 6.0f) { gainT_ = 0; PetRelAdd(g_cur->id, tid_, 1, "follow"); }
        } else {
            gainT_ = std::max(0.0f, gainT_ - dt * 0.5f);
        }
        return true;
    }
    void input(ManualInput& in) const override { ch_.input(in); }
    void stop() override { g_p.ClearAim(); }
private:
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    int tid_ = 0; float dur_ = 30.0f;
    PetChaser ch_;
    float t_ = 0, gainT_ = 0;
    bool fail_ = false;
};


class LookAtPetGoal : public Goal {
public:
    LookAtPetGoal(int tid, float dur) : tid_(tid), dur_(dur) {}
    const char* name() const override { return "look_at"; }
    void start() override {
        t_ = 0; fail_ = false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) { fail_ = true; return; }
        Glog("[look_at] pet%d -> pet%d dur=%.1fs\n", g_cur->id, tid_, (double)dur_);
    }
    bool tick(float dt) override {
        if (fail_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) return false;
        t_ += dt;
        if (t_ >= dur_) return false;
        const float bs = PetBS();
        g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
        g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
        g_p.BreakIdleLook();
        return true;
    }
    void stop() override { g_p.ClearAim(); }
private:
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    int tid_ = 0; float dur_ = 4.0f;
    float t_ = 0;
    bool fail_ = false;
};


static int NearestSiblingId(const Pet* self) {
    int best = 0;
    float bd = 1e30f;
    for (int i = 0; i < PET_MAX; ++i) {
        const Pet& o = g_pets[i];
        if (!o.alive || &o == self) continue;
        if (o.p.grabbed || o.p.sleeping) continue;
        float d = std::fabs(o.p.x - self->p.x) + std::fabs(o.p.y - self->p.y) * 0.5f;
        if (d < bd) { bd = d; best = o.id; }
    }
    return best;
}


class ShowItemGoal : public Goal {
public:
    ShowItemGoal(std::wstring item, int tid, float dur = 3.0f)
        : item_(std::move(item)), tid_(tid), dur_(dur) {}
    const char* name() const override { return "show_item"; }
    void start() override {
        t_ = 0; ok_ = false; fxDone_ = false;
        if (!PetHoldFromBackpack(item_)) {
            Glog("[show_item] pet%d hold failed len=%u\n", g_cur ? g_cur->id : 0, (unsigned)item_.size());
            BrainSay(L"我拿不出那个…", 2.0f);
            return;
        }
        ok_ = true;
        Pet* tg = Find();
        if (tid_ > 0 && !tg) tid_ = 0;
        Glog("[show_item] pet%d item='%ls' tid=%d\n", g_cur->id, item_.c_str(), tid_);
        if (tid_ > 0 && tg) tg->p.SocialGaze(g_p.x, g_p.y - 1.62f * PetBS(), g_p.z);
    }
    bool tick(float dt) override {
        if (!ok_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        t_ += dt;
        if (t_ >= dur_) return false;
        const float bs = PetBS();
        if (tid_ > 0) {
            Pet* tg = Find();
            if (!tg || tg == g_cur) { tid_ = 0; return true; }
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.5f * bs, g_p.z - tg->p.z);
            if (!fxDone_) { fxDone_ = true; PetFxEmote(g_cur->id, L"♪", 1.8f); PetFxSparkle(g_cur->id, 3); }
        } else {   
            g_p.AimAt(g_p.x, g_p.y - 1.62f * bs, g_p.z + 1.0f);
            if (!fxDone_) { fxDone_ = true; PetFxEmote(g_cur->id, L"♪", 1.8f); PetFxSparkle(g_cur->id, 3); }
        }
        return true;
    }
    void stop() override { g_p.ClearAim(); }
private:
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    std::wstring item_;
    int tid_ = 0;
    float dur_ = 3.0f, t_ = 0;
    bool ok_ = false, fxDone_ = false;
};



class GiveItemGoal : public Goal {
public:
    GiveItemGoal(std::wstring item, int tid) : item_(std::move(item)), tid_(tid) {}
    const char* name() const override { return "give_item"; }
    void start() override {
        st_ = St::Walk; t_ = 0; aimT_ = 0; ok_ = false; ch_.reset();
        if (tid_ <= 0) tid_ = NearestSiblingId(g_cur);
        Pet* tg = tid_ > 0 ? Find() : nullptr;
        if (!tg || tg == g_cur) {
            Glog("[give_item] pet%d target missing\n", g_cur ? g_cur->id : 0);
            BrainSay(L"旁边没人收呀…", 2.0f);
            return;
        }
        if (!PetHoldFromBackpack(item_)) {
            Glog("[give_item] pet%d hold failed len=%u\n", g_cur ? g_cur->id : 0, (unsigned)item_.size());
            BrainSay(L"我拿不出那个…", 2.0f);
            return;
        }
        ok_ = true;
        Glog("[give_item] pet%d -> pet%d item='%ls'\n", g_cur->id, tid_, item_.c_str());
    }
    bool tick(float dt) override {
        if (!ok_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        Pet* tg = Find();
        if (!tg || tg == g_cur) { BrainSay(L"人呢…", 2.0f); return false; }
        const float bs = PetBS();
        t_ += dt;
        if (st_ == St::Walk) {
            bool atGoal = ch_.tick(dt, tg, 1.9f);
            float dist = std::fabs(tg->p.x - g_p.x) / bs;
            if (atGoal) { st_ = St::Face; aimT_ = 0; ch_.reset(); }
            else if (ch_.blocked == 1 || ch_.blocked == 2 || t_ > 15.0f) {
                if (dist <= 4.5f) { st_ = St::Face; aimT_ = 0; ch_.reset(); }   
                else { BrainSay(L"我走不过去…", 2.0f); return false; }
            }
        } else if (st_ == St::Face) {
            
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.1f * bs, g_p.z - tg->p.z);
            aimT_ += dt;
            if (aimT_ >= 0.35f) {
                int slot = (int)(g_cur - g_pets);
                if (slot < 0 || slot >= PET_MAX) slot = 0;
                if (!DropItemFromPetHand(slot, false)) { BrainSay(L"东西拿不出来…", 2.0f); return false; }
                g_p.Swing();
                PetEventPush(PET_EV_GIFT, g_cur->id, tid_, tg->p.x, tg->p.y - 1.2f * bs, 0);
                Glog("[give_item] pet%d gave to pet%d\n", g_cur->id, tid_);
                return false;
            }
        }
        return true;
    }
    void input(ManualInput& in) const override { if (st_ == St::Walk) ch_.input(in); }
    void stop() override { g_p.ClearAim(); }
private:
    enum class St { Walk, Face };
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    std::wstring item_;
    int tid_ = 0;
    St st_ = St::Walk;
    PetChaser ch_;
    float t_ = 0, aimT_ = 0;
    bool ok_ = false;
};





class AssistGoal : public Goal {
public:
    AssistGoal(int tid, float dur) : tid_(tid), dur_(dur) {}
    const char* name() const override { return "assist"; }
    void start() override {
        ch_.reset(); t_ = 0; gainT_ = 0; cheerCd_ = 0; placeT_ = 0; fail_ = false;
        st_ = St::Follow;
        if (tid_ <= 0) tid_ = NearestSiblingId(g_cur);
        Pet* tg = tid_ > 0 ? Find() : nullptr;
        if (!tg || tg == g_cur) {
            Glog("[assist] pet%d target missing\n", g_cur ? g_cur->id : 0);
            fail_ = true;
            return;
        }
        seenSeq_ = tg->placeSeq;
        Glog("[assist] pet%d assisting pet%d dur=%.0fs\n", g_cur->id, tid_, (double)dur_);
    }
    bool tick(float dt) override {
        if (fail_) return false;
        if (g_p.grabbed || g_p.sleeping || g_cur->userManual || g_invOpen) return false;
        Pet* tg = Find();
        if (!tg || tg == g_cur || tg->p.grabbed) return false;
        t_ += dt;
        if (t_ >= dur_) return false;
        if (cheerCd_ > 0.0f) cheerCd_ -= dt;
        const float bs = PetBS();
        if (st_ == St::Place) return TickPlace(dt);
        if (tg->placeSeq != seenSeq_) {           
            seenSeq_ = tg->placeSeq;
            if (cheerCd_ <= 0.0f) {
                PetFxWave(g_cur->id, 0.6f);
                if (liEmoteFree()) PetFxEmote(g_cur->id, L"♪", 1.4f);
                cheerCd_ = 3.0f;
            }
            if (TryBeginCopy(tg)) return true;
        }
        bool atGoal = ch_.tick(dt, tg, 2.1f);
        if (ch_.blocked == 1) {
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
            return true;
        }
        if (ch_.blocked == 2) ch_.reset();
        if (atGoal) {
            g_p.facing = tg->p.x >= g_p.x ? 1 : -1;
            g_p.AimAt(tg->p.x, tg->p.y - 1.62f * bs, g_p.z - tg->p.z);
            gainT_ += dt;
            if (gainT_ >= 5.0f) { gainT_ = 0; PetRelAdd(g_cur->id, tid_, 1, "assist"); }
        } else {
            gainT_ = std::max(0.0f, gainT_ - dt * 0.5f);
        }
        return true;
    }
    void input(ManualInput& in) const override { if (st_ == St::Follow) ch_.input(in); }
    void stop() override { g_p.ClearAim(); }
private:
    enum class St { Follow, Place };
    bool liEmoteFree() const { return g_cur && g_cur->emoteT <= 0.0f; }
    Pet* Find() const {
        for (int i = 0; i < PET_MAX; ++i)
            if (g_pets[i].alive && g_pets[i].id == tid_ && &g_pets[i] != g_cur) return &g_pets[i];
        return nullptr;
    }
    bool TryBeginCopy(Pet* tg) {
        const int id = tg->lastPlaceId, row = tg->lastPlaceRow, deep = tg->lastPlaceDeep, col = tg->lastPlaceCol;
        if (id < 0 || id > 126) return false;      
        const int dir = tg->p.facing >= 0 ? 1 : -1;
        const int offs[5] = { dir, -dir, dir * 2, -dir * 2, dir * 3 };
        for (int off : offs) {
            int c = col + off;
            if (c < -4000 || c > 4000) continue;
            if (g_caps.blockAt && g_caps.blockAt(c, row, deep) >= 0) continue;   
            if (!AiInReach(c, row, deep)) continue;                              
            if (g_hotbarInv[g_hotbarSel] != id) {                               
                if (!PetHoldFromBackpack(std::to_wstring(id))) return false;
                for (int k = 0; k < 9; ++k) if (g_hotbarInv[k] == id) { g_hotbarSel = k; break; }
                if (g_hotbarInv[g_hotbarSel] != id) return false;
            }
            placeCol_ = c; placeRow_ = row; placeDeep_ = deep; placeT_ = 0;
            st_ = St::Place;
            ch_.reset();
            g_p.AimAt(BlockX0(c) + PetBS() * 0.5f, BlockTopY(row) + PetBS() * 0.5f, 0.0f);
            Glog("[assist] pet%d copy place cell=(%d,%d) deep=%d id=%d\n", g_cur->id, c, row, deep, id);
            return true;
        }
        return false;
    }
    bool TickPlace(float dt) {
        g_p.AimAt(BlockX0(placeCol_) + PetBS() * 0.5f, BlockTopY(placeRow_) + PetBS() * 0.5f, 0.0f);
        placeT_ += dt;
        if (placeT_ < 0.25f) return true;
        int r = g_caps.placeAt ? g_caps.placeAt(placeCol_, placeRow_, placeDeep_) : 0;
        Glog("[assist] pet%d copy place result=%d cell=(%d,%d) deep=%d\n",
             g_cur->id, r, placeCol_, placeRow_, placeDeep_);
        if (r != 1 && cheerCd_ <= 0.0f && liEmoteFree()) { PetFxEmote(g_cur->id, L"?", 1.4f); cheerCd_ = 2.5f; }
        st_ = St::Follow;
        placeT_ = 0;
        ch_.reset();
        return true;
    }
    int tid_ = 0;
    float dur_ = 20.0f;
    St st_ = St::Follow;
    PetChaser ch_;
    unsigned seenSeq_ = 0;
    int placeCol_ = 0, placeRow_ = 0, placeDeep_ = 0;
    float t_ = 0, gainT_ = 0, cheerCd_ = 0, placeT_ = 0;
    bool fail_ = false;
};

} 


static Goal* SayMake(const wchar_t* arg) {
    if (!arg[0]) return nullptr;
    int depth = g_cur ? g_cur->sayNextDepth : 0;   
    return new SayGoal(arg, 0.0f, depth);   
}
static Goal* WaveMake(const wchar_t*) { return new WaveGoal(1.2f); }
static Goal* LookMake(const wchar_t* arg) {
    if (!arg[0]) return nullptr;
    return new LookGoal(arg);
}
static Goal* DanceMake(const wchar_t*) { return new DanceGoal(); }
static Goal* SleepMake(const wchar_t* arg) {
    
    if (arg[0]) {
        wchar_t* end = nullptr;
        long hc = wcstol(arg, &end, 10);
        if (end && *end == L',') {
            long hr = wcstol(end + 1, &end, 10);
            if (end && *end == L',')
                return new SleepGoal((int)hc, (int)hr, (int)wcstol(end + 1, &end, 10));
        }
    }
    return new SleepGoal();
}
static Goal* SitMake(const wchar_t* arg) {
    float s = (float)_wtoi(arg);
    return new SitGoal(s > 0.1f ? (s > 60.0f ? 60.0f : s) : 6.0f);
}
static Goal* HoldMake(const wchar_t* arg) {
    return new HoldGoal(arg ? arg : L"");
}
static Goal* HotbarMake(const wchar_t* arg) {
    return new HotbarGoal(arg ? arg : L"");
}
static Goal* ApproachMake(const wchar_t* arg) {
    if (!arg || !arg[0]) return nullptr;
    int tid = 0, rel = 0;
    float face = 3.4f, follow = 0.0f;
    int n = swscanf_s(arg, L"%d,%f,%f,%d", &tid, &face, &follow, &rel);
    if (n < 1 || tid < 1 || tid > PET_MAX) return nullptr;
    if (face < 1.0f) face = 1.0f;
    if (face > 12.0f) face = 12.0f;
    if (follow < 0.0f) follow = 0.0f;
    if (follow > 20.0f) follow = 20.0f;
    if (rel < 0) rel = 0;
    return new ApproachGoal(tid, face, follow, rel);
}
PET_SKILL(approach, "approach", "走到兄弟附近1~3格并面对面数秒（编号[,注视秒,跟随秒,关系等级]）", "编号[,秒,跟随秒,等级]", "social", ApproachMake)
PET_SKILL(hold,   "hold",   "静默从创造背包取出物品举在手上（钻石剑/铁镐/草方块等；空手=收起）", "物品名", "social", HoldMake)
PET_SKILL(hotbar, "hotbar", "切换物品栏选中槽，直接持有已经取出来的物品（1-9/next/prev/物品名/空手）", "槽位|next|prev|物品名", "social", HotbarMake)
PET_SKILL(say,   "say",   "说话（≤20字，口语；@编号 点名/@all 全员）", "台词", "social", SayMake)
PET_SKILL(wave,  "wave",  "挥手", "", "social", WaveMake)
PET_SKILL(look,  "look",  "转头看该方向", "front|back|left|right|up|down|cursor", "social", LookMake)
PET_SKILL(dance, "dance", "边跳边挥手（约3.6秒）", "", "social", DanceMake)
PET_SKILL(sleep, "sleep", "上床睡觉（需世界里有床；被打断/抓取/90秒自动醒）", "", "social", SleepMake)
PET_SKILL(sit,   "sit",   "坐下休息", "秒", "social", SitMake)



static bool ParseIdFloat(const wchar_t* arg, int& id, float& val, float def) {
    if (!arg || !arg[0]) return false;
    wchar_t* end = nullptr;
    long v = wcstol(arg, &end, 10);
    if (end == arg) return false;
    id = (int)v;
    val = def;
    const wchar_t* p = end;
    while (*p == L',' || *p == L'，' || *p == L' ' || *p == L'\t') ++p;
    if (*p) val = (float)wcstod(p, nullptr);
    return true;
}

static bool ParseItemTarget(const wchar_t* raw, std::wstring& item, int& tid) {
    item.clear(); tid = 0;
    if (!raw) return false;
    std::wstring cur;
    auto flush = [&]() {
        if (cur.empty()) return;
        bool digits = true;
        for (wchar_t c : cur) if (c < L'0' || c > L'9') { digits = false; break; }
        if (digits && tid == 0) {
            int v = _wtoi(cur.c_str());
            if (v >= 1 && v <= PET_MAX) { tid = v; cur.clear(); return; }
        }
        item += cur;
        cur.clear();
    };
    for (const wchar_t* p = raw; ; ++p) {
        wchar_t c = *p;
        if (c == L'\0') { flush(); break; }
        if (c == L',' || c == L'，' || c == L' ' || c == L'\t' || c == L'@' || c == L'＠') { flush(); continue; }
        if (c == L'"' || c == L'\'' || c == L'「' || c == L'」' || c == L'『' || c == L'』') continue;
        cur += c;
    }
    return !item.empty();
}
static Goal* ComeToMake(const wchar_t* arg) {
    int tid = 0; float dist = 1.6f;
    if (!ParseIdFloat(arg, tid, dist, 1.6f) || tid < 1 || tid > PET_MAX) return nullptr;
    dist = std::clamp(dist, 0.9f, 6.0f);
    return new ComeToGoal(tid, dist);
}
static Goal* FollowPetMake(const wchar_t* arg) {
    int tid = 0; float dur = 30.0f;
    if (!ParseIdFloat(arg, tid, dur, 30.0f) || tid < 1 || tid > PET_MAX) return nullptr;
    dur = std::clamp(dur, 4.0f, 120.0f);
    return new FollowPetGoal(tid, dur);
}
static Goal* LookAtMake(const wchar_t* arg) {
    int tid = 0; float dur = 4.0f;
    if (!ParseIdFloat(arg, tid, dur, 4.0f) || tid < 1 || tid > PET_MAX) return nullptr;
    dur = std::clamp(dur, 1.0f, 30.0f);
    return new LookAtPetGoal(tid, dur);
}
static Goal* ShowItemMake(const wchar_t* arg) {
    std::wstring item; int tid = 0;
    if (!ParseItemTarget(arg, item, tid)) return nullptr;
    return new ShowItemGoal(item, tid, 3.0f);
}
static Goal* GiveItemMake(const wchar_t* arg) {
    std::wstring item; int tid = 0;
    if (!ParseItemTarget(arg, item, tid)) return nullptr;
    return new GiveItemGoal(item, tid);
}
static Goal* AssistMake(const wchar_t* arg) {
    int tid = 0; float dur = 20.0f;
    if (arg && arg[0]) {
        if (!ParseIdFloat(arg, tid, dur, 20.0f)) return nullptr;
        if (tid < 1 || tid > PET_MAX) return nullptr;
    }
    dur = std::clamp(dur, 4.0f, 120.0f);
    return new AssistGoal(tid, dur);
}
PET_SKILL(come_to,    "come_to",    "走到指定编号兄弟身边（编号[,距离块]）", "编号[,距离]", "social", ComeToMake)
PET_SKILL(follow_pet, "follow_pet", "持续跟随指定编号兄弟（编号[,秒]；跨前景/背景带跟随）", "编号[,秒]", "social", FollowPetMake)
PET_SKILL(look_at,    "look_at",    "持续注视指定编号兄弟（编号[,秒]）", "编号[,秒]", "social", LookAtMake)
PET_SKILL(show_item,  "show_item",  "把物品举在手上展示（物品名[,编号]；无编号面向用户）", "物品名[,编号]", "social", ShowItemMake)
PET_SKILL(give_item,  "give_item",  "把物品抛给兄弟，对方走近拾取放进背包（物品名[,编号]）", "物品名[,编号]", "social", GiveItemMake)
PET_SKILL(assist,     "assist",     "协作：跟着兄弟搭把手，在旁复制放置同款方块（编号[,秒]）", "编号[,秒]", "social", AssistMake)
