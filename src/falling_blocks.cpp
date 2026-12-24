
#include "falling_blocks.h"
#include "globals.h"
#include "registry.h"
#include "lighting.h"
#include "dropitems.h"
#include "sound.h"
#include "renderer.h"
#include "log.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <vector>

namespace falling {
namespace {

constexpr int kTorchId = 133;
constexpr float kGravityPerTick = 0.04f;
constexpr float kAirDrag = 0.98f;
constexpr float kTerminalFall = 1.5f;

struct Faller {
    int id = -1;
    int band = 0;
    int col = 0;
    int originRow = 0;
    float y = 0.0f;        
    float prevY = 0.0f;
    float vy = 0.0f;
    bool dead = false;
};

struct CellDelta {
    int col;
    int row;
    int band;
};

struct State {
    std::deque<Faller> fallers;   
    std::unordered_map<uint64_t, uint8_t> torchAttach;   
    std::vector<CellDelta> pending;
    bool draining = false;
    bool enabled = true;
    BreakBridge breaker = nullptr;
    float renderAlpha = 1.0f;
};

State& Sim() {
    static State s;
    return s;
}

const std::unordered_map<long long, int>& BandWorld(int band) {
    return band ? g_worldBg : g_world;
}

int CellAt(int band, int col, int row) {
    const auto& w = BandWorld(band);
    auto it = w.find(CellKey(col, row));
    return it == w.end() ? -1 : it->second;
}

bool IsSolidBlock(int id) {
    if (id < 0) return false;
    const mc::BlockProps* p = mc::BlockById(id);
    return p && !p->noCollision;
}

uint64_t TorchKey(int band, int col, int row) {
    return ((uint64_t)(band & 1) << 63) |
           ((uint64_t)(uint32_t)col << 32) |
           (uint64_t)(uint32_t)row;
}



bool AttachSupported(int col, int row, int band, int attach) {
    if (attach == 0) {
        return row == 0 || IsSolidBlock(CellAt(band, col, row - 1));
    }
    if (attach == 1) return IsSolidBlock(CellAt(band, col - 1, row));   
    if (attach == 2) return IsSolidBlock(CellAt(band, col + 1, row));   
    return false;
}


int InferAttach(int col, int row, int band) {
    if (row == 0 || IsSolidBlock(CellAt(band, col, row - 1))) return 0;
    if (IsSolidBlock(CellAt(band, col - 1, row))) return 1;
    if (IsSolidBlock(CellAt(band, col + 1, row))) return 2;
    return -1;
}

bool CheckTorchSupport(int col, int row, int band) {
    return InferAttach(col, row, band) >= 0;
}


bool HasFloorUnder(int col, int row, int band) {
    if (row <= 0) return true;
    const int below = CellAt(band, col, row - 1);
    if (below < 0) return false;
    const mc::BlockProps* p = mc::BlockById(below);
    if (p && (p->noCollision || p->replaceable)) return false;
    return true;
}

int FindLandingBottom(int col, int band, float bottomY) {
    
    
    int scanTop = (int)std::floor(bottomY + 1e-4f);
    if (scanTop < 0) scanTop = 0;
    for (int s = scanTop; s >= 0; --s) {
        const int id = CellAt(band, col, s);
        if (id < 0) continue;
        const mc::BlockProps* p = mc::BlockById(id);
        if (p && (p->noCollision || p->replaceable)) continue;
        return s + 1;
    }
    return 0;
}

void RemoveTorchUnsupported(int col, int row, int band) {
    if (CellAt(band, col, row) != kTorchId) return;
    State& S = Sim();
    S.torchAttach.erase(TorchKey(band, col, row));
    if (S.breaker && S.breaker(col, row, band != 0)) return;   
    auto& w = band ? g_worldBg : g_world;
    w.erase(CellKey(col, row));
    MarkLightDirty();
}

void QueueCell(State& S, int col, int row, int band) {
    S.pending.push_back(CellDelta{ col, row, band });
}

void StartFalling(State& S, int col, int row, int band, int id) {
    auto& w = band ? g_worldBg : g_world;
    w.erase(CellKey(col, row));
    MarkLightDirty();
    Faller f;
    f.id = id;
    f.band = band;
    f.col = col;
    f.originRow = row;
    f.y = f.prevY = (float)row;
    f.vy = 0.0f;
    S.fallers.push_back(f);
    Glog("[fall] start %s cell=(%d,%d) id=%d\n", band ? "bg" : "fg", col, row, id);
    QueueCell(S, col, row, band);
    QueueCell(S, col, row + 1, band);
}

void ProcessDelta(State& S, const CellDelta& d) {
    if (!S.enabled) return;
    const int col = d.col, row = d.row, band = d.band;
    if (row < 0) return;
    
    if (CellAt(band, col, row) != kTorchId) S.torchAttach.erase(TorchKey(band, col, row));

    
    const int torchCols[4] = { col, col, col - 1, col + 1 };
    const int torchRows[4] = { row, row + 1, row, row };
    for (int k = 0; k < 4; ++k) {
        const int tc = torchCols[k], tr = torchRows[k];
        if (CellAt(band, tc, tr) != kTorchId) continue;
        auto itAtt = S.torchAttach.find(TorchKey(band, tc, tr));
        int att = (itAtt != S.torchAttach.end()) ? (int)itAtt->second : InferAttach(tc, tr, band);
        if (att >= 0 && AttachSupported(tc, tr, band, att)) continue;
        Glog("[torch] support lost %s cell=(%d,%d) attach=%d -> pop\n",
             band ? "bg" : "fg", tc, tr, att);
        RemoveTorchUnsupported(tc, tr, band);
    }

    
    const int gravCols[2] = { col, col };
    const int gravRows[2] = { row, row + 1 };
    for (int k = 0; k < 2; ++k) {
        const int gc = gravCols[k], gr = gravRows[k];
        const int id = CellAt(band, gc, gr);
        if (id < 0 || !IsGravityBlock(id)) continue;
        if (HasFloorUnder(gc, gr, band)) continue;
        StartFalling(S, gc, gr, band, id);
    }
}

void DrainQueue(State& S) {
    if (S.draining) return;
    S.draining = true;
    while (!S.pending.empty() && S.enabled) {
        const CellDelta d = S.pending.back();
        S.pending.pop_back();
        ProcessDelta(S, d);
    }
    if (!S.enabled) S.pending.clear();
    S.draining = false;
}

void FinishFaller(State& S, Faller& f) {
    auto bandMap = [&]() -> std::unordered_map<long long, int>& {
        return f.band ? g_worldBg : g_world;
    };
    f.y = std::round(f.y);
    if (f.y < 0.0f) f.y = 0.0f;
    const int row = (int)f.y;

    
    
    int existing = CellAt(f.band, f.col, row);
    if (existing >= 0) {
        const mc::BlockProps* ep = mc::BlockById(existing);
        const bool replaceable = ep && ep->replaceable;
        if (replaceable) {
            if (S.breaker) {
                S.breaker(f.col, row, f.band != 0);
            } else {
                bandMap().erase(CellKey(f.col, row));
                MarkLightDirty();
            }
            existing = CellAt(f.band, f.col, row);
        }
        if (existing >= 0) {
            DropBlockItemAt(f.col, row, f.band, f.id, 1);
            Glog("[fall] drop blocked cell=(%d,%d) %s id=%d (occupied=%d)\n",
                 f.col, row, f.band ? "bg" : "fg", f.id, existing);
            f.dead = true;
            return;
        }
    }

    bandMap()[CellKey(f.col, row)] = f.id;
    MarkLightDirty();
    Sound::PlayBlockSound(f.id, false);
    Glog("[fall] land %s cell=(%d,%d) id=%d\n", f.band ? "bg" : "fg", f.col, row, f.id);
    f.dead = true;
    QueueCell(S, f.col, row, f.band);
    QueueCell(S, f.col, row + 1, f.band);
}

}   

void SetBreakCallback(BreakBridge fn) { Sim().breaker = fn; }

void ResetAll() {
    State& S = Sim();
    S.fallers.clear();
    S.torchAttach.clear();
    S.pending.clear();
    S.draining = false;
    S.enabled = true;
    S.renderAlpha = 1.0f;
}

bool IsGravityBlock(int id) {
    const mc::BlockProps* p = mc::BlockById(id);
    return p && p->gravity;
}

bool TorchSupported(int col, int row, int band) { return InferAttach(col, row, band) >= 0; }
bool TorchAttachSupported(int col, int row, int band, int attach) {
    return AttachSupported(col, row, band, attach);
}
int TorchAttachForPlacement(int col, int row, int band) { return InferAttach(col, row, band); }
int TorchAttachAt(int col, int row, int band) {
    const State& S = Sim();
    auto it = S.torchAttach.find(TorchKey(band, col, row));
    if (it != S.torchAttach.end()) return (int)it->second;
    const int inf = InferAttach(col, row, band);
    return inf >= 0 ? inf : 0;
}
void SetTorchAttach(int col, int row, int band, int attach) {
    State& S = Sim();
    if (attach < 0 || attach > 2) S.torchAttach.erase(TorchKey(band, col, row));
    else S.torchAttach[TorchKey(band, col, row)] = (uint8_t)attach;
}

void NotifyCellChanged(int col, int row, int band) {
    State& S = Sim();
    if (!S.enabled) return;
    QueueCell(S, col, row, band);
    if (!S.draining) DrainQueue(S);
}

void SetSimulationEnabled(bool enabled) {
    State& S = Sim();
    S.enabled = enabled;
    if (!enabled) {
        S.pending.clear();
        S.fallers.clear();
    }
}

void SetRenderAlpha(float alpha) { Sim().renderAlpha = std::clamp(alpha, 0.0f, 1.0f); }

void Tick20() {
    State& S = Sim();
    if (!S.enabled) return;
    DrainQueue(S);
    const size_t initialN = S.fallers.size();   
    for (size_t i = 0; i < initialN; ++i) {
        Faller& f = S.fallers[i];
        if (f.dead) continue;
        const mc::BlockProps* p = mc::BlockById(f.id);
        if (!p || !p->gravity) { f.dead = true; continue; }

        f.prevY = f.y;
        f.vy -= kGravityPerTick;
        f.vy *= kAirDrag;
        if (f.vy < -kTerminalFall) f.vy = -kTerminalFall;
        f.y += f.vy;

        const int landBottom = FindLandingBottom(f.col, f.band, f.y);
        if (f.y <= (float)landBottom) {
            f.y = (float)landBottom;
            FinishFaller(S, f);
            DrainQueue(S);
        }
    }
    S.fallers.erase(std::remove_if(S.fallers.begin(), S.fallers.end(),
                                   [](const Faller& f) { return f.dead; }),
                    S.fallers.end());
}

void RenderWorld(Renderer& r, float bs) {
    if (bs < 1.0f) return;
    const State& S = Sim();
    if (S.fallers.empty()) return;
    const float ox = g_worldOx / bs;
    for (const Faller& f : S.fallers) {
        if (f.dead) continue;
        const float drawY = f.prevY + (f.y - f.prevY) * S.renderAlpha;
        const float x0 = ox + (float)f.col;
        const float z0 = f.band ? 1.0f : 0.0f;
        float light[3] = { 1.0f, 1.0f, 1.0f };
        CellLightRGB((x0 + 0.5f) * bs, g_worldGround - (drawY + 0.5f) * bs, f.band, light);
        r.PushWBlock(x0, drawY, z0, x0 + 1.0f, drawY + 1.0f, z0 + 1.0f, f.id,
                     light[0], light[1], light[2], false);
    }
}

void SaveLines(std::vector<std::string>& out) {
    char buf[256];
    for (const Faller& f : Sim().fallers) {
        if (f.dead || f.id < 0) continue;
        snprintf(buf, sizeof(buf), "fb|%d|%d|%.4f|%.5f|%d|%.4f\n",
                 f.band, f.col, f.y, f.vy, f.id, f.prevY);
        out.push_back(buf);
    }
    
    for (int band = 0; band < 2; ++band) {
        const auto& w = band ? g_worldBg : g_world;
        for (const auto& kv : w) {
            if (kv.second != kTorchId) continue;
            const int col = (int)(kv.first >> 32);
            const int row = (int)(unsigned int)kv.first;
            const int att = TorchAttachAt(col, row, band);
            snprintf(buf, sizeof(buf), "ta|%d|%d|%d|%d\n", band, col, row, att);
            out.push_back(buf);
        }
    }
}

void LoadLines(const std::vector<std::string>& lines) {
    State& S = Sim();
    S.fallers.clear();
    S.torchAttach.clear();
    for (const std::string& line : lines) {
        if (line.empty()) continue;
        if (line.compare(0, 3, "ta|") == 0) {
            int band = 0, col = 0, row = 0, att = 0;
            if (sscanf_s(line.c_str(), "ta|%d|%d|%d|%d", &band, &col, &row, &att) == 4 &&
                band >= 0 && band <= 1 && att >= 0 && att <= 2) {
                S.torchAttach[TorchKey(band, col, row)] = (uint8_t)att;
            }
            continue;
        }
        if (line.compare(0, 3, "fb|") != 0) continue;
        int band = 0, col = 0, id = -1;
        float y = 0, vy = 0, prevY = 0;
        const int n = sscanf_s(line.c_str(), "fb|%d|%d|%f|%f|%d|%f",
                               &band, &col, &y, &vy, &id, &prevY);
        if (n < 6 || band < 0 || band > 1 || col < -4096 || col > 4096) continue;
        if (!IsGravityBlock(id)) continue;
        if (y < 0.0f) y = 0.0f;
        Faller f;
        f.id = id;
        f.band = band;
        f.col = col;
        f.originRow = (int)std::floor(y + 0.5f);
        f.y = y;
        f.prevY = (n >= 6 && prevY >= 0.0f) ? prevY : y;
        f.vy = std::max(vy, -kTerminalFall);
        if (S.fallers.size() < 256) S.fallers.push_back(f);
    }
    
    std::unordered_map<uint64_t, uint8_t> fixed;
    for (int band = 0; band < 2; ++band) {
        const auto& w = band ? g_worldBg : g_world;
        for (const auto& kv : w) {
            if (kv.second != kTorchId) continue;
            const int col = (int)(kv.first >> 32);
            const int row = (int)(unsigned int)kv.first;
            auto it = S.torchAttach.find(TorchKey(band, col, row));
            int att = (it != S.torchAttach.end()) ? (int)it->second : InferAttach(col, row, band);
            if (att < 0 || att > 2) att = 0;
            fixed[TorchKey(band, col, row)] = (uint8_t)att;
        }
    }
    S.torchAttach.swap(fixed);
    Glog("[fall] loaded %d falling entities, %d torches\n",
         (int)S.fallers.size(), (int)S.torchAttach.size());
}

}   
