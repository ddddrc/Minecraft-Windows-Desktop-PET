


#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <string>
#include "skill.h"
#include "skills_common.h"
#include "log.h"

namespace {




int ParseBandToken(const std::wstring& raw) {
    size_t a = raw.find_first_not_of(L" \t,，");
    if (a == std::wstring::npos) return -1;
    size_t b = raw.find_last_not_of(L" \t,，");
    std::wstring s = raw.substr(a, b - a + 1);
    if (s == L"0" || _wcsicmp(s.c_str(), L"front") == 0 || _wcsicmp(s.c_str(), L"fg") == 0 ||
        s == L"前" || s == L"前景" || s == L"屏幕" || s == L"屏幕侧") return 0;
    if (s == L"1" || _wcsicmp(s.c_str(), L"back") == 0 || _wcsicmp(s.c_str(), L"bg") == 0 ||
        s == L"后" || s == L"背景" || s == L"壁纸" || s == L"壁纸侧") return 1;
    return -1;
}

bool InBandZ(int band) { return band == 1 ? g_p.z >= 1.35f : g_p.z <= 0.65f; }


class WalkToXGoal : public Goal {
public:
    WalkToXGoal(float tx, float tol, float to, int band = -1) : tx_(tx), tol_(tol), to_(to), bandOpt_(band) {}
    const char* name() const override { return "walk_to_x"; }
    void start() override {
        t_ = 0; zdir_ = 0; sw_.reset();
        band_ = bandOpt_ >= 0 ? bandOpt_ : PetDeep();          
        Glog("[walk] tx=%.0f band=%d z=%.2f\n", (double)tx_, band_, (double)g_p.z);
    }
    bool tick(float dt) override {
        t_ += dt;
        if (t_ > to_) return false;                            
        float d = tx_ - g_p.x;
        bool inBand = PetDeep() == band_;
        if (std::fabs(d) <= tol_ && !sw_.busy() && inBand) return false;   
        zdir_ = 0;
        
        if (!inBand && sw_.st == SmartWalk::Go) zdir_ = band_ == 1 ? 1 : -1;
        if (std::fabs(d) <= tol_) {
            
            sw_.tick(dt, inBand ? (d > 0 ? 1 : -1) : 0, band_);
            return true;
        }
        walkDir_ = d > 0 ? 1 : -1;
        sw_.tick(dt, walkDir_, band_);                         
        return true;
    }
    void input(ManualInput& in) const override {
        sw_.input(in);
        if (zdir_ > 0 && sw_.st == SmartWalk::Go) in.moveIn = true;
        else if (zdir_ < 0 && sw_.st == SmartWalk::Go) in.moveOut = true;
    }
private:
    float tx_, tol_, to_, t_ = 0;
    int walkDir_ = 0, band_ = 0, bandOpt_ = -1, zdir_ = 0;
    SmartWalk sw_;
};


class FollowGoal : public Goal {
public:
    explicit FollowGoal(float dur) : dur_(dur) {}
    const char* name() const override { return "follow"; }
    void start() override { t_ = 0; }
    bool tick(float dt) override {
        t_ += dt;
        POINT c;
        if (!GetCursorPos(&c)) return false;
        float d = (float)c.x - g_p.x;
        walkDir_ = 0;
        if (std::fabs(d) > 36.0f) walkDir_ = d > 0 ? 1 : -1;   
        return t_ < dur_;
    }
    void input(ManualInput& in) const override {
        if (walkDir_ > 0) in.right = true; else if (walkDir_ < 0) in.left = true;
    }
private:
    float dur_, t_ = 0;
    int walkDir_ = 0;
};


class JumpGoal : public Goal {
public:
    const char* name() const override { return "jump"; }
    void start() override { t_ = 0; }
    bool tick(float dt) override {
        t_ += dt;
        return t_ < 0.5f;    
    }
    void input(ManualInput& in) const override { in.jump = true; }
private:
    float t_ = 0;
};


class JumpOnGoal : public Goal {
public:
    JumpOnGoal(int col, bool hasRow, int row, int deepOpt = -1)
        : col_(col), row_(row), hasRow_(hasRow), deepOpt_(deepOpt) {}
    const char* name() const override { return "jump_on"; }
    void start() override {
        t_ = 0; tryBandT_ = 0;
        deep_ = deepOpt_ >= 0 ? deepOpt_ : PetDeep();   
        st_ = (InBandZ(deep_) ? St::Walk : St::Band);
        if (!hasRow_) {                       
            row_ = -1;
            for (int r = 24; r >= 0; --r)
                if (g_caps.blockAt(col_, r, deep_) >= 0) { row_ = r; break; }
            if (row_ < 0) {
                Glog("[jump_on] col=%d no block\n", col_);
                BrainSay(L"那里没有方块呀"); fail_ = true; return;
            }
        }
        topY_ = BlockTopY(row_);
        float rise = g_p.y - topY_;           
        if (rise > 1.30f * PetBS() || rise < -0.5f * PetBS()) {   
            Glog("[jump_on] unreachable rise=%.1fpx\n", rise);
            BrainSay(L"太高了，我跳不上去…"); fail_ = true; return;
        }
        Glog("[jump_on] col=%d row=%d deep=%d topY=%.1f\n", col_, row_, deep_, topY_);
    }
    bool tick(float dt) override {
        if (fail_) return false;
        t_ += dt;
        switch (st_) {
        case St::Band: {                      
            if (InBandZ(deep_)) { st_ = St::Walk; t_ = 0; break; }
            if (t_ > 6.0f || (tryBandT_ += dt) > 1.2f) {
                Glog("[jump_on] band blocked deep=%d z=%.2f\n", deep_, (double)g_p.z);
                BrainSay(L"那边被挡住了…"); fail_ = true; return false;
            }
            return true; }
        case St::Walk: {                      
            tryBandT_ = 0;
            if (OnTop()) return false;        
            float d = CenterX() - g_p.x;
            if (std::fabs(d) <= PetBS() * 0.95f) { st_ = St::Jump; t_ = 0; break; }   
            walkDir_ = d > 0 ? 1 : -1;
            if (t_ > 10.0f) { BrainSay(L"走不过去…"); return false; }
            break; }
        case St::Jump: {                      
            if (OnTop()) { Glog("[jump_on] landed col=%d t=%.2f\n", col_, t_); return false; }
            if (g_p.onGround && t_ > 2.0f) {  
                if (++tries_ >= 2) { BrainSay(L"跳不上去…"); return false; }
                st_ = St::Walk; t_ = 0; break;
            }
            if (t_ > 8.0f) { BrainSay(L"跳不上去…"); return false; }
            break; }
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (st_ == St::Band) {
            if (!InBandZ(deep_)) { if (deep_ == 1) in.moveIn = true; else in.moveOut = true; }
        } else if (st_ == St::Walk) {
            if (walkDir_ > 0) in.right = true; else in.left = true;
        } else if (st_ == St::Jump) {
            in.jump = true;                   
            if (CenterX() > g_p.x) in.right = true; else if (CenterX() < g_p.x) in.left = true;
        }
    }
private:
    enum class St { Band, Walk, Jump };
    float CenterX() const { return BlockX0(col_) + PetBS() * 0.5f; }
    bool OnTop() const {
        return g_p.onGround && std::fabs(g_p.y - topY_) < 4.0f &&
               std::fabs(g_p.x - CenterX()) < PetBS() * 0.8f;
    }
    St st_ = St::Walk;
    int col_, row_, deep_ = 0, deepOpt_ = -1;
    bool hasRow_, fail_ = false;
    float topY_ = 0, t_ = 0, tryBandT_ = 0;
    int walkDir_ = 0, tries_ = 0;
};



class PatrolGoal : public Goal {
public:
    explicit PatrolGoal(int laps) : laps_(laps) {}
    const char* name() const override { return "patrol"; }
    void start() override {
        t_ = 0; done_ = 0;
        dir_ = (g_p.x - g_p.minX < g_p.maxX - g_p.x) ? 1 : -1;   
        Glog("[patrol] laps=%d range=[%.0f,%.0f] dir=%d\n",
             laps_, (double)g_p.minX, (double)g_p.maxX, dir_);
    }
    bool tick(float dt) override {
        t_ += dt;
        if (t_ > 40.0f) return false;
        float tx = dir_ > 0 ? g_p.maxX : g_p.minX;
        if (std::fabs(tx - g_p.x) <= 24.0f) {          
            if (++done_ >= laps_) return false;
            dir_ = -dir_;
        }
        return true;
    }
    void input(ManualInput& in) const override {
        float tx = dir_ > 0 ? g_p.maxX : g_p.minX;
        if (tx > g_p.x) in.right = true; else if (tx < g_p.x) in.left = true;
    }
private:
    int laps_, done_ = 0, dir_ = 1;
    float t_ = 0;
};





class BandGoal : public Goal {
public:
    explicit BandGoal(int band) : band_(band) {}
    const char* name() const override { return "band"; }
    void start() override {
        t_ = 0; settle_ = 0; stuckT_ = 0; lastZ_ = g_p.z;
        Glog("[band] target=%d from z=%.2f deep=%d\n", band_, (double)g_p.z, PetDeep());
    }
    bool tick(float dt) override {
        t_ += dt;
        if (InBandZ(band_)) {
            settle_ += dt;
            if (settle_ >= 0.15f) {                 
                Glog("[band] done target=%d z=%.2f deep=%d\n", band_, (double)g_p.z, PetDeep());
                return false;
            }
            return true;
        }
        settle_ = 0;
        if (std::fabs(g_p.z - lastZ_) > 0.02f) { lastZ_ = g_p.z; stuckT_ = 0; }
        else stuckT_ += dt;
        if (t_ > 6.0f || stuckT_ > 1.2f) {
            Glog("[band] blocked target=%d z=%.2f\n", band_, (double)g_p.z);
            BrainSay(L"那边被挡住了…");
            return false;
        }
        return true;
    }
    void input(ManualInput& in) const override {
        if (InBandZ(band_)) return;
        if (band_ == 1) in.moveIn = true; else in.moveOut = true;
    }
private:
    int band_ = 0;
    float t_ = 0, settle_ = 0, stuckT_ = 0, lastZ_ = 0.5f;
};

} 


static Goal* WalkMake(const wchar_t* arg) {
    if (!arg || !arg[0]) return nullptr;
    std::wstring s(arg);
    int band = -1;
    size_t sep = s.find_first_of(L", \t");
    if (sep != std::wstring::npos) {
        band = ParseBandToken(s.substr(sep + 1));   
        if (band < 0) return nullptr;
        s = s.substr(0, sep);
    }
    float tx;
    if (s.size() && _wcsicmp(s.c_str(), L"CURSOR") == 0) {
        POINT c;
        if (!GetCursorPos(&c)) return nullptr;
        tx = (float)c.x;
    } else {
        tx = (float)_wtoi(s.c_str());
        if (tx <= 0) return nullptr;
    }
    return new WalkToXGoal(tx, 24.0f, band >= 0 ? 14.0f : 10.0f, band);
}
static Goal* BandMake(const wchar_t* arg) {
    if (!arg || !arg[0]) return nullptr;
    int b = ParseBandToken(arg);
    if (b < 0) return nullptr;
    return new BandGoal(b);
}
static Goal* FollowMake(const wchar_t* arg) {
    float s = (float)_wtoi(arg);
    return new FollowGoal(s > 0.1f ? s : 8.0f);
}
static Goal* JumpMake(const wchar_t*) { return new JumpGoal(); }
static Goal* PatrolMake(const wchar_t* arg) {
    int n = _wtoi(arg);
    if (n < 1) n = 2;
    if (n > 10) n = 10;
    return new PatrolGoal(n);
}
static Goal* JumpOnMake(const wchar_t* arg) {
    if (!arg || !arg[0]) return nullptr;
    int c = 0, r = 0, d = 0;
    int n3 = swscanf_s(arg, L"%d,%d,%d", &c, &r, &d);
    if (n3 == 3) {                        
        if (d != 0 && d != 1) return nullptr;
        return new JumpOnGoal(c, true, r, d);
    }
    if (n3 == 2) {                        
        return new JumpOnGoal(c, true, r, -1);
    }
    if (swscanf_s(arg, L"%d", &c) != 1) return nullptr;   
    return new JumpOnGoal(c, false, 0, -1);
}
PET_SKILL(walk,    "walk",    "走到屏幕该处（任务栏层，可加,front|back 指定深度带）", "像素x|CURSOR[,带]", "nav", WalkMake)
PET_SKILL(band,    "band",    "切换深度带：front=前景/屏幕侧 back=背景/壁纸侧", "front|back", "nav", BandMake)
PET_SKILL(jump,    "jump",    "跳一下", "", "nav", JumpMake)
PET_SKILL(follow,  "follow",  "跟着光标走（空=8秒）", "秒", "nav", FollowMake)
PET_SKILL(jump_on, "jump_on", "跳上该列方块顶", "列[,行[,带0前景/1背景]]", "nav", JumpOnMake)
PET_SKILL(patrol,  "patrol",  "在可行走范围来回巡逻", "趟数", "nav", PatrolMake)
