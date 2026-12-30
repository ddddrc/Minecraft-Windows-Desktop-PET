
#include <cmath>
#include "globals.h"
#include "mobs.h"
#include "skills_common.h"
#include "skill.h"
#include "skills_phase0.h"
#include "log.h"

bool Phase0NearestHostile(float petX, float petY, float bs, int* typeOut, float* dxOut) {
    if (bs <= 0.01f) return false;
    float best = 1e9f;
    int type = -1;
    float bestDx = 0.0f;
    for (const Mob& mb : g_mobs) {
        if (mb.deathT > 0.0f) continue;
        if (mb.type != MOB_ZOMBIE && mb.type != MOB_CREEPER) continue;
        if (std::fabs(mb.y - petY) > 9.0f * bs) continue;   
        float dx = mb.x - petX;
        float d = std::fabs(dx);
        if (d < best) { best = d; type = mb.type; bestDx = dx; }
    }
    if (type < 0 || best > 12.0f * bs) return false;
    if (typeOut) *typeOut = type;
    if (dxOut) *dxOut = bestDx;
    return true;
}

namespace {

class FleeGoal : public Goal {
public:
    const char* name() const override { return "flee"; }
    void start() override {
        t_ = 0.0f;
        dir_ = 0;
        walk_.reset();
        int type = -1;
        float dx = 0.0f;
        if (Phase0NearestHostile(g_p.x, g_p.y, PetBS(), &type, &dx)) {
            const wchar_t* what = (type == MOB_CREEPER) ? L"苦力怕" : L"僵尸";
            BrainSay(std::wstring(L"有") + what + L"！快跑！", 2.5f);
            Glog("[phase0] pet%d flee start type=%d dist=%.1f\n", g_cur ? g_cur->id : 0, type, (double)std::fabs(dx));
        }
    }
    bool tick(float dt) override {
        t_ += dt;
        if (t_ > 8.0f) return false;
        int type = -1;
        float dx = 0.0f;
        if (!Phase0NearestHostile(g_p.x, g_p.y, PetBS(), &type, &dx)) return false;
        const float bs = PetBS();
        if (std::fabs(dx) > 14.0f * bs) return false;
        dir_ = (dx >= 0.0f) ? -1 : 1;      
        walk_.tick(dt, dir_, -1);
        return true;
    }
    void input(ManualInput& in) const override {
        if (dir_ != 0) walk_.input(in);
    }
private:
    float t_ = 0.0f;
    int dir_ = 0;
    SmartWalk walk_;
};

}   

static Goal* MakeFlee(const wchar_t*) { return new FleeGoal(); }

PET_SKILL(flee, "flee", "遇到僵尸或苦力怕立刻远离逃跑", "", "survival", MakeFlee);
