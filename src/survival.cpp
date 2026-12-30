
#include "survival.h"
#include "globals.h"
#include "registry.h"
#include "dropitems.h"
#include "mining.h"
#include "chest.h"
#include "sound.h"
#include "particles.h"
#include "log.h"
#include "mcchat.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace survival {
namespace {

struct ToneNoise {
    uint32_t state = 0x6C8E9CF5u;
    float Next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float)(state >> 8) * (1.0f / 16777216.0f);
    }
    float Tri(float centre, float spread) { return centre + (Next() - Next()) * spread; }
    float Range(float lo, float hi) { return lo + (hi - lo) * Next(); }
};

ToneNoise& Noise() {
    static ToneNoise n;
    return n;
}

const mc::ItemProps* AsFood(int itemId) {
    if (itemId < 0) return nullptr;
    const mc::ItemProps* props = mc::ItemById(itemId);
    if (!props) return nullptr;
    if (props->foodNutrition <= 0 && !props->foodAlwaysEat) return nullptr;
    return props;
}

int EatDurationTicks(const mc::ItemProps* food) {
    return (food && food->consumeTicks > 0) ? (int)food->consumeTicks : 32;
}

void FinishEating(Pet& pt) {
    State& sv = pt.surv;
    const int slot = sv.eatSlot;
    const int itemId = sv.eatItem;
    bool usable = slot >= 0 && slot < 36;
    if (usable) {
        const ItemStack& st = pt.inv.slots[slot];
        if (st.isEmpty() || st.item != itemId) usable = false;
    }
    const mc::ItemProps* food = usable ? AsFood(itemId) : nullptr;
    if (!usable || !food) {
        StopEating(pt);
        return;
    }
    ItemStack& st = pt.inv.slots[slot];

    ToneNoise& rng = Noise();
    Sound::PlayEvent("entity.generic.eat", rng.Next() < 0.5f ? 0.5f : 1.0f, rng.Tri(1.0f, 0.2f));
    Sound::PlayEvent("entity.generic.eat", 1.0f, rng.Tri(1.0f, 0.4f));

    const int gainFood = (int)food->foodNutrition;
    const float gainSat = (float)food->foodNutrition * food->foodSaturationMod * 2.0f;
    sv.food = std::clamp(sv.food + gainFood, 0, kMaxFood);
    sv.saturation = std::clamp(sv.saturation + gainSat, 0.0f, (float)sv.food);
    Sound::PlayEvent("entity.player.burp", 0.5f, rng.Range(0.9f, 1.0f));

    st.count -= 1;
    if (st.count <= 0) st.clear();
    StopEating(pt);
    Glog("[surv] eat item=%d +%dfood +%.1fsat -> food=%d sat=%.1f hp=%.1f\n",
         itemId, gainFood, (double)gainSat, sv.food, (double)sv.saturation, (double)sv.health);
}

void Die(Pet& pt, DamageCause cause);


std::wstring DeathMessageText(const Pet& pt, DamageCause cause) {
    const std::wstring who = pt.name.empty() ? L"Steve" : pt.name;
    switch (cause) {
    case DamageCause::Fall:    return who + L"从高处摔了下来";   
    case DamageCause::Starve:  return who + L"饿死了";           
    case DamageCause::Zombie:  return who + L"被僵尸杀死了";     
    case DamageCause::Creeper: return who + L"被苦力怕炸死了";   
    default:                   return who + L"死了";             
    }
}

void BroadcastDeath(Pet& pt, DamageCause cause) {
    State& sv = pt.surv;
    if (sv.dead) return;
    mcchat::PushDeath(DeathMessageText(pt, cause));
    sv.dead = true;
    sv.deathTicks = 0;
    sv.deathAnimT = 0.0f;
    sv.health = 0.0f;
    StopEating(pt);
    pt.brain.clear();
    pt.p.sleeping = false;
    pt.p.manualIn = ManualInput{};
    pt.p.vx = pt.p.vy = pt.p.vz = 0.0f;
    mining::ResetMining(pt);
    pt.grabbing = false;
    pt.pendDown = false;
    if (pt.invOpen && pt.uiKind == 3) chest::CloseAt(pt.uiChestBand, pt.uiChestCol, pt.uiChestRow);
    pt.invOpen = false;
    pt.aiUiOpen = false;
    pt.uiKind = 0;
    pt.uiChestBand = pt.uiChestCol = pt.uiChestRow = 0;
    pt.uiFurnaceBand = pt.uiFurnaceCol = pt.uiFurnaceRow = 0;
    pt.hotbarA = 0.0f;

    auto scatterSlot = [&](ItemStack& st) {
        if (st.isEmpty()) return;
        DropStackFromPet(pt, st.item, st.count, false, true);
        st.clear();
    };
    for (ItemStack& st : pt.inv.slots) scatterSlot(st);
    for (ItemStack& st : pt.inv.craft) scatterSlot(st);
    for (ItemStack& st : pt.inv.craft3) scatterSlot(st);
    scatterSlot(pt.inv.carried);
    pt.inv.result.clear();
    pt.inv.result3.clear();
    Sound::PlayEvent("entity.player.death", 1.0f, 1.0f);
    Glog("[surv] pet%d died -> drops=%d\n", pt.id, ItemEntsCount());
}

void Die(Pet& pt, DamageCause cause) { BroadcastDeath(pt, cause); }

void ProcessEatingTick(Pet& pt) {
    State& sv = pt.surv;
    if (!sv.eating) return;
    const bool stillHolding = sv.eatSlot >= 0 && sv.eatSlot < 36 && sv.eatSlot == pt.hotbarSel &&
                              pt.inv.slots[sv.eatSlot].item == sv.eatItem &&
                              pt.inv.slots[sv.eatSlot].count > 0;
    if (!stillHolding) {
        StopEating(pt);
        return;
    }
    const mc::ItemProps* food = AsFood(sv.eatItem);
    const int duration = EatDurationTicks(food);
    const int used = duration - sv.eatRemaining;
    const int wait = (int)((float)duration * 0.21875f);
    ToneNoise& rng = Noise();
    if (used > wait && (sv.eatRemaining % 4) == 0) {
        
        SpawnEatCrumbs(pt, sv.eatItem, 5);
        Sound::PlayEvent("entity.generic.eat", rng.Next() < 0.5f ? 0.5f : 1.0f, rng.Tri(1.0f, 0.2f));
    }
    --sv.eatRemaining;
    if (sv.eatRemaining <= 0) FinishEating(pt);
}

struct MeterRule {
    bool (*ready)(const Pet&);
    int period;
    void (*onDue)(Pet&);
};

bool NeedsHighFoodHeal(const Pet& pt) {
    const State& s = pt.surv;
    return s.saturation > 0.0f && s.health < kMaxHealth && s.food >= 20;
}

void SpendSaturationHeal(Pet& pt) {
    State& s = pt.surv;
    const float spent = std::min(s.saturation, 6.0f);
    Heal(pt, spent / 6.0f);
    s.exhaustion = std::min(s.exhaustion + spent, kMaxExhaustion);
}

bool NeedsSlowRegen(const Pet& pt) {
    const State& s = pt.surv;
    return s.food >= 18 && s.health < kMaxHealth;
}

void ApplySlowRegen(Pet& pt) {
    State& s = pt.surv;
    Heal(pt, 1.0f);
    s.exhaustion = std::min(s.exhaustion + 6.0f, kMaxExhaustion);
}

bool IsStarving(const Pet& pt) { return pt.surv.food <= 0; }

void ApplyStarveDamage(Pet& pt) {
    State& s = pt.surv;
    if (s.health > 1.0f) Hurt(pt, 1.0f, 0.0f, DamageCause::Starve);
}


constexpr MeterRule kMeterRules[] = {
    { NeedsHighFoodHeal, 10, SpendSaturationHeal },
    { NeedsSlowRegen, 80, ApplySlowRegen },
    { IsStarving, 80, ApplyStarveDamage },
};

void ProcessFoodMeter(Pet& pt) {
    State& sv = pt.surv;
    if (sv.exhaustion > kExhaustionDrop) {
        sv.exhaustion -= kExhaustionDrop;
        if (sv.saturation > 0.0f) sv.saturation = std::max(sv.saturation - 1.0f, 0.0f);
        else sv.food = std::max(sv.food - 1, 0);
    }
    for (const MeterRule& rule : kMeterRules) {
        if (!rule.ready(pt)) continue;
        ++sv.meterClock;
        if (sv.meterClock >= rule.period) {
            sv.meterClock = 0;
            rule.onDue(pt);
        }
        return;
    }
    sv.meterClock = 0;
}

}   

void Reset(State& s) { s = State{}; }

bool IsFoodItem(int itemId) { return AsFood(itemId) != nullptr; }

bool CanEat(const Pet& pt) {
    if (pt.gameMode == GameMode::Creative) return true;
    return pt.surv.food < kMaxFood;
}

void AddExhaustion(Pet& pt, float amount) {
    if (pt.gameMode == GameMode::Creative || pt.surv.dead) return;
    pt.surv.exhaustion = std::min(pt.surv.exhaustion + amount, kMaxExhaustion);
}

void OnJump(Pet& pt) { AddExhaustion(pt, 0.05f); }

bool StartEating(Pet& pt) {
    State& s = pt.surv;
    if (s.dead || s.eating) return false;
    if (pt.hotbarSel < 0 || pt.hotbarSel > 8) return false;
    const ItemStack& held = pt.inv.slots[pt.hotbarSel];
    if (held.isEmpty()) return false;
    const mc::ItemProps* food = AsFood(held.item);
    if (!food) return false;
    if (!food->foodAlwaysEat && !CanEat(pt)) return false;
    s.eating = true;
    s.eatSlot = pt.hotbarSel;
    s.eatItem = held.item;
    s.eatRemaining = EatDurationTicks(food);
    return true;
}

void StopEating(Pet& pt) {
    State& s = pt.surv;
    s.eating = false;
    s.eatRemaining = 0;
    s.eatSlot = -1;
    s.eatItem = -1;
}

void Heal(Pet& pt, float amount) {
    State& s = pt.surv;
    if (s.dead || amount <= 0.0f) return;
    s.health = std::min(s.health + amount, kMaxHealth);
}

namespace {

struct HurtOutcome {
    float applied = 0.0f;
    bool fullFeedback = true;
    bool ignored = false;
};

HurtOutcome ApplyInvulnerability(Pet& pt, float amount) {
    State& s = pt.surv;
    HurtOutcome out;
    out.applied = amount;
    if (s.invulnTicks > 10) {
        if (amount <= s.lastHurt) {
            out.ignored = true;
            return out;
        }
        out.applied = amount - s.lastHurt;
        s.lastHurt = amount;
        out.fullFeedback = false;
    } else {
        s.lastHurt = amount;
        s.invulnTicks = kInvulnerableTicks;
        s.hurtFlash = 0.5f;
    }
    if (out.applied <= 0.0f) out.ignored = true;
    return out;
}


bool ApplyDamage(Pet& pt, float applied, float foodExhaustion, DamageCause cause) {
    State& s = pt.surv;
    s.health -= applied;
    if (foodExhaustion > 0.0f) AddExhaustion(pt, foodExhaustion);
    if (s.health <= 0.0f) {
        s.health = 0.0f;
        Die(pt, cause);
        return true;
    }
    return false;
}

void EmitFeedback(Pet& pt, float amount, float applied, bool fullFeedback) {
    if (fullFeedback) {
        ToneNoise& rng = Noise();
        Sound::PlayEvent("entity.player.hurt", 1.0f, 1.0f + (rng.Next() - rng.Next()) * 0.2f);
    }
    Glog("[surv] hurt %.2f (apply %.2f full=%d) -> hp=%.1f\n",
         (double)amount, (double)applied, (int)fullFeedback, (double)pt.surv.health);
}

}   

bool Hurt(Pet& pt, float amount, float foodExhaustion, DamageCause cause) {
    if (pt.surv.dead || pt.gameMode == GameMode::Creative) return false;
    if (amount < 0.0f) amount = 0.0f;
    if (std::isnan(amount) || std::isinf(amount)) amount = 1000.0f;
    if (amount <= 0.0f) return false;
    if (pt.p.sleeping) {
        pt.brain.clear();
        pt.p.sleeping = false;
    }

    const HurtOutcome outcome = ApplyInvulnerability(pt, amount);
    if (outcome.ignored) return false;
    if (ApplyDamage(pt, outcome.applied, foodExhaustion, cause)) return true;
    EmitFeedback(pt, amount, outcome.applied, outcome.fullFeedback);
    return true;
}

void OnLanded(Pet& pt, float fallDist, int blockId) {
    State& s = pt.surv;
    if (s.dead || pt.gameMode == GameMode::Creative) return;
    if (fallDist <= 0.0f) return;
    const float modifier = (blockId == 131 || blockId == 132) ? 0.5f : 1.0f;
    const double power = (double)fallDist + 1.0e-6 - (double)kSafeFallDistance;
    const int dmg = (int)std::floor(power * (double)modifier * (double)kFallDamageMultiplier);
    if (dmg <= 0) {
        GlogD("[surv] fall %.2f blocks (block=%d) safe\n", (double)fallDist, blockId);
        return;
    }
    Sound::PlayEvent(dmg > 4 ? "entity.player.big_fall" : "entity.player.small_fall", 1.0f, 1.0f);
    Glog("[surv] fall %.2f blocks (block=%d) -> dmg=%d\n", (double)fallDist, blockId, dmg);
    Hurt(pt, (float)dmg, 0.0f, DamageCause::Fall);
}

void FrameUpdate(Pet& pt, float dt) {
    State& s = pt.surv;
    if (!s.dead) return;
    if (dt < 0.0f) dt = 0.0f;
    s.deathAnimT = std::min(s.deathAnimT + dt * 20.0f, (float)kDeathTicks);
}

void Tick20(Pet& pt) {
    State& s = pt.surv;
    if (s.hurtFlash > 0.0f) s.hurtFlash = std::max(0.0f, s.hurtFlash - 0.05f);
    if (s.invulnTicks > 0) --s.invulnTicks;
    if (s.dead) {
        ++s.deathTicks;
        if (s.deathTicks >= kDeathTicks) Respawn(pt);
        return;
    }

    ProcessEatingTick(pt);
    if (s.dead) return;
    ProcessFoodMeter(pt);
    
    if (pt.gameMode == GameMode::Survival && !s.dead) {
        if (pt.p.sleeping) {
            ++s.sleepTicks;
            s.sleepiness = std::max(0.0f, s.sleepiness - kSleepRecoverRate * 0.05f);
            if (s.sleepTicks >= kMinSleepTicks && s.sleepiness <= 8.0f) {
                Glog("[surv] pet%d woke naturally (sleepiness=%.1f)\n", pt.id, (double)s.sleepiness);
                pt.brain.clear();   
            }
        } else {
            s.sleepTicks = 0;
            s.sleepiness = std::min(kMaxSleepiness, s.sleepiness + kSleepAwakeRate * 0.05f);
        }
    }
}

void SetHealth(Pet& pt, float v) {
    State& s = pt.surv;
    if (s.dead) {
        if (v > 0.0f) {
            Reset(s);
            s.health = std::clamp(v, 0.0f, kMaxHealth);
        }
        return;
    }
    s.health = std::clamp(v, 0.0f, kMaxHealth);
    if (s.health <= 0.0f) Die(pt, DamageCause::Generic);
}

void SetFood(Pet& pt, int v) {
    State& s = pt.surv;
    s.food = std::clamp(v, 0, kMaxFood);
    s.saturation = std::min(s.saturation, (float)s.food);
    if (s.food <= 0) s.meterClock = 0;
}

void SetSaturation(Pet& pt, float v) {
    State& s = pt.surv;
    s.saturation = std::clamp(v, 0.0f, std::min(kMaxSaturation, (float)s.food));
}

void SetSleepiness(Pet& pt, float v) {
    pt.surv.sleepiness = std::clamp(v, 0.0f, kMaxSleepiness);
}

}   
