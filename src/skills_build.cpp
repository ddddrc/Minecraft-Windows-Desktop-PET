







#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include "skill.h"
#include "skills_common.h"
#include "log.h"

constexpr float PI = 3.14159265f;

namespace {


class OperateGoal : public Goal {
public:
    OperateGoal(bool specified, int col, int row, const char* nm, int deepOpt = -1)
        : specified_(specified), col_(col), row_(row), deep_(-1), deepOpt_(deepOpt), nm_(nm) {}
    void start() override {
        deep_ = deepOpt_ >= 0 ? deepOpt_ : PetDeep();   
        if (!specified_) { col_ = g_caps.petCol() + g_p.facing; row_ = PetFootRow() + 1; }
        Glog("[%s] cell=(%d,%d) deep=%d own=%d\n", nm_, col_, row_, deep_, PetDeep());
        if (!Pick()) return;              
        st_ = St::Walk; t_ = 0; waitAct_ = false; waitT_ = 0;
        nav_.BeginOperate(col_, row_, deep_);   
    }
    bool tick(float dt) override {
        if (fail_) return false;
        t_ += dt;
        switch (st_) {
        case St::Walk: {
            if (nav_.Tick(dt)) break;
            if (nav_.Failed()) {
                Glog("[%s] no path cell=(%d,%d) deep=%d\n", nm_, col_, row_, deep_);
                BrainSay(L"那边过不去…");
                return false;
            }
            st_ = St::Aim; t_ = 0;
            break; }
        case St::Aim: {                   
            g_p.AimAt(CenterX(), CenterY(), g_p.z - (deep_ ? 1.5f : 0.5f));
            if (g_p.AimReady() || t_ > 3.0f) {
                g_p.Swing();              
                t_ = 0; st_ = St::Act;
                break;
            }
            break; }
        case St::Act: {                   
            
            
            float at = g_p.GetPose().attackTime;
            if (waitAct_ || at >= 0.5f || t_ > 0.55f) {
                waitAct_ = true;
                g_p.AimAt(CenterX(), CenterY(), g_p.z - (deep_ ? 1.5f : 0.5f));
                if (Act()) return false;
                waitT_ += dt;
                if (waitT_ > 300.0f) {   
                    Glog("[%s] act wait timeout cell=(%d,%d)\n", nm_, col_, row_);
                    return false;
                }
            }
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Walk) nav_.Input(in);
    }
protected:
    virtual bool Pick() = 0;              
    virtual bool Act() = 0;               
    enum class St { Walk, Aim, Act };
    float CenterX() const { return BlockX0(col_) + PetBS() * 0.5f; }
    float CenterY() const { return BlockTopY(row_) + PetBS() * 0.5f; }
    bool  specified_, fail_ = false;
    int   col_, row_, deep_ = 0, deepOpt_ = -1;
    const char* nm_;
    St st_ = St::Walk;
    float t_ = 0;
    float waitT_ = 0;
    bool  waitAct_ = false;
    NavPath nav_;
};


class DigGoal : public OperateGoal {
public:
    using OperateGoal::OperateGoal;
    const char* name() const override { return "dig"; }
protected:
    bool Pick() override {
        if (g_caps.blockAt(col_, row_, deep_) < 0) {
            Glog("[dig] cell=(%d,%d) empty\n", col_, row_);
            BrainSay(L"那里没有方块呀"); fail_ = true;
            return false;
        }
        return true;
    }
    bool Act() override {
        if (g_caps.blockAt(col_, row_, deep_) < 0) {
            
            Glog("[dig] done cell=(%d,%d) (already broken)\n", col_, row_);
            return true;
        }
        if (g_caps.breakAt(col_, row_, deep_ == 1)) return true;   
        if (g_cur && g_cur->gameMode == GameMode::Survival) {
            
            int id = g_caps.blockAt(col_, row_, deep_);
            const mc::BlockProps* bp = id >= 0 ? mc::BlockById(id) : nullptr;
            if (bp && bp->hardness >= 0.0F && AiInReach(col_, row_, deep_)) return false;
        }
        Glog("[dig] FAILED cell=(%d,%d)\n", col_, row_);
        return true;
    }
};


class PlaceGoal : public OperateGoal {
public:
    using OperateGoal::OperateGoal;
    const char* name() const override { return "place"; }
protected:
    bool Pick() override {
        if (!g_caps.canPlace(col_, row_, deep_)) {
            Glog("[place] cell=(%d,%d) rejected\n", col_, row_);
            BrainSay(L"这里放不了…"); fail_ = true;
            return false;
        }
        if (g_caps.pickSlot() < 0) {
            BrainSay(L"手头没方块…"); fail_ = true;
            return false;
        }
        return true;
    }
    bool Act() override {
        int r = g_caps.placeAt(col_, row_, deep_);   
        if (r == 1) Glog("[place] done cell=(%d,%d) deep=%d\n", col_, row_, deep_);
        else if (r == -2) BrainSay(L"手头没方块…");
        else BrainSay(L"这里放不了…");
        return true;
    }
};







class ScaffoldGoal : public Goal {
public:
    explicit ScaffoldGoal(const wchar_t* arg) : tx_((float)_wtoi(arg)) {}
    const char* name() const override { return "scaffold"; }
    void start() override {
        deep_ = PetDeep();
        dir_ = tx_ > g_p.x ? 1 : -1;
        int fr = PetFootRow();
        road_ = fr >= 0 ? fr : 0;              
                                               
        st_ = St::Crouch;
        
        
        next_ = fr >= 0 ? StandCol() + dir_ : g_caps.petCol() + dir_;
        g_p.facing = -dir_;                    
        g_p.BreakIdleLook();                   
        stT_ = 0;
        t_ = 0; stuckT_ = 0; ncol_ = 0; logT_ = 0; aimed_ = false;
        lastX_ = g_p.x;
        Glog("[scaffold] start tx=%.0f dir=%d road=%d deep=%d next=%d fr=%d st=%d\n",
             tx_, dir_, road_, deep_, next_, fr, (int)st_);
        BrainSay(L"看我的蹲桥手艺！");
    }
    bool tick(float dt) override {
        t_ += dt; stT_ += dt;
        
        auto finish = [&](const wchar_t* say) {
            g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
            BrainSay(say); return false;
        };
        
        
        if (st_ == St::Crouch || st_ == St::Rise) {
            
            
            
            g_p.bodyYawBias = (float)dir_ * (PI * 0.25f);
            g_p.headOnlyAim = true;
            g_p.SnapBodyYaw(-PI * 0.5f * g_p.facing + (float)dir_ * (PI * 0.25f));
            g_p.SnapHeadYaw(-PI * 0.5f * g_p.facing + (float)dir_ * (PI * 0.25f));   
                                               
            if (!aimed_) {
                g_p.AimAt(BlockX0(next_) + (dir_ > 0 ? 0.0f : PetBS()),   
                          BlockTopY(road_) + PetBS() * 0.5f, 0.0f);
                aimed_ = true;
            }
        } else {
            g_p.bodyYawBias = 0; g_p.headOnlyAim = false;
            aimed_ = false;
        }
        if (t_ > 60.0f || ncol_ > 60) {
            Glog("[scaffold] stop t=%.1f ncol=%d\n", t_, ncol_);
            return finish(L"路太长，搭到这里啦");
        }
        
        
        
        while (!g_p.onGround &&
               g_caps.blockAt(next_, road_, deep_) >= 0 &&
               ((dir_ > 0 && g_p.x > BlockX0(next_) + PetBS()) ||
                (dir_ < 0 && g_p.x < BlockX0(next_)))) {
            next_ += dir_; ++ncol_;
        }
        if (!g_p.onGround && g_caps.blockAt(next_, road_, deep_) < 0) {
            int r = g_caps.pillarStep(next_, road_, deep_);
            if (r == -2) return finish(L"手头没方块了…");
            if (r == 1) Glog("[scaffold] placed(air) col=%d row=%d\n", next_, road_);
        }
        {
            if ((dir_ > 0 && g_p.x > tx_) || (dir_ < 0 && g_p.x < tx_)) {
                Glog("[scaffold] done x=%.0f ncol=%d\n", g_p.x, ncol_);
                return finish(L"搭到啦！");
            }
            
            if ((g_p.x - lastX_) * dir_ > PetBS() * 0.5f) { stuckT_ = 0; lastX_ = g_p.x; }
            else if ((stuckT_ += dt) > 8.0f) {
                Glog("[scaffold] stuck x=%.0f next=%d st=%d\n", g_p.x, next_, (int)st_);
                return finish(L"卡住了…搭不过去");
            }
        }
        switch (st_) {
        case St::Crouch: {                     
            if (g_p.onGround && PetFootRow() == road_) {
                int want = StandCol() + dir_;  
                if (want != next_ && g_caps.blockAt(next_, road_, deep_) < 0) {
                    Glog("[scaffold] realign next %d->%d\n", next_, want);
                    next_ = want;
                }
                if (g_caps.blockAt(next_, road_, deep_) < 0) {   
                    int r = g_caps.pillarStep(next_, road_, deep_);   
                    if (r == -2) return finish(L"手头没方块了…");
                    if (r == 1) { stT_ = 0; Glog("[scaffold] placed col=%d row=%d x=%.0f\n", next_, road_, g_p.x); }
                    else if (r == 0) Glog("[scaffold] place refuse col=%d\n", next_);
                }
                
                
                
                if (stT_ >= 0.35f && g_caps.blockAt(next_, road_, deep_) >= 0) { st_ = St::Rise; stT_ = 0; }
            } else if (g_p.onGround && PetFootRow() >= 0 && PetFootRow() != road_ && PetFootRow() < road_) {
                
                Glog("[scaffold] fell road=%d fr=%d\n", road_, PetFootRow());
                return finish(L"从桥上掉下来了…");
            }
            break; }
        case St::Rise: {                       
                                               
            
            if (g_caps.blockAt && g_caps.blockAt(next_, road_, deep_) < 0) {
                st_ = St::Crouch; stT_ = 0; break;
            }
            float edge = BlockX0(next_) + (dir_ > 0 ? PetBS() * 1.12f : PetBS() * -0.12f);
            
            if (g_p.onGround && PetFootRow() == road_ && g_caps.petCol) {
                float out = (dir_ > 0 ? g_p.x - (BlockX0(next_) + PetBS())
                                      : BlockX0(next_) - g_p.x) / PetBS();
                if (out >= 0.26f) { st_ = St::Crouch; stT_ = 0; break; }
            }
            if (g_p.onGround && PetFootRow() == road_ &&
                ((dir_ > 0 && g_p.x >= edge) || (dir_ < 0 && g_p.x <= edge))) {
                next_ += dir_;                 
                ++ncol_;
                aimed_ = false;                
                st_ = St::Crouch; stT_ = 0;    
            } else if (stT_ > 0.8f) {          
                st_ = St::Crouch; stT_ = 0;
            }
            break; }
        }
        if ((logT_ += dt) >= 0.5f) {
            logT_ = 0;
            Glog("[scaffold] t=%.1f x=%.0f fr=%d next=%d ncol=%d st=%d yaw=%.2f head=%.2f fc=%d bk=%d\n",
                 t_, g_p.x, g_p.onGround ? PetFootRow() : -9, next_, ncol_, (int)st_,
                 g_p.BodyYawDbg(), g_p.HeadYawDbg(), g_p.facing, (int)g_p.manualIn.back);
        }
        return true;
    }
    void input(ManualInput& in) const override {
        in.sneak = st_ == St::Crouch && PetFootRow() >= 0;   
        in.back = true;                        
        in.jump = PetFootRow() < 0;            
        if (dir_ > 0) in.right = true; else in.left = true;
    }
private:
    enum class St { Crouch, Rise };            
    int StandCol() const {                 
        int c = g_caps.petCol();           
        for (int s = 0; s < 2 && g_caps.blockAt(c, road_, deep_) < 0; ++s) c -= dir_;
        return c;
    }
    float tx_ = 0, lastX_ = 0;
    int dir_ = 0, road_ = 0, deep_ = 0, next_ = 0, ncol_ = 0;
    St st_ = St::Crouch;
    bool aimed_ = false;                       
    float t_ = 0, stT_ = 0, stuckT_ = 0, logT_ = 0;
};

} 



static bool ParseCellArg(const wchar_t* arg, int& c, int& r, int& deep) {
    deep = -1;
    int d = 0;
    int n = swscanf_s(arg, L"%d,%d,%d", &c, &r, &d);
    if (n == 3) {
        if (d != 0 && d != 1) return false;
        deep = d;
        return true;
    }
    return n == 2;
}
static Goal* DigMake(const wchar_t* arg) {
    if (!arg[0]) return new DigGoal(false, 0, 0, "dig", -1);  
    int c = 0, r = 0, d = -1;
    if (!ParseCellArg(arg, c, r, d)) return nullptr;
    return new DigGoal(true, c, r, "dig", d);
}
static Goal* PlaceMake(const wchar_t* arg) {
    if (!arg[0]) return new PlaceGoal(false, 0, 0, "place", -1);   
    int c = 0, r = 0, d = -1;
    if (!ParseCellArg(arg, c, r, d)) return nullptr;
    return new PlaceGoal(true, c, r, "place", d);
}
static Goal* ScaffoldMake(const wchar_t* arg) {
    if (!arg[0]) return nullptr;
    if (_wtoi(arg) == 0 && arg[0] != L'0') return nullptr;
    return new ScaffoldGoal(arg);
}
PET_SKILL(dig,   "dig",   "挖掉方块（空=面前一格；列,行[,带0前景/1背景]）", "[列,行[,带]]", "build", DigMake)
PET_SKILL(place, "place", "放置手中方块（空=面前一格；列,行[,带0前景/1背景]）", "[列,行[,带]]", "build", PlaceMake)
PET_SKILL(scaffold, "scaffold", "MC 蹲起搭路：朝目标一路跳着铺方块路过去", "<像素x>", "build", ScaffoldMake)
