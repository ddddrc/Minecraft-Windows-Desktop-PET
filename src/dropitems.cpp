


#include "dropitems.h"
#include "globals.h"
#include "mining.h"
#include "particles.h"
#include "lighting.h"
#include "sound.h"
#include "log.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

constexpr float kItemSize = 0.25f;
constexpr float kItemHalf = 0.125f;
constexpr float kItemHeight = 0.25f;
constexpr int kPickupDefault = 10;
constexpr int kPickupThrown = 40;
constexpr int kLifetimeTicks = 6000;
constexpr int kMaxEntities = 512;

struct DroppedStack {
    int item = -1;
    int count = 0;
    float x = 0, y = 0, z = 0;
    float prevX = 0, prevY = 0, prevZ = 0;
    float vx = 0, vy = 0, vz = 0;
    float bobPhase = 0.0f;
    int age = 0;
    int pickupDelay = 0;
    int tickCount = 0;
    int serial = 0;
    bool onGround = false;
    bool removed = false;
};

struct PickupTrail {
    int item = -1;
    int stackParts = 1;
    int seed = 0;
    float startX = 0, startY = 0, startZ = 0;
    float ageTicks = 0.0f;
    float bobPhase = 0.0f;
    float targetX = 0, targetY = 0, targetZ = 0;
    float prevTargetX = 0, prevTargetY = 0, prevTargetZ = 0;
    int petSlot = 0;
    int life = 0;
};

struct ItemWorld {
    std::vector<DroppedStack> stacks;
    std::vector<PickupTrail> trails;
    int nextSerial = 1;
    double tickAcc = 0.0;
    float alpha = 0.0f;
    std::mutex requestMutex;
    std::vector<int> dropRequests;
};

ItemWorld& World() {
    static ItemWorld w;
    return w;
}

inline float BlockSize() { return BLOCK_PX * g_scale; }
inline float OxInBlocks() { return g_worldOx / BlockSize(); }
inline float Uniform(float a, float b) { return a + (b - a) * Pr01(); }

bool IsValidItemId(int id) {
    return id >= 0 && mc::ItemById(id) != nullptr;
}

int StackLimit(int id) {
    if (id == 132) return 1;
    return mc::MaxStackSize(id);
}


int RenderCountForAmount(int count) {
    if (count <= 1) return 1;
    if (count <= 16) return 2;
    if (count <= 32) return 3;
    if (count <= 48) return 4;
    return 5;
}

bool PetAimPoint(int petSlot, float bs, float& tx, float& ty, float& tz) {
    if (petSlot < 0 || petSlot >= PET_MAX) return false;
    const Pet& pt = g_pets[petSlot];
    if (!pt.alive) return false;
    const float eye = pt.p.manualIn.sneak ? 1.27f : 1.62f;
    const float feet = (g_worldGround - pt.p.y) / bs;
    tx = pt.p.x / bs;
    ty = feet + eye * 0.5f;
    tz = pt.p.z;
    return true;
}


struct LegacyLcg {
    uint64_t seed = 0;
    explicit LegacyLcg(long long s) {
        seed = ((uint64_t)s ^ 0x5DEECE66DULL) & ((1ULL << 48) - 1);
    }
    int Bits(int n) {
        seed = (seed * 0x5DEECE66DULL + 0xBULL) & ((1ULL << 48) - 1);
        return (int)(seed >> (48 - n));
    }
    float Float01() { return (float)(Bits(24) / 16777216.0); }
};

DroppedStack* SpawnItemStack(int item, int count, float x, float y, float z,
                             float vx, float vy, float vz, int pickupDelay) {
    if (!IsValidItemId(item) || count <= 0) return nullptr;
    ItemWorld& w = World();
    if ((int)w.stacks.size() >= kMaxEntities) w.stacks.erase(w.stacks.begin());
    DroppedStack e;
    e.item = item;
    e.count = count;
    e.x = e.prevX = x;
    e.y = e.prevY = y;
    e.z = e.prevZ = z;
    e.vx = vx;
    e.vy = vy;
    e.vz = vz;
    e.pickupDelay = pickupDelay;
    e.bobPhase = Pr01() * 3.14159265f * 2.0f;
    e.serial = w.nextSerial++;
    w.stacks.push_back(e);
    return &w.stacks.back();
}


bool AbsorbItem(Pet& pt, int item, int& count) {
    if (count <= 0 || item < 0) return false;
    if (pt.gameMode == GameMode::Survival) {
        const int original = count;
        ItemStack st = MakeItemStack(item, original, 0);
        if (st.isEmpty()) return false;
        const int overflow = original - st.count;
        InvAddItem(pt, st);
        const int left = (st.isEmpty() ? 0 : st.count) + overflow;
        count = left;
        return left < original;
    }

    const int limit = StackLimit(item);
    int previous = count;
    bool changed = false;
    do {
        previous = count;
        int slot = -1;
        auto roomy = [&](int i) -> bool {
            if (pt.hotbarInv[i] != item) return false;
            const int c = (pt.hotbarCount[i] > 0) ? pt.hotbarCount[i] : 1;
            return limit > 1 && c < limit;
        };
        if (roomy(pt.hotbarSel)) slot = pt.hotbarSel;
        if (slot < 0) {
            for (int i = 0; i < 9; ++i) if (roomy(i)) { slot = i; break; }
        }
        if (slot < 0) {
            for (int i = 0; i < 9; ++i) if (pt.hotbarInv[i] < 0) { slot = i; break; }
        }
        if (slot < 0) break;
        if (pt.hotbarInv[slot] < 0) {
            pt.inv.slots[slot].clear();
            pt.inv.slots[slot].item = item;
        }
        const int cur = (pt.hotbarCount[slot] > 0) ? pt.hotbarCount[slot] : 1;
        const int room = limit - cur;
        if (room <= 0) break;
        const int add = std::min(count, room);
        count -= add;
        pt.hotbarCount[slot] = cur + add;
        changed = true;
    } while (count > 0 && count < previous);
    if (count > 0 && count == previous) {
        count = 0;   
        return true;
    }
    return changed;
}




struct SolidBox { float x0, x1, y0, y1, z0, z1; };

int GatherNearbyBoxes(float x, float y, float z, float vy, SolidBox* out, int cap) {
    const float ox = OxInBlocks();
    const int c0 = (int)std::floor(x - kItemHalf - ox) - 1;
    const int c1 = (int)std::floor(x + kItemHalf - ox) + 1;
    const float clampVy = std::clamp(vy, -4.0f, 4.0f);
    const int r0 = (int)std::floor(std::min(y, y + clampVy)) - 1;
    const int r1 = (int)std::floor(std::max(y, y + clampVy) + kItemHeight) + 1;
    int n = 0;
    for (int c = c0; c <= c1; ++c) {
        for (int r = r0; r <= r1; ++r) {
            const long long key = CellKey(c, r);
            auto fg = g_world.find(key);
            if (fg != g_world.end() && n < cap) {
                const mc::BlockProps* bp = mc::BlockById(fg->second);
                if (!(bp && bp->noCollision))   
                    out[n++] = SolidBox{ ox + c, ox + c + 1.0f, (float)r, (float)r + 1.0f, 0.0f, 1.0f };
            }
            auto bg = g_worldBg.find(key);
            if (bg != g_worldBg.end() && n < cap) {
                const mc::BlockProps* bp = mc::BlockById(bg->second);
                if (!(bp && bp->noCollision))
                    out[n++] = SolidBox{ ox + c, ox + c + 1.0f, (float)r, (float)r + 1.0f, 1.0f, 2.0f };
            }
        }
    }
    return n;
}

float FrictionBelow(const DroppedStack& e) {
    const float bs = BlockSize();
    const float ox = g_worldOx / bs;
    const int col = (int)std::floor(e.x - ox);
    const int row = (int)std::floor(e.y - 0.001f);
    const long long key = CellKey(col, row);
    const auto& world = (e.z >= 1.0f) ? g_worldBg : g_world;
    auto it = world.find(key);
    if (it == world.end()) return 0.6f;
    if (it->second == 69) return 0.989f;
    if (it->second == 70) return 0.98f;
    return 0.6f;
}

void MoveDroppedStack(DroppedStack& e) {
    const float hw = kItemHalf;
    const float h = kItemHeight;
    const float oldX = e.x, oldY = e.y, oldZ = e.z;
    SolidBox boxes[128];
    const int nb = GatherNearbyBoxes(e.x, e.y, e.z, e.vy, boxes, 128);

    
    bool landedBelow = false;
    bool hitVertical = false;
    double ny = (double)e.y + (double)e.vy;
    if (e.vy < 0.0f) {
        double floorY = 0.0;
        for (int i = 0; i < nb; ++i) {
            const SolidBox& b = boxes[i];
            if (b.x1 > e.x - hw && b.x0 < e.x + hw && b.z1 > e.z - hw && b.z0 < e.z + hw) {
                if (b.y1 <= e.y + 1e-4f && b.y1 > floorY) floorY = b.y1;
            }
        }
        if (ny < floorY) { ny = floorY; landedBelow = true; hitVertical = true; }
    } else if (e.vy > 0.0f) {
        for (int i = 0; i < nb; ++i) {
            const SolidBox& b = boxes[i];
            if (b.x1 > e.x - hw && b.x0 < e.x + hw && b.z1 > e.z - hw && b.z0 < e.z + hw) {
                if (b.y0 >= e.y + h - 1e-4f && (double)b.y0 - h < ny) {
                    ny = (double)b.y0 - h;
                    hitVertical = true;
                }
            }
        }
    }

    
    bool hitX = false;
    double nx = (double)e.x + (double)e.vx;
    if (e.vx > 0.0f) {
        for (int i = 0; i < nb; ++i) {
            const SolidBox& b = boxes[i];
            if (b.y1 <= ny || b.y0 >= ny + h) continue;
            if (b.z1 <= e.z - hw || b.z0 >= e.z + hw) continue;
            if (b.x0 >= e.x + hw - 1e-4f && (double)b.x0 - hw < nx) {
                nx = (double)b.x0 - hw;
                hitX = true;
            }
        }
    } else if (e.vx < 0.0f) {
        for (int i = 0; i < nb; ++i) {
            const SolidBox& b = boxes[i];
            if (b.y1 <= ny || b.y0 >= ny + h) continue;
            if (b.z1 <= e.z - hw || b.z0 >= e.z + hw) continue;
            if (b.x1 <= e.x - hw + 1e-4f && (double)b.x1 + hw > nx) {
                nx = (double)b.x1 + hw;
                hitX = true;
            }
        }
    }
    const float screenBlocks = (float)GetSystemMetrics(SM_CXSCREEN) / std::max(1.0f, BlockSize());
    if (nx - hw < 0.0f) { nx = hw; hitX = true; }
    if (nx + hw > screenBlocks) { nx = screenBlocks - hw; hitX = true; }

    
    bool hitZ = false;
    double nz = (double)e.z + (double)e.vz;
    if (e.vz > 0.0f) {
        for (int i = 0; i < nb; ++i) {
            const SolidBox& b = boxes[i];
            if (b.y1 <= ny || b.y0 >= ny + h) continue;
            if (b.x1 <= nx - hw || b.x0 >= nx + hw) continue;
            if (b.z0 >= e.z + hw - 1e-4f && (double)b.z0 - hw < nz) {
                nz = (double)b.z0 - hw;
                hitZ = true;
            }
        }
    } else if (e.vz < 0.0f) {
        for (int i = 0; i < nb; ++i) {
            const SolidBox& b = boxes[i];
            if (b.y1 <= ny || b.y0 >= ny + h) continue;
            if (b.x1 <= nx - hw || b.x0 >= nx + hw) continue;
            if (b.z1 <= e.z - hw + 1e-4f && (double)b.z1 + hw > nz) {
                nz = (double)b.z1 + hw;
                hitZ = true;
            }
        }
    }
    if (nz - hw < 0.0f) { nz = hw; hitZ = true; }
    if (nz + hw > 2.0f) { nz = 2.0f - hw; hitZ = true; }

    e.x = (float)nx;
    e.y = (float)ny;
    e.z = (float)nz;
    if (hitX) e.vx = 0.0f;
    if (hitZ) e.vz = 0.0f;

    const bool hadVy = (e.vy != 0.0f);
    if (hitVertical) {
        const int colAt = (int)std::floor(oldX - OxInBlocks());
        const int rowAt = (int)std::floor(oldY - 0.2f);
        const long long key = CellKey(colAt, rowAt);
        const auto& world = (oldZ >= 1.0f) ? g_worldBg : g_world;
        auto it = world.find(key);
        const int belowId = (it == world.end()) ? -1 : it->second;
        if (belowId == 131 || belowId == 132) {
            if (e.vy < 0.0f) e.vy = -e.vy * 0.66f * 0.8f;
        } else {
            e.vy = 0.0f;
        }
    }
    if (hadVy || hitVertical) e.onGround = landedBelow;
}




bool CanMergeInto(const DroppedStack& e) {
    if (e.removed || e.count <= 0) return false;
    if (e.pickupDelay == 32767 || e.age == -32768 || e.age >= kLifetimeTicks) return false;
    return e.count < StackLimit(e.item);
}

bool PairMergeable(const DroppedStack& a, const DroppedStack& b) {
    return a.item == b.item && (b.count + a.count <= StackLimit(a.item));
}

void MergeFrom(int toIndex, int fromIndex) {
    ItemWorld& w = World();
    DroppedStack& to = w.stacks[toIndex];
    DroppedStack& from = w.stacks[fromIndex];
    const int cap = std::min(std::min(StackLimit(to.item), 64) - to.count, from.count);
    to.count += cap;
    from.count -= cap;
    to.pickupDelay = std::max(to.pickupDelay, from.pickupDelay);
    to.age = std::min(to.age, from.age);
    if (from.count <= 0) from.removed = true;
}

void TryMergePair(int aIndex, int bIndex) {
    ItemWorld& w = World();
    DroppedStack& a = w.stacks[aIndex];
    DroppedStack& b = w.stacks[bIndex];
    if (a.removed || b.removed || !PairMergeable(a, b)) return;
    if (b.count < a.count) MergeFrom(aIndex, bIndex);
    else MergeFrom(bIndex, aIndex);
}

void MergeNeighbours(int selfIndex) {
    ItemWorld& w = World();
    const DroppedStack self = w.stacks[selfIndex];
    const float x0 = self.x - (kItemHalf + 0.5f), x1 = self.x + (kItemHalf + 0.5f);
    const float y0 = self.y, y1 = self.y + kItemHeight;
    const float z0 = self.z - (kItemHalf + 0.5f), z1 = self.z + (kItemHalf + 0.5f);
    for (int j = 0; j < (int)w.stacks.size(); ++j) {
        if (j == selfIndex) continue;
        if (w.stacks[selfIndex].removed) break;
        DroppedStack& other = w.stacks[j];
        if (other.removed || !CanMergeInto(other)) continue;
        if (other.x + kItemHalf <= x0 || other.x - kItemHalf >= x1) continue;
        if (other.y + kItemHeight <= y0 || other.y >= y1) continue;
        if (other.z + kItemHalf <= z0 || other.z - kItemHalf >= z1) continue;
        TryMergePair(selfIndex, j);
    }
}

void StepDroppedStack(int index) {
    ItemWorld& w = World();
    DroppedStack& e = w.stacks[index];
    if (!IsValidItemId(e.item) || e.count <= 0) { e.removed = true; return; }

    ++e.tickCount;
    if (e.pickupDelay > 0 && e.pickupDelay != 32767) --e.pickupDelay;
    e.prevX = e.x;
    e.prevY = e.y;
    e.prevZ = e.z;
    e.vy -= 0.04f;

    const float horizontalSpeed = e.vx * e.vx + e.vz * e.vz;
    if (e.onGround && !(horizontalSpeed > 1e-5f) && ((e.tickCount + e.serial) % 4) != 0) {
        
    } else {
        MoveDroppedStack(e);
        float friction = 0.98f;
        if (e.onGround) friction = FrictionBelow(e) * 0.98f;
        e.vx *= friction;
        e.vy *= 0.98f;
        e.vz *= friction;
        if (e.onGround && e.vy < 0.0f) e.vy *= -0.5f;
    }

    const bool crossedBlock =
        (int)std::floor(e.prevX) != (int)std::floor(e.x) ||
        (int)std::floor(e.prevY) != (int)std::floor(e.y) ||
        (int)std::floor(e.prevZ) != (int)std::floor(e.z);
    const int mergePeriod = crossedBlock ? 2 : 40;
    if (e.tickCount % mergePeriod == 0 && CanMergeInto(e)) MergeNeighbours(index);

    if (e.age != -32768) ++e.age;
    if (e.age >= kLifetimeTicks) e.removed = true;
}




bool FindNearestPickupImpl(const Pet& pt, float maxHorizontalBlocks,
                           float* outScreenX, int* outBand, int* outItem, int* outCount) {
    const float bs = BlockSize();
    if (bs < 1.0f || !pt.alive) return false;
    const float px = pt.p.x / bs;
    const float feetY = (g_worldGround - pt.p.y) / bs;
    const float pz = pt.p.z;
    const ItemWorld& w = World();
    const DroppedStack* best = nullptr;
    float bestD2 = 1e30f;
    for (const auto& e : w.stacks) {
        if (e.removed || e.count <= 0 || e.pickupDelay > 0) continue;
        const float dx = e.x - px;
        if (std::fabs(dx) > maxHorizontalBlocks) continue;
        
        if (e.y > feetY + 2.25f || e.y < feetY - 1.0f) continue;
        const float dz = e.z - pz;
        const float d2 = dx * dx + dz * dz * 0.35f;
        if (d2 < bestD2) { bestD2 = d2; best = &e; }
    }
    if (!best) return false;
    if (outScreenX) *outScreenX = best->x * bs;
    if (outBand) *outBand = best->z >= 1.0f ? 1 : 0;
    if (outItem) *outItem = best->item;
    if (outCount) *outCount = best->count;
    return true;
}

void CollectPickups() {
    ItemWorld& w = World();
    const float bs = BlockSize();
    if (bs < 1.0f) return;
    for (int pi = 0; pi < PET_MAX; ++pi) {
        Pet& pt = g_pets[pi];
        if (!pt.alive) continue;
        const float px = pt.p.x / bs;
        const float py = (g_worldGround - pt.p.y) / bs;
        const float pz = pt.p.z;
        const float height = pt.p.manualIn.sneak ? 1.5f : 1.8f;
        const float ax0 = px - 0.3f - 1.0f, ax1 = px + 0.3f + 1.0f;
        const float ay0 = py - 0.5f, ay1 = py + height + 0.5f;
        const float az0 = pz - 0.3f - 1.0f, az1 = pz + 0.3f + 1.0f;

        for (int i = 0; i < (int)w.stacks.size();) {
            DroppedStack& e = w.stacks[i];
            if (e.removed || e.count <= 0) { ++i; continue; }
            if (e.x + kItemHalf <= ax0 || e.x - kItemHalf >= ax1) { ++i; continue; }
            if (e.y + kItemHeight <= ay0 || e.y >= ay1) { ++i; continue; }
            if (e.z + kItemHalf <= az0 || e.z - kItemHalf >= az1) { ++i; continue; }
            if (e.pickupDelay != 0) { ++i; continue; }

            const int originalCount = e.count;
            const int itemId = e.item;
            PickupTrail trail;
            trail.item = itemId;
            trail.stackParts = RenderCountForAmount(originalCount);
            trail.seed = itemId;
            trail.startX = e.x;
            trail.startY = e.y;
            trail.startZ = e.z;
            trail.ageTicks = (float)e.tickCount + 1.0f;
            trail.bobPhase = e.bobPhase;
            trail.petSlot = pi;
            trail.life = 0;

            bool added = AbsorbItem(pt, itemId, e.count);
            if (!added) { ++i; continue; }

            Glog("[drop] pet%d pickup id=%d org=%d left=%d\n", pt.id, itemId, originalCount, e.count);
            PetEventPush(PET_EV_PICKUP, pt.id, 0, e.x * bs, g_worldGround - e.y * bs, itemId);
            float tx, ty, tz;
            if (PetAimPoint(pi, bs, tx, ty, tz)) {
                trail.targetX = trail.prevTargetX = tx;
                trail.targetY = trail.prevTargetY = ty;
                trail.targetZ = trail.prevTargetZ = tz;
            } else {
                trail.targetX = trail.prevTargetX = trail.startX;
                trail.targetY = trail.prevTargetY = trail.startY;
                trail.targetZ = trail.prevTargetZ = trail.startZ;
            }
            w.trails.push_back(trail);
            Sound::PlayEvent("entity.item.pickup", 0.2f, (Pr01() - Pr01()) * 1.4f + 2.0f);
            if (e.count <= 0) {
                w.stacks.erase(w.stacks.begin() + i);
                continue;
            }
            ++i;
        }
    }
}

void StepTrails() {
    ItemWorld& w = World();
    for (int i = 0; i < (int)w.trails.size();) {
        PickupTrail& fx = w.trails[i];
        ++fx.life;
        if (fx.life >= 3) {
            w.trails.erase(w.trails.begin() + i);
            continue;
        }
        fx.prevTargetX = fx.targetX;
        fx.prevTargetY = fx.targetY;
        fx.prevTargetZ = fx.targetZ;
        float nx, ny, nz;
        if (PetAimPoint(fx.petSlot, BlockSize(), nx, ny, nz)) {
            fx.targetX = nx;
            fx.targetY = ny;
            fx.targetZ = nz;
        }
        ++i;
    }
}

void StepSimulationSlice() {
    ItemWorld& w = World();
    StepTrails();
    for (int i = 0; i < (int)w.stacks.size();) {
        if (w.stacks[i].removed || w.stacks[i].count <= 0) {
            w.stacks.erase(w.stacks.begin() + i);
            continue;
        }
        StepDroppedStack(i);
        if (w.stacks[i].removed || w.stacks[i].count <= 0) {
            w.stacks.erase(w.stacks.begin() + i);
            continue;
        }
        ++i;
    }
    w.stacks.erase(std::remove_if(w.stacks.begin(), w.stacks.end(),
                                  [](const DroppedStack& e) { return e.removed || e.count <= 0; }),
                   w.stacks.end());
    if (!w.stacks.empty()) CollectPickups();
}

bool DropFromSelectedSlot(int petSlot, bool wholeStack) {
    if (petSlot < 0 || petSlot >= PET_MAX) return false;
    Pet& pt = g_pets[petSlot];
    if (!pt.alive) return false;
    const int sel = std::clamp(pt.hotbarSel, 0, 8);
    ItemStack& st = pt.inv.slots[sel];
    if (st.isEmpty()) return false;
    const int itemId = st.item;
    const int dropCount = wholeStack ? st.count : 1;
    const float bs = BlockSize();
    const float eye = pt.p.manualIn.sneak ? 1.27f : 1.62f;
    const float x = pt.p.x / bs;
    const float y = (g_worldGround - pt.p.y) / bs + eye - 0.3f;
    const float z = pt.p.z;
    float vxS, vyS, vzS;
    pt.p.GetViewVec(vxS, vyS, vzS);
    const float dir = Uniform(0.0f, 6.2831853f);
    const float pow2 = 0.02f * Pr01();
    const float vx = vxS * 0.3f + std::cos(dir) * pow2;
    const float vy = -vyS * 0.3f + 0.1f + (Pr01() - Pr01()) * 0.1f;
    const float vz = vzS * 0.3f + std::sin(dir) * pow2;
    if (!SpawnItemStack(itemId, dropCount, x, y, z, vx, vy, vz, kPickupThrown)) return false;
    ShrinkStack(st, dropCount);
    Glog("[drop] pet%d drop id=%d count=%d pos=(%.2f,%.2f,%.2f)\n",
         pt.id, itemId, dropCount, x, y, z);
    return true;
}




void DrawItemCluster(Renderer& r, int item, int parts, int seed,
                     float ex, float ey, float ez, float spin, float bob,
                     float lr, float lg, float lb) {
    if (parts <= 0) return;
    const bool flat = (item >= Renderer::ITEM_BASE) || item == 133;   
    const float cs = cosf(spin), sn = sinf(spin);
    auto drawOne = [&](float dx, float dy, float dz) {
        const float bx = ex + dx, by = ey + dy, bz = ez + dz;
        if (item == 131 || item == 132) {
            r.PushWItemBed(bx, by + bob + 0.125f, bz, spin, lr, lg, lb);
        } else if (item == 133) {
            r.PushWItemBlockSprite(133, bx, by + bob + 0.3125f, bz, spin, 0.5f, lr, lg, lb);
        } else if (item >= Renderer::ITEM_BASE) {
            r.PushWItemSprite(item, bx, by + bob + 0.3125f, bz, spin, 0.5f, lr, lg, lb);
        } else {
            r.PushWItemBlock(bx, by + bob + 0.1875f, bz, spin, 0.25f, item, lr, lg, lb);
        }
    };
    if (!flat) {
        drawOne(0.0f, 0.0f, 0.0f);
        LegacyLcg rng(seed);
        for (int i = 1; i < parts; ++i) {
            const float ox = (rng.Float01() * 2.0f - 1.0f) * 0.15f;
            const float oy = (rng.Float01() * 2.0f - 1.0f) * 0.15f;
            const float oz = (rng.Float01() * 2.0f - 1.0f) * 0.15f;
            drawOne(ox * cs + oz * sn, oy, -ox * sn + oz * cs);
        }
    } else {
        const float offsetZ = 0.03125f * 1.5f;
        LegacyLcg rng(seed);
        for (int i = 0; i < parts; ++i) {
            float ox = 0.0f, oy = 0.0f;
            if (i > 0) {
                ox = (rng.Float01() * 2.0f - 1.0f) * 0.15f * 0.5f;
                oy = (rng.Float01() * 2.0f - 1.0f) * 0.15f * 0.5f;
            }
            const float oz = -(offsetZ * (float)(parts - 1) * 0.5f) + offsetZ * (float)i;
            drawOne(ox * cs + oz * sn, oy, -ox * sn + oz * cs);
        }
    }
}

}   




bool ItemEntsFindNearestPickup(const Pet& pt, float maxHorizontalBlocks,
                               float* outScreenX, int* outBand, int* outItem, int* outCount) {
    return FindNearestPickupImpl(pt, maxHorizontalBlocks, outScreenX, outBand, outItem, outCount);
}

void ItemEntsClear() {
    ItemWorld& w = World();
    w.stacks.clear();
    w.trails.clear();
    w.tickAcc = 0.0;
    w.alpha = 0.0f;
}

int ItemEntsCount() { return (int)World().stacks.size(); }

void ItemEntsSaveLines(std::vector<std::string>& out) {
    char buf[512];
    for (const auto& e : World().stacks) {
        if (e.removed || e.item < 0) continue;
        snprintf(buf, sizeof(buf),
                 "%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f,%.4f,%d,%d,%d,%d,%d",
                 e.item, e.count, e.x, e.y, e.z, e.prevX, e.prevY, e.prevZ,
                 e.vx, e.vy, e.vz, e.bobPhase, e.age, e.pickupDelay, e.tickCount, e.serial,
                 e.onGround ? 1 : 0);
        out.push_back(buf);
    }
}

void ItemEntsLoadLines(const std::vector<std::string>& lines) {
    ItemEntsClear();
    ItemWorld& w = World();
    int maxSerial = 0;
    for (const auto& line : lines) {
        if (line.empty()) continue;
        DroppedStack e;
        int ground = 0;
        int n = sscanf_s(line.c_str(), "%d,%d,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%d,%d,%d,%d,%d",
                         &e.item, &e.count, &e.x, &e.y, &e.z, &e.prevX, &e.prevY, &e.prevZ,
                         &e.vx, &e.vy, &e.vz, &e.bobPhase, &e.age, &e.pickupDelay,
                         &e.tickCount, &e.serial, &ground);
        if (n < 2 || e.item < 0 || e.count <= 0) continue;
        e.onGround = ground != 0;
        e.removed = false;
        if (e.serial > maxSerial) maxSerial = e.serial;
        if ((int)w.stacks.size() < kMaxEntities) w.stacks.push_back(e);
    }
    w.nextSerial = maxSerial + 1;
}

void RequestPetDropSlot(int petSlot) {
    ItemWorld& w = World();
    std::lock_guard<std::mutex> lock(w.requestMutex);
    w.dropRequests.push_back(petSlot);
}

void DropItemFromPet(int petId) {
    for (int i = 0; i < PET_MAX; ++i) {
        if (g_pets[i].alive && g_pets[i].id == petId) {
            DropFromSelectedSlot(i, false);
            return;
        }
    }
}

bool DropItemFromPetHand(int petSlot, bool all) {
    return DropFromSelectedSlot(petSlot, all);
}

bool DropStackFromPet(Pet& pt, int item, int count, bool thrownFromHand, bool randomly) {
    (void)thrownFromHand;
    if (item < 0 || count <= 0) return false;
    const float bs = BlockSize();
    if (bs < 1.0f) return false;
    const float eye = pt.p.manualIn.sneak ? 1.27f : 1.62f;
    const float x = pt.p.x / bs;
    const float y = (g_worldGround - pt.p.y) / bs + eye - 0.3f;
    const float z = pt.p.z;
    float vx = 0, vy = 0, vz = 0;
    if (randomly) {
        const float power = Pr01() * 0.5f;
        const float dir = Pr01() * 6.2831853f;
        vx = -std::sin(dir) * power;
        vy = 0.2f;
        vz = std::cos(dir) * power;
    } else {
        float vxS, vyS, vzS;
        pt.p.GetViewVec(vxS, vyS, vzS);
        const float dir = Uniform(0.0f, 6.2831853f);
        const float pow2 = 0.02f * Pr01();
        vx = vxS * 0.3f + std::cos(dir) * pow2;
        vy = -vyS * 0.3f + 0.1f + (Pr01() - Pr01()) * 0.1f;
        vz = vzS * 0.3f + std::sin(dir) * pow2;
    }
    if (!SpawnItemStack(item, count, x, y, z, vx, vy, vz, kPickupThrown)) return false;
    Glog("[drop] pet%d dropstack id=%d count=%d pos=(%.2f,%.2f,%.2f) random=%d\n",
         pt.id, item, count, x, y, z, randomly ? 1 : 0);
    return true;
}

void SpawnBlockLoot(int col, int row, int id, bool isBg, float explosionRadius, bool headPart) {
    const mc::BlockProps* bp = mc::BlockById(id);
    if (!bp || !bp->hasLootTable) return;
    std::vector<mining::LootDrop> drops;
    const int n = mining::EvaluateBlockLoot(bp->vanilla, headPart, false, explosionRadius, drops);
    if (n <= 0) return;
    const float bs = BlockSize();
    const float bx = g_worldOx / bs + (float)col + 0.5f;
    const float by = (float)row + 0.5f;
    const float bz = isBg ? 1.5f : 0.5f;
    for (const auto& d : drops) {
        if (d.item < 0 || d.count <= 0) continue;
        int remain = d.count;
        const int cap = std::max(1, StackLimit(d.item));
        while (remain > 0) {
            const int cnt = std::min(remain, cap);
            const float x = bx + Uniform(-0.25f, 0.25f);
            const float y = by + Uniform(-0.25f, 0.25f) - kItemHeight * 0.5f;
            const float z = bz + Uniform(-0.25f, 0.25f);
            if (!SpawnItemStack(d.item, cnt, x, y, z,
                                Uniform(-0.1f, 0.1f), 0.2f, Uniform(-0.1f, 0.1f),
                                kPickupDefault))
                break;
            Glog("[drop] loot block=%d(%s) cell=(%d,%d) %s -> item=%d count=%d%s\n",
                 id, bp->vanilla, col, row, isBg ? "bg" : "fg", d.item, cnt,
                 explosionRadius > 0.0f ? " [explosion]" : "");
            remain -= cnt;
        }
    }
}

void SpawnBlockDrop(int col, int row, int id, bool isBg, float surviveChance) {
    float radius = 0.0f;
    if (surviveChance < 1.0f) radius = surviveChance > 0.0f ? 1.0f / surviveChance : 1e9f;
    SpawnBlockLoot(col, row, id, isBg, radius, id == 132);
}

void DropStackAtCell(int col, int row, int band, int item, int count) {
    if (item < 0 || count <= 0) return;
    const float bs = BlockSize();
    if (bs < 1.0f) return;
    const float bx = g_worldOx / bs + (float)col + 0.5f;
    const float by = (float)row + 0.5f;
    const float bz = band ? 1.5f : 0.5f;
    int remain = count;
    const int cap = std::max(1, StackLimit(item));
    while (remain > 0) {
        const int cnt = std::min(remain, cap);
        const float x = bx + Uniform(-0.25f, 0.25f);
        const float y = by + Uniform(-0.25f, 0.25f) - kItemHeight * 0.5f;
        const float z = bz + Uniform(-0.25f, 0.25f);
        if (!SpawnItemStack(item, cnt, x, y, z,
                            Uniform(-0.1f, 0.1f), 0.2f, Uniform(-0.1f, 0.1f), kPickupDefault))
            break;
        Glog("[drop] container cell=(%d,%d) %s -> item=%d count=%d\n",
             col, row, band ? "bg" : "fg", item, cnt);
        remain -= cnt;
    }
}

void DropBlockItemAt(int col, int row, int band, int item, int count) {
    if (item < 0 || count <= 0) return;
    const float bs = BlockSize();
    if (bs < 1.0f) return;
    const float bx = g_worldOx / bs + (float)col + 0.5f;
    const float by = (float)row + 0.5f;
    const float bz = band ? 1.5f : 0.5f;
    int remain = count;
    const int cap = std::max(1, StackLimit(item));
    while (remain > 0) {
        const int cnt = std::min(remain, cap);
        const float x = bx + Uniform(-0.25f, 0.25f);
        const float y = by + Uniform(-0.25f, 0.25f) - kItemHeight * 0.5f;
        const float z = bz + Uniform(-0.25f, 0.25f);
        if (!SpawnItemStack(item, cnt, x, y, z,
                            Uniform(-0.1f, 0.1f), 0.2f, Uniform(-0.1f, 0.1f), kPickupDefault))
            break;
        Glog("[drop] falling-block cell=(%d,%d) %s -> item=%d count=%d\n",
             col, row, band ? "bg" : "fg", item, cnt);
        remain -= cnt;
    }
}

void DropMobLootAt(float screenFeetX, float screenFeetY, float heightPx, float bs,
                   int band, int item, int count) {
    if (item < 0 || count <= 0 || bs < 1.0f) return;
    
    const float bx = screenFeetX / bs;
    const float centerY = screenFeetY - heightPx * 0.5f;
    const float by = (g_worldGround - centerY) / bs;
    const float bz = band ? 1.5f : 0.5f;
    int remain = count;
    const int cap = std::max(1, StackLimit(item));
    while (remain > 0) {
        const int cnt = std::min(remain, cap);
        const float x = bx + Uniform(-0.25f, 0.25f);
        const float y = by + Uniform(-0.25f, 0.25f) - kItemHeight * 0.5f;
        const float z = bz + Uniform(-0.25f, 0.25f);
        if (!SpawnItemStack(item, cnt, x, y, z,
                            Uniform(-0.1f, 0.1f), 0.2f, Uniform(-0.1f, 0.1f), kPickupDefault))
            break;
        Glog("[drop] mob loot item=%d count=%d band=%d\n", item, cnt, band);
        remain -= cnt;
    }
}

void ItemEntsTick(float dt) {
    ItemWorld& w = World();
    {
        std::vector<int> pending;
        {
            std::lock_guard<std::mutex> lock(w.requestMutex);
            pending.swap(w.dropRequests);
        }
        for (int slot : pending) DropFromSelectedSlot(slot, false);
    }
    if (w.stacks.empty() && w.trails.empty()) {
        w.tickAcc = 0.0;
        w.alpha = 0.0f;
        return;
    }
    if (!(dt > 0.0f)) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;
    w.tickAcc += (double)dt;
    int steps = 0;
    while (w.tickAcc >= 0.05 && steps < 5) {
        w.tickAcc -= 0.05;
        StepSimulationSlice();
        ++steps;
    }
    if (w.tickAcc >= 0.05) w.tickAcc = 0.049;
    w.alpha = (float)(w.tickAcc / 0.05);
}

void PushItemEntsWorld(Renderer& r, float bs) {
    if (bs < 1.0f) return;
    const ItemWorld& w = World();
    const float alpha = w.alpha;
    for (const auto& e : w.stacks) {
        if (e.removed || e.count <= 0) continue;
        const float wx = e.prevX + (e.x - e.prevX) * alpha;
        const float wy = e.prevY + (e.y - e.prevY) * alpha;
        const float wz = e.prevZ + (e.z - e.prevZ) * alpha;
        const float ageTicks = (float)e.tickCount + alpha;
        const float spin = ageTicks / 20.0f + e.bobPhase;
        const float bob = std::sin(ageTicks / 10.0f + e.bobPhase) * 0.1f + 0.1f;
        float light[3] = { 1.0f, 1.0f, 1.0f };
        CellLightRGB(wx * bs, g_worldGround - wy * bs, (e.z >= 1.0f) ? 1 : 0, light);
        DrawItemCluster(r, e.item, RenderCountForAmount(e.count), e.item,
                        wx, wy, wz, spin, bob, light[0], light[1], light[2]);
    }
    for (const auto& fx : w.trails) {
        float t = ((float)fx.life + alpha) / 3.0f;
        t *= t;
        const float tx = fx.prevTargetX + (fx.targetX - fx.prevTargetX) * alpha;
        const float ty = fx.prevTargetY + (fx.targetY - fx.prevTargetY) * alpha;
        const float tz = fx.prevTargetZ + (fx.targetZ - fx.prevTargetZ) * alpha;
        const float px = fx.startX + (tx - fx.startX) * t;
        const float py = fx.startY + (ty - fx.startY) * t;
        const float pz = fx.startZ + (tz - fx.startZ) * t;
        const float spin = fx.ageTicks / 20.0f + fx.bobPhase;
        const float bob = std::sin(fx.ageTicks / 10.0f + fx.bobPhase) * 0.1f + 0.1f;
        float light[3] = { 1.0f, 1.0f, 1.0f };
        CellLightRGB(px * bs, g_worldGround - py * bs, (pz >= 1.0f) ? 1 : 0, light);
        DrawItemCluster(r, fx.item, fx.stackParts, fx.seed,
                        px, py, pz, spin, bob, light[0], light[1], light[2]);
    }
}
