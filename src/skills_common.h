
#pragma once
#include <cmath>
#include <queue>
#include <functional>
#include <cstdint>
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
    enum St { Go, Escape, Detour, Back, Demolish, Slide, Jump };
    St st = Go;
    int dir_ = 0;                
    int band_ = 0;               
    int opBand_ = -1;            
    int col_ = 0, rowFoot_ = 0;  
    int detourCol_ = -1000000;   
    int jumpFailCol_ = -1000000; 
    int jumpFromFr_ = 0, jumpAttempts_ = 0;
    bool jumpLeft_ = false;
    float jumpT_ = 0.0f;
    float z0_ = 0.5f;            
    float t_ = 0, stuckT_ = 0, stuckX_ = 0;
    int tries_ = 0;
    float swingT_ = -10.0f;      
    int demolishFail_ = 0;       
    bool busy_ = false;
    int logged_ = -1;            

    bool busy() const { return busy_; }   
    void reset() {
        st = Go; busy_ = false; t_ = stuckT_ = 0; tries_ = 0; swingT_ = -10.0f;
        jumpFailCol_ = -1000000; jumpAttempts_ = 0; jumpLeft_ = false; jumpT_ = 0.0f;
        demolishFail_ = 0; detourCol_ = -1000000; logged_ = -1;
    }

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
            
            {
                const int here = g_caps.petCol ? g_caps.petCol() : 0;
                if (ahead != jumpFailCol_ && blockedAt(ahead, fr + 1, band)
                    && !blockedAt(ahead, fr + 2, band) && !blockedAt(ahead, fr + 3, band)
                    && !blockedAt(here, fr + 3, band)) {
                    col_ = ahead; rowFoot_ = fr + 1; band_ = band; z0_ = g_p.z;
                    jumpFromFr_ = fr; jumpAttempts_ = 0; jumpLeft_ = false; jumpT_ = 0.0f;
                    st = Jump; busy_ = true;
                    Glog("[nav] jump_up col=%d fr=%d->%d band=%d\n", ahead, fr, fr + 1, band);
                    return;
                }
            }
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
        case Jump: {      
            if (dir_ == 0) { st = Go; busy_ = false; return; }
            if (!g_p.onGround) {
                jumpLeft_ = true;
                jumpT_ += dt;
                if (jumpT_ > 3.0f) { st = Go; busy_ = false; }
                return;
            }
            if (jumpLeft_) {
                const int nowFr = PetFootRow();
                if (PetDeep() == band_ && nowFr >= rowFoot_) {
                    jumpFailCol_ = -1000000;
                    st = Go; busy_ = false; stuckX_ = g_p.x; stuckT_ = 0;
                    return;
                }
                jumpLeft_ = false;
                if (++jumpAttempts_ >= 2) {
                    jumpFailCol_ = col_;
                    st = Go; busy_ = false;
                }
                return;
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
        case Jump:
            in.jump = true;
            if (dir_ > 0) in.right = true; else if (dir_ < 0) in.left = true;
            break;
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








struct NavPath {
    struct Way { int col = 0; int band = 0; int fr = -1; };   
    enum class Mode { None, ToX, Operate };

    static constexpr int kMaxRow = 30;
    static constexpr int kFrLevels = kMaxRow + 2;   
    static constexpr int kCacheRows = kMaxRow + 4;  

    Mode mode_ = Mode::None;
    float tx_ = 0.0f, tol_ = 24.0f;
    int wantBand_ = 0;
    int opCol_ = 0, opRow_ = 0, opBand_ = 0;

    int cMin_ = 0, cMax_ = 0, cols_ = 0;
    std::vector<uint8_t> solid_;
    std::vector<std::vector<int>> floors_;
    std::vector<Way> path_;
    size_t idx_ = 0;
    bool planned_ = false, done_ = false, fail_ = false, fallback_ = false;
    int attempts_ = 0;
    std::vector<uint64_t> banned_;

    ManualInput in_{};
    int airMode_ = 0;   
    int airCol_ = 0;
    bool jumpLatch_ = false;
    int jumpTries_ = 0;
    float t_ = 0.0f, stuckT_ = 0.0f;
    float lastX_ = 0.0f, lastY_ = 0.0f, lastZ_ = 0.0f;
    bool haveLast_ = false;

    void ResetExec() {
        in_ = ManualInput{};
        planned_ = false; done_ = false; fail_ = false; fallback_ = false;
        path_.clear(); idx_ = 0;
        airMode_ = 0; airCol_ = 0; jumpLatch_ = false; jumpTries_ = 0;
        t_ = 0.0f; stuckT_ = 0.0f; haveLast_ = false;
    }

    void BeginToX(float txPx, float tolPx, int wantBand) {
        ResetExec();
        mode_ = Mode::ToX;
        tx_ = txPx; tol_ = tolPx; wantBand_ = wantBand;
        attempts_ = 0; banned_.clear();
    }

    void BeginOperate(int col, int row, int deep) {
        ResetExec();
        mode_ = Mode::Operate;
        opCol_ = col; opRow_ = row; opBand_ = deep;
        attempts_ = 0; banned_.clear();
    }

    bool Done() const { return done_; }
    bool Failed() const { return fail_; }

    void Input(ManualInput& in) const {
        in.left = in_.left; in.right = in_.right; in.jump = in_.jump;
        in.moveIn = in_.moveIn; in.moveOut = in_.moveOut; in.sneak = false;
    }

    
    float AlignTolPx() const { return std::max(4.0f, 0.13f * PetBS()); }
    float BandCenterZ(int band) const { return band ? 1.5f : 0.5f; }
    float CenterPx(int col) const { return g_worldOx + ((float)col + 0.5f) * PetBS(); }
    int CurColRaw() const {
        const float bs = std::max(1e-3f, PetBS());
        return (int)std::floor((g_p.x - g_worldOx) / bs);
    }
    bool ColIn(int c) const { return c >= cMin_ && c <= cMax_; }
    size_t SolidIdx(int ci, int band, int row) const {
        return ((size_t)ci * 2u + (size_t)band) * (size_t)kCacheRows + (size_t)row;
    }
    bool SolidAt(int col, int row, int band) const {
        if (row < 0) return true;
        if (row >= kCacheRows || !ColIn(col)) return false;
        return solid_[SolidIdx(col - cMin_, band, row)] != 0;
    }
    bool Standable(int col, int band, int fr) const {
        if (!ColIn(col) || band < 0 || band > 1 || fr < -1 || fr > kMaxRow) return false;
        if (fr < 0) return !SolidAt(col, 0, band) && !SolidAt(col, 1, band);
        return SolidAt(col, fr, band) && !SolidAt(col, fr + 1, band) && !SolidAt(col, fr + 2, band);
    }
    int StateId(int col, int band, int fr) const {
        return (((col - cMin_) * 2 + band) * kFrLevels) + (fr + 1);
    }
    int StateIdWay(const Way& w) const {
        if (!ColIn(w.col) || w.band < 0 || w.band > 1 || w.fr < -1 || w.fr > kMaxRow) return -1;
        return StateId(w.col, w.band, w.fr);
    }
    Way DecodeState(int id) const {
        const int lv = id % kFrLevels;
        int t = id / kFrLevels;
        const int band = t & 1;
        const int ci = t >> 1;
        return Way{ cMin_ + ci, band, lv - 1 };
    }

    void BuildGrid(int seedCol) {
        const float bs = std::max(1e-3f, PetBS());
        int cmin = seedCol - 40, cmax = seedCol + 40;
        if (g_workRC.right > g_workRC.left + 20) {
            int l = (int)std::floor(((float)g_workRC.left + 14.0f - g_worldOx) / bs) - 2;
            int r = (int)std::floor(((float)g_workRC.right - 14.0f - g_worldOx) / bs) + 2;
            if (r > l) {
                cmin = std::max(l, seedCol - 180);
                cmax = std::min(r, seedCol + 180);
            }
        }
        cmin = std::min(cmin, seedCol);
        cmax = std::max(cmax, seedCol);
        cMin_ = cmin; cMax_ = cmax; cols_ = cmax - cmin + 1;
        solid_.assign((size_t)cols_ * 2u * (size_t)kCacheRows, 0);
        for (int ci = 0; ci < cols_; ++ci) {
            const int col = cMin_ + ci;
            for (int band = 0; band < 2; ++band) {
                for (int row = 0; row < kCacheRows; ++row) {
                    bool sol = false;
                    const int id = g_caps.blockAt ? g_caps.blockAt(col, row, band) : -1;
                    if (id >= 0) {
                        const mc::BlockProps* bp = mc::BlockById(id);
                        if (!(bp && bp->noCollision)) sol = true;   
                    }
                    solid_[SolidIdx(ci, band, row)] = sol ? 1 : 0;
                }
            }
        }
        floors_.assign((size_t)cols_ * 2u, {});
        for (int ci = 0; ci < cols_; ++ci) {
            const int col = cMin_ + ci;
            for (int band = 0; band < 2; ++band) {
                std::vector<int>& fl = floors_[(size_t)ci * 2u + (size_t)band];
                if (Standable(col, band, -1)) fl.push_back(-1);
                for (int r = 0; r <= kMaxRow; ++r)
                    if (Standable(col, band, r)) fl.push_back(r);
            }
        }
    }

    bool FindStartWay(Way& out) const {
        const float bs = std::max(1e-3f, PetBS());
        const int band = PetDeep();
        const int curCol = CurColRaw();
        const int curFr = PetFootRow();
        const float footH = g_worldGround - g_p.y;
        float bestScore = 1e18f;
        bool found = false;
        Way best{};
        for (int dc = -2; dc <= 2; ++dc) {
            const int c = curCol + dc;
            if (!ColIn(c)) continue;
            for (int df = -1; df <= 1; ++df) {
                const int fr = curFr + df;
                if (!Standable(c, band, fr)) continue;
                const float expFoot = ((float)fr + 1.0f) * bs;
                if (std::fabs(expFoot - footH) > 0.8f * bs) continue;
                const float score = std::fabs(expFoot - footH) / bs
                                  + std::fabs(CenterPx(c) - g_p.x) / bs * 0.35f
                                  + (float)std::abs(dc) * 0.1f;
                if (score < bestScore) { bestScore = score; best = Way{ c, band, fr }; found = true; }
            }
        }
        if (!found) {
            
            for (int dc = -2; dc <= 2; ++dc) {
                const int c = curCol + dc;
                if (!ColIn(c)) continue;
                for (int fr : floors_[(size_t)(c - cMin_) * 2u + (size_t)band]) {
                    const float expFoot = ((float)fr + 1.0f) * bs;
                    if (std::fabs(expFoot - footH) > 1.2f * bs) continue;
                    const float score = std::fabs(expFoot - footH) / bs
                                      + std::fabs(CenterPx(c) - g_p.x) / bs * 0.35f
                                      + (float)std::abs(dc) * 0.1f;
                    if (score < bestScore) { bestScore = score; best = Way{ c, band, fr }; found = true; }
                }
            }
        }
        if (found) out = best;
        return found;
    }

    bool CanOperateFrom(const Way& s) const {
        const float sx = (float)s.col + 0.5f;
        const float sHoriz = std::fabs(sx - ((float)opCol_ + 0.5f));
        if (sHoriz < 0.95f) return false;   
        if (sHoriz > 1.55f) return false;   
        const float footH = (float)s.fr + 1.0f;
        const float sy = footH + 1.62f;
        const float sz = (s.band == 1) ? 1.5f : 0.5f;
        const float bx0 = (float)opCol_, bx1 = (float)opCol_ + 1.0f;
        const float by0 = (float)opRow_, by1 = (float)opRow_ + 1.0f;
        const float bz0 = (float)opBand_, bz1 = (float)opBand_ + 1.0f;
        const float nx = std::min(std::max(sx, bx0), bx1);
        const float ny = std::min(std::max(sy, by0), by1);
        const float nz = std::min(std::max(sz, bz0), bz1);
        const float ddx = sx - nx, ddy = sy - ny, ddz = sz - nz;
        const double reach = g_cur ? mining::BlockInteractionRange(*g_cur) : mining::kBlockInteractionRange;
        const float lim = std::max(1.5f, (float)reach - 0.05f);   
        if (ddx * ddx + ddy * ddy + ddz * ddz >= lim * lim) return false;
        
        const bool overlapX = (sx - 0.3f) < (bx1 - 0.001f) && (sx + 0.3f) > (bx0 + 0.001f);
        const bool overlapY = footH < (by1 - 0.001f) && (footH + 1.8f) > (by0 + 0.001f);
        const bool overlapZ = (sz - 0.3f) < (bz1 - 0.001f) && (sz + 0.3f) > (bz0 + 0.001f);
        if (overlapX && overlapY && overlapZ) return false;
        return true;
    }

    bool IsGoalWay(const Way& w) const {
        if (mode_ == Mode::ToX) {
            if (w.band != wantBand_) return false;
            const float goalTol = std::max(3.0f, tol_ - AlignTolPx());
            return std::fabs(CenterPx(w.col) - tx_) <= goalTol;
        }
        if (mode_ == Mode::Operate) return CanOperateFrom(w);
        return false;
    }

    bool EdgeBanned(int fromId, int toId) const {
        if (fromId < 0 || toId < 0) return false;
        const uint64_t key = ((uint64_t)(uint32_t)fromId << 32) | (uint32_t)toId;
        for (uint64_t b : banned_) if (b == key) return true;
        return false;
    }
    void BanEdge(int fromId, int toId) {
        if (fromId < 0 || toId < 0) return;
        const uint64_t key = ((uint64_t)(uint32_t)fromId << 32) | (uint32_t)toId;
        for (uint64_t b : banned_) if (b == key) return;
        banned_.push_back(key);
        if (banned_.size() > 32) banned_.erase(banned_.begin());
    }

    bool PlanFromCurrent() {
        planned_ = true; done_ = false; fail_ = false; fallback_ = false;
        path_.clear(); idx_ = 0; airMode_ = 0; jumpLatch_ = false; jumpTries_ = 0;
        haveLast_ = false; stuckT_ = 0.0f;
        BuildGrid(CurColRaw());
        Way start{};
        if (!FindStartWay(start)) {
            Glog("[nav] pet%d no start state at col=%d band=%d fr=%d\n",
                 g_cur ? g_cur->id : 0, CurColRaw(), PetDeep(), PetFootRow());
            fail_ = true; return false;
        }
        if (IsGoalWay(start)) {
            
            path_.push_back(start); idx_ = 0; planned_ = true;
            return true;
        }
        const int total = cols_ * 2 * kFrLevels;
        const float INF = 1e30f;
        std::vector<float> dist((size_t)total, INF);
        std::vector<int> prev((size_t)total, -1);
        std::vector<uint8_t> closed((size_t)total, 0);
        using QItem = std::pair<float, int>;
        std::priority_queue<QItem, std::vector<QItem>, std::greater<QItem>> pq;
        const int sid = StateId(start.col, start.band, start.fr);
        dist[sid] = 0.0f;
        pq.push(QItem(0.0f, sid));
        int goalId = -1;
        int bestFallbackId = -1;
        float bestFx = 1e18f, bestFg = 1e18f;
        const int maxDrop = (g_cur && g_cur->gameMode == GameMode::Survival) ? 3 : 8;

        auto relax = [&](int fromId, int nc, int nb, int nfr, float cost) {
            if (!ColIn(nc) || nb < 0 || nb > 1 || nfr < -1 || nfr > kMaxRow) return;
            const int nid = StateId(nc, nb, nfr);
            if (closed[nid]) return;
            if (EdgeBanned(fromId, nid)) return;
            const float ng = dist[fromId] + cost;
            if (ng + 1e-4f < dist[nid]) {
                dist[nid] = ng;
                prev[nid] = fromId;
                pq.push(QItem(ng, nid));
            }
        };

        while (!pq.empty()) {
            const QItem top = pq.top(); pq.pop();
            const float g = top.first;
            const int id = top.second;
            if (closed[id]) continue;
            if (g > dist[id] + 1e-4f) continue;
            closed[id] = 1;
            const Way s = DecodeState(id);
            if (mode_ == Mode::ToX && s.band == wantBand_) {
                const float dxpx = std::fabs(CenterPx(s.col) - tx_);
                if (dxpx < bestFx - 0.75f || (std::fabs(dxpx - bestFx) <= 0.75f && g < bestFg)) {
                    bestFx = dxpx; bestFg = g; bestFallbackId = id;
                }
            }
            if (IsGoalWay(s)) { goalId = id; break; }

            
            for (int dc = -1; dc <= 1; dc += 2) {
                const int nc = s.col + dc;
                if (!ColIn(nc)) continue;
                
                if (s.fr + 1 <= kMaxRow && Standable(nc, s.band, s.fr + 1)
                    && !SolidAt(s.col, s.fr + 3, s.band)) {
                    relax(id, nc, s.band, s.fr + 1, 1.8f);
                }
                
                const bool entryClear = !SolidAt(nc, s.fr + 1, s.band) && !SolidAt(nc, s.fr + 2, s.band);
                if (!entryClear) continue;
                if (Standable(nc, s.band, s.fr)) {
                    relax(id, nc, s.band, s.fr, 1.0f);
                } else {
                    int landFr = -999;
                    for (int f2 : floors_[(size_t)(nc - cMin_) * 2u + (size_t)s.band]) {
                        if (f2 < s.fr && f2 > landFr) landFr = f2;
                    }
                    if (landFr >= -1) {
                        const int drop = s.fr - landFr;
                        if (drop >= 1 && drop <= maxDrop) relax(id, nc, s.band, landFr, 1.0f + 0.25f * (float)drop);
                    }
                }
            }
            
            {
                const int nb = 1 - s.band;
                const bool entryClear = !SolidAt(s.col, s.fr + 1, nb) && !SolidAt(s.col, s.fr + 2, nb);
                if (entryClear) {
                    if (Standable(s.col, nb, s.fr)) {
                        relax(id, s.col, nb, s.fr, 1.2f);
                    } else {
                        int landFr = -999;
                        for (int f2 : floors_[(size_t)(s.col - cMin_) * 2u + (size_t)nb]) {
                            if (f2 < s.fr && f2 > landFr) landFr = f2;
                        }
                        if (landFr >= -1) {
                            const int drop = s.fr - landFr;
                            if (drop >= 1 && drop <= maxDrop) relax(id, s.col, nb, landFr, 1.2f + 0.25f * (float)drop);
                        }
                    }
                }
            }
        }
        if (goalId < 0 && mode_ == Mode::ToX && bestFallbackId >= 0) {
            goalId = bestFallbackId;
            fallback_ = true;
        }
        if (goalId < 0) {
            Glog("[nav] pet%d no path mode=%d op=(%d,%d,%d) band=%d\n",
                 g_cur ? g_cur->id : 0, (int)mode_, opCol_, opRow_, opBand_, wantBand_);
            fail_ = true; return false;
        }
        std::vector<Way> rev;
        for (int cur = goalId; cur >= 0; cur = prev[cur]) {
            rev.push_back(DecodeState(cur));
            if (cur == sid) break;
        }
        if (rev.empty() || StateIdWay(rev.back()) != sid) {
            fail_ = true; return false;
        }
        path_.assign(rev.rbegin(), rev.rend());
        idx_ = 0;
        Glog("[nav] pet%d plan mode=%d start=(%d,%d,%d) goal=(%d,%d,%d) steps=%d%s\n",
             g_cur ? g_cur->id : 0, (int)mode_,
             start.col, start.band, start.fr,
             path_.back().col, path_.back().band, path_.back().fr,
             (int)path_.size() - 1, fallback_ ? " (closest)" : "");
        return true;
    }

    void RequestReplan(bool banCurrent) {
        if (banCurrent && idx_ < path_.size()) {
            int fromId = -1;
            Way cur{};
            BuildGrid(CurColRaw());
            if (FindStartWay(cur)) fromId = StateIdWay(cur);
            if (fromId < 0 && idx_ > 0) fromId = StateIdWay(path_[idx_ - 1]);
            BanEdge(fromId, StateIdWay(path_[idx_]));
        }
        planned_ = false; done_ = false; fail_ = false;
        path_.clear(); idx_ = 0; airMode_ = 0; jumpLatch_ = false; jumpTries_ = 0;
        haveLast_ = false; stuckT_ = 0.0f;
        if (++attempts_ > 6) {
            fail_ = true;
            Glog("[nav] pet%d gives up after %d replans\n", g_cur ? g_cur->id : 0, attempts_);
        }
    }

    void UpdateStuck(float dt) {
        if (!haveLast_) {
            lastX_ = g_p.x; lastY_ = g_p.y; lastZ_ = g_p.z;
            haveLast_ = true; stuckT_ = 0.0f;
            return;
        }
        const float bs = std::max(1e-3f, PetBS());
        const float moved = std::fabs(g_p.x - lastX_)
                          + std::fabs(g_p.y - lastY_) * 0.5f
                          + std::fabs(g_p.z - lastZ_) * bs * 0.5f;
        if (moved > 0.04f * bs) {
            lastX_ = g_p.x; lastY_ = g_p.y; lastZ_ = g_p.z;
            stuckT_ = 0.0f;
            return;
        }
        stuckT_ += dt;
        if (stuckT_ > 1.35f) {
            const Way tgt = (idx_ < path_.size()) ? path_[idx_] : Way{};
            Glog("[nav] pet%d stuck col=%d band=%d fr=%d target=(%d,%d,%d)\n",
                 g_cur ? g_cur->id : 0, CurColRaw(), PetDeep(), PetFootRow(),
                 tgt.col, tgt.band, tgt.fr);
            RequestReplan(true);
        }
    }

    bool Tick(float dt) {
        in_ = ManualInput{};
        if (done_ || fail_) return false;
        t_ += dt;
        if (t_ > 60.0f) {
            fail_ = true;
            Glog("[nav] pet%d timeout\n", g_cur ? g_cur->id : 0);
            return false;
        }
        if (!g_cur || !g_cur->alive || g_cur->surv.dead) { fail_ = true; return false; }
        if (g_p.sleeping || g_p.grabbed) { fail_ = true; return false; }

        
        if (g_p.layer == 1) {
            in_.jump = true; in_.moveOut = true;
            planned_ = false; airMode_ = 0; jumpLatch_ = false; haveLast_ = false;
            return true;
        }
        if (g_p.layer == 2) {
            in_.moveOut = true;
            planned_ = false; airMode_ = 0; jumpLatch_ = false; haveLast_ = false;
            return true;
        }
        if (!planned_ && !g_p.onGround) {
            
            haveLast_ = false; stuckT_ = 0.0f;
            return true;
        }
        if (!planned_) {
            if (!PlanFromCurrent()) { fail_ = true; return false; }
            if (done_) return false;
            haveLast_ = false; stuckT_ = 0.0f;
        }
        if (path_.empty()) { done_ = true; return false; }
        const float bs = std::max(1e-3f, PetBS());

        
        if (!g_p.onGround) {
            if ((airMode_ == 1 || airMode_ == 2) && idx_ < path_.size()) {
                const float dx = CenterPx(path_[idx_].col) - g_p.x;
                if (dx > 4.0f) in_.right = true;
                else if (dx < -4.0f) in_.left = true;
            }
            haveLast_ = false; stuckT_ = 0.0f;
            return true;
        }
        jumpLatch_ = false;

        
        bool aligning = false;
        while (idx_ < path_.size()) {
            const Way w = path_[idx_];
            if (!(PetDeep() == w.band && PetFootRow() == w.fr && CurColRaw() == w.col)) break;
            
            if (std::fabs(g_p.z - BandCenterZ(w.band)) > 0.32f) {
                if (BandCenterZ(w.band) > g_p.z) in_.moveIn = true; else in_.moveOut = true;
                aligning = true;
                break;
            }
            const bool final = (idx_ + 1 >= path_.size());
            const bool nextSameWalk = !final && path_[idx_ + 1].band == w.band && path_[idx_ + 1].fr == w.fr;
            const float dxc = CenterPx(w.col) - g_p.x;
            if ((final || !nextSameWalk) && std::fabs(dxc) > AlignTolPx()) {
                if (dxc > 0.0f) in_.right = true; else in_.left = true;
                aligning = true;
                break;
            }
            ++idx_;
            jumpTries_ = 0; airMode_ = 0; jumpLatch_ = false;
        }
        if (idx_ >= path_.size()) {
            done_ = true; in_ = ManualInput{}; return false;
        }
        if (aligning) {
            UpdateStuck(dt);
            if (!planned_ || fail_) return !fail_;
            return true;
        }

        
        const Way w = path_[idx_];
        const int ab = PetDeep();
        const int afr = PetFootRow();
        const int ac = CurColRaw();
        if (w.band == ab && std::fabs(g_p.z - BandCenterZ(ab)) > 0.32f) {
            if (BandCenterZ(ab) > g_p.z) in_.moveIn = true; else in_.moveOut = true;
            UpdateStuck(dt);
            return !fail_;
        }
        if (w.band != ab) {
            if (w.band == 1) in_.moveIn = true; else in_.moveOut = true;
            airMode_ = 2; airCol_ = w.col;   
            
            const float dx = CenterPx(w.col) - g_p.x;
            if (ac != w.col && std::fabs(dx) > AlignTolPx()) {
                if (dx > 0.0f) in_.right = true; else in_.left = true;
            }
        } else if (w.fr > afr) {
            
            const float dx = CenterPx(w.col) - g_p.x;
            if (std::fabs(dx) > 0.95f * bs) {
                if (dx > 0.0f) in_.right = true; else in_.left = true;
                airMode_ = 0;
            } else {
                if (jumpTries_ >= 2) {
                    Glog("[nav] pet%d jump failed to (%d,%d,%d), reroute\n",
                         g_cur ? g_cur->id : 0, w.col, w.band, w.fr);
                    RequestReplan(true);
                    return !fail_;
                }
                in_.jump = true;
                if (dx > 0.0f) in_.right = true; else if (dx < 0.0f) in_.left = true;
                jumpLatch_ = true;
                ++jumpTries_;
                airMode_ = 1; airCol_ = w.col;
            }
        } else if (w.fr < afr) {
            
            const float dx = CenterPx(w.col) - g_p.x;
            if (std::fabs(dx) > 4.0f) {
                if (dx > 0.0f) in_.right = true; else in_.left = true;
            }
            airMode_ = 2; airCol_ = w.col;
        } else {
            
            const float dx = CenterPx(w.col) - g_p.x;
            if (dx > 4.0f) in_.right = true;
            else if (dx < -4.0f) in_.left = true;
            airMode_ = 0;
        }
        UpdateStuck(dt);
        return !fail_;
    }

    
    bool tick(float dt) { return Tick(dt); }
    void input(ManualInput& in) const { Input(in); }
};
