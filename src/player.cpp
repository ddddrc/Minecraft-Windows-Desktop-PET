#include "player.h"
#include "survival.h"   
struct Pet;
extern Pet* g_cur;      
#include <windows.h>
#include <dwmapi.h>
#include <cmath>
#include <algorithm>
#include <cstdarg>
#include <cstdio>


static void Plog(const char* fmt, ...) {
    char path[MAX_PATH];
    GetTempPathA(MAX_PATH, path);
    strcat_s(path, "pet_fetch.log");
    FILE* f = nullptr;
    fopen_s(&f, path, "a");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fclose(f);
}

static const float PI = 3.14159265358979323846f;

float (*Player::s_blockQuery)(float, float, float, float) = nullptr;
bool Player::s_pinTop = false;   


static const float BLOCK_PX = 32.0f / 1.8f;


static float wrapPi(float a) {
    a = std::fmod(a + PI, 2.0f * PI);
    if (a < 0) a += 2.0f * PI;
    return a - PI;
}


constexpr int   kSwingDurationTicks = 6;
constexpr int   kSwingRestartTicks = 3;
constexpr float kSwingClockRate = 20.0f;











void Player::AimAt(float tx, float ty, float dz) {
    aimTx = tx; aimTy = ty;
    aimDz = dz;
    aimLatch = true;
    constexpr float HB_HALF = 0.3f;          
    float b = BLOCK_PX * std::max(0.1f, pixelScale);
    float dxB = (tx - x) / b;
    
    aimSide = (std::abs(dz) < 0.01f && std::abs(dxB) < HB_HALF * 0.02f) ? 0
            : (dxB > 0 ? 1 : -1);
    aimYawTarget = std::atan2(-dxB, -dz);    
                                             
}


void Player::ClearAim() {
    aimLatch = false;
}


void Player::SnapAimNow() {
    if (!aimLatch) return;
    float b = BLOCK_PX * std::max(0.1f, pixelScale);
    float eyeY = y - (sneaking ? 1.27f : 1.62f) * b;
    float dxB = (aimTx - x) / b;
    float dyB = -(aimTy - eyeY) / b;
    float depth = std::sqrt(dxB * dxB + aimDz * aimDz);
    lookPitchMC = std::clamp(-std::atan2(dyB, depth) * 180.0f / PI, -90.0f, 90.0f);
    lookPitchCur = lookPitchMC;
    if (aimSide != 0) {
        headYaw = aimYawTarget;
        if (!headOnlyAim) bodyYaw = aimYawTarget;
    }
}


void Player::SnapAimYawNow() {
    if (!aimLatch) return;
    if (aimSide != 0) {
        headYaw = aimYawTarget;
        if (!headOnlyAim) bodyYaw = aimYawTarget;
    }
}




void Player::SocialGaze(float tx, float ty, float tz) {
    gazeX = tx; gazeY = ty; gazeZ = tz;
    gazeHold = true;
    BreakIdleLook();                       
    if (!manual && st == St::Walk) { st = St::Idle; stLeft = 0.8f; }   
    if (!manual) facing = tx >= x ? 1 : -1;
}




bool Player::AimReady() const {
    if (!aimLatch) return false;
    const float limYaw = 10.0f * PI / 180.0f, limPitch = 10.0f * PI / 180.0f,
                limBody = 15.0f * PI / 180.0f;
    if (aimSide != 0) {
        if (std::abs(wrapPi(headYaw - aimYawTarget)) > limYaw) return false;
        if (std::abs(wrapPi(bodyYaw - aimYawTarget)) > limBody) return false;
    }
    return std::abs(lookPitchCur - lookPitchMC) <= limPitch;
}







void Player::GetViewVec(float& vx, float& vy, float& vz) const {
    float off = wrapPi(headYaw - bodyYaw);
    const float LIM = 50.0f * PI / 180.0f;
    if (off > LIM) off = LIM;
    if (off < -LIM) off = -LIM;
    float pit = std::clamp(lookPitchCur, -90.0f, 90.0f) * PI / 180.0f;
    float cp = std::cos(pit);
    vx = -std::sin(bodyYaw + off) * cp;
    vy =  std::sin(pit);
    vz =  std::cos(bodyYaw + off) * cp;
}




void Player::GetViewVecAt(float yawOverride, float& vx, float& vy, float& vz) const {
    float pit = std::clamp(lookPitchCur, -90.0f, 90.0f) * PI / 180.0f;
    float cp = std::cos(pit);
    vx = -std::sin(yawOverride) * cp;
    vy =  std::sin(pit);
    vz =  std::cos(yawOverride) * cp;
}

void Player::SetGround(float top, float left, float right) {
    groundY = top; minX = left; maxX = right;
    savedGroundY = top; savedMinX = left; savedMaxX = right;   
}

void Player::Teleport(float px, float py) {
    x = px; y = py; vx = 0; vy = 0; onGround = true;
    cloakPx = px; cloakPy = py;   
    depthHost = nullptr;          
    sillHost = nullptr;           
    ResetFallState();             
}


void Player::OnLand() {
    const bool hadDrop = !onGround && fallDistance > 0.0f;
    if (hadDrop) {
        justLanded = true;
        landedFall = fallDistance;
    }
    fallDistance = 0.0f;
}

void Player::StepFallDistance(float dyPx, float pxPerBlock) {
    if (dyPx > 0.0f) fallDistance += dyPx / pxPerBlock;
}

void Player::TrimFallOvershoot(float overBlocks) {
    if (overBlocks > 0.0f) fallDistance = std::max(0.0f, fallDistance - overBlocks);
}

void Player::SetBounds(float l, float t, float r) {
    boundsL = l; boundsT = t; boundsR = r;
}




struct SillCtx {
    float groundY, jumpH, px;
    float hw;                                
    float bestBottom, bl, br;
    bool found;
    HWND bestHwnd;
};

static BOOL CALLBACK SillEnumProc(HWND h, LPARAM lp) {
    SillCtx& c = *(SillCtx*)lp;
    if (!IsWindowVisible(h)) return TRUE;
    int cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) return TRUE;
    if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"PET_WINDOW") || !wcscmp(cls, L"PET_CONTROL") ||
        !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) return TRUE;
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)))) GetWindowRect(h, &r);
    float bottom = (float)r.bottom, left = (float)r.left, right = (float)r.right;
    if (right - left < 120.0f) return TRUE;              
    if (bottom >= c.groundY - 8.0f) return TRUE;         
    if (c.groundY - bottom > c.jumpH) return TRUE;       
    if (c.px < left - 20.0f || c.px > right + 20.0f) return TRUE;   
    if (bottom > c.bestBottom) {
        
        
        
        bool blocked = false;
        if (!Player::s_pinTop) {
        const float bL = c.px - 12.0f, bR = c.px + 12.0f;
        const float bT = bottom - 42.0f, bB = bottom;
        for (HWND t = GetWindow(h, GW_HWNDPREV); t; t = GetWindow(t, GW_HWNDPREV)) {
            if (!IsWindowVisible(t) || IsIconic(t)) continue;
            
            
            wchar_t tcls[64]{};
            GetClassNameW(t, tcls, 64);
            if (!wcscmp(tcls, L"PET_WINDOW") || !wcscmp(tcls, L"PET_CONTROL")) continue;
            if (GetWindowLongPtrW(t, GWL_EXSTYLE) & WS_EX_TRANSPARENT) continue;
            RECT r{};
            if (FAILED(DwmGetWindowAttribute(t, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
                GetWindowRect(t, &r);
            if ((float)r.right > bL && (float)r.left < bR &&
                (float)r.bottom > bT && (float)r.top < bB) { blocked = true; break; }
        }
        if (blocked) { Plog("[enter] win-blocked sillBottom=%.0f px=%.0f gy=%.0f\n", bottom, c.px, c.groundY); return TRUE; }
        }
        
        
        
        if (Player::s_blockQuery) {
            float clampedX = c.px;
            if (clampedX < left + 14.0f) clampedX = left + 14.0f;
            if (clampedX > right - 14.0f) clampedX = right - 14.0f;
            float sx0 = (c.px < clampedX ? c.px : clampedX) - c.hw;
            float sx1 = (c.px > clampedX ? c.px : clampedX) + c.hw;
            if (Player::s_blockQuery(sx0, c.groundY - c.jumpH, sx1, c.groundY) != FLT_MAX) {
                Plog("[enter] blk-blocked sillBottom=%.0f sweep=[%.0f,%.0f]x[%.0f,%.0f] px=%.0f gy=%.0f\n",
                     bottom, sx0, sx1, c.groundY - c.jumpH, c.groundY, c.px, c.groundY);
                return TRUE;
            }
        }
        c.bestBottom = bottom; c.bl = left; c.br = right; c.bestHwnd = h; c.found = true;
    }
    return TRUE;
}

bool Player::TryEnterWindow() {
    
    float jumpH = 1.23f * BLOCK_PX * std::max(0.1f, pixelScale);
    SillCtx c{ groundY, jumpH, x, 0.3f * BLOCK_PX * std::max(0.1f, pixelScale),
               -1e9f, 0, 0, false, nullptr };
    EnumWindows(SillEnumProc, (LPARAM)&c);
    if (!c.found) {
        Plog("[enter] no-sill px=%.0f gy=%.0f layer=%d jumpH=%.0f\n", x, groundY, layer, jumpH);
        return false;
    }
    
    
    
    if (layer == 0) { savedGroundY = groundY; savedMinX = minX; savedMaxX = maxX; }
    groundY = c.bestBottom;          
    minX = c.bl; maxX = c.br;        
    x = std::clamp(x, minX + 14.0f, maxX - 14.0f);
    layerHwnd = (void*)c.bestHwnd;   
    layerLeft = c.bl;
    topLayer = false;                
    vy = -8.4f * BLOCK_PX * std::max(0.1f, pixelScale);   
    onGround = false;
    layer = 1;
    return true;
}

bool Player::ExitWindow() {
    if (layer != 1) return false;
    
    
    
    if (s_blockQuery) {
        float bs = BLOCK_PX * std::max(0.1f, pixelScale);
        float jumpH = 1.23f * bs;
        float hw = 0.3f * bs;   
        float top = s_blockQuery(x - hw, groundY - jumpH, x + hw, savedGroundY);
        if (top < groundY - 2.0f) return false;
    }
    layer = 0;
    layerHwnd = nullptr;
    groundY = savedGroundY; minX = savedMinX; maxX = savedMaxX;
    vy = -8.4f * BLOCK_PX * std::max(0.1f, pixelScale);   
    onGround = false;
    noCatch = true;   
    return true;
}



bool Player::EnterBlock(float topY, float l, float r) {
    
    
    OnLand();
    
    
    
    groundY = topY; minX = l; maxX = r; layerLeft = l;
    layerHwnd = nullptr;
    topLayer = true;                 
    layer = 3;
    y = topY; vy = 0; onGround = true;
    return true;
}





void Player::LeaveBlock(bool leap, int col, int row) {
    if (layer != 3) return;
    
    
    
    sillHost = nullptr;           
    layer = 0;
    layerHwnd = nullptr;
    groundY = savedGroundY; minX = savedMinX; maxX = savedMaxX;
    onGround = false;
    noCatchBlockCol = col;
    noCatchBlockRow = row;
    if (leap) vy = -8.4f * BLOCK_PX * std::max(0.1f, pixelScale);
}

void Player::SyncWindowLayer(float left, float ground, float right, bool topAsGround, float dt) {
    Plog("[sync] layer=%d grabbed=%d ground=%.1f->%.1f y=%.1f\n",
         layer, (int)grabbed, groundY, ground, y);
    
    
    
    
    
    
    
    const float snap = 0.45f * BLOCK_PX * std::max(0.1f, pixelScale);
    
    
    
    if (x < left - 14.0f || x > right + 14.0f) {
        layer = 0;
        layerHwnd = nullptr;
        groundY = savedGroundY; minX = savedMinX; maxX = savedMaxX;
        onGround = false;
        hangTime = 0.0f;
        if (boundsR > boundsL)   
            x = std::clamp(x, boundsL + 14.0f, boundsR - 14.0f);
        return;
    }
    float hangoff = ground - y;           
    if (hangoff > snap) {
        groundY = ground;                 
        minX = left; maxX = right;
        layerLeft = left;                 
        if (vy > 0.0f) {
            hangTime += dt;
            if (hangTime > 0.4f) {        
                hangTime = 0.0f;
                layer = 0;
                layerHwnd = nullptr;
                groundY = savedGroundY; minX = savedMinX; maxX = savedMaxX;
                onGround = false;
            }
        }
        return;
    }
    hangTime = 0.0f;
    float dx = left - layerLeft;
    layerLeft = left;                     
    if (dx) x += dx;
    groundY = ground;
    minX = left; maxX = right;
    if (topAsGround) {
        
        if (sneaking && onGround) {
            if (x < minX) x = minX;
            if (x > maxX) x = maxX;
        }
    } else {
        
        if (x < minX + 14.0f) x = minX + 14.0f;
        if (x > maxX - 14.0f) x = maxX - 14.0f;
    }
    
    if (boundsR > boundsL)
        x = std::clamp(x, boundsL + 14.0f, boundsR - 14.0f);
}

void Player::Throw(float tvx, float tvy) {
    vx = tvx; vy = tvy;
    vz = 0;                       
    grabbed = false;
    onGround = false;   
    
    ResetFallState();
    
    
    
    if (layer == 0 || layer == 3) {
        float bs = BLOCK_PX * std::max(0.1f, pixelScale);
        float half = 0.3f * bs;
        float H = (sneaking ? 1.5f : 1.8f) * bs;
        float bestTop = 1e9f;
        for (const auto& b : collBoxes) {
            if (b.noLand) continue;
            if (x + half > b.x0 && x - half < b.x1 && y > b.topY && y - H < b.botY &&
                z + 0.3f > b.z0 && z - 0.3f < b.z1)
                bestTop = std::min(bestTop, b.topY);
        }
        if (bestTop < 1e8f) {
            y = bestTop;
            if (vy < 0.0f) vy = 0.0f;   
        }                               
    }
}

void Player::ResolveCrouchForCeiling() {
    if (layer != 0 && layer != 3) return;
    const float bs = BLOCK_PX * std::max(0.1f, pixelScale);
    const float half = 0.3f * bs;
    auto fits = [&](float heightBlocks) {
        const float h = heightBlocks * bs;
        for (const auto& b : collBoxes) {
            if (x + half > b.x0 && x - half < b.x1 && y > b.topY && y - h < b.botY &&
                z + 0.3f > b.z0 && z - 0.3f < b.z1)
                return false;
        }
        return true;
    };
    if (!sneaking && !fits(1.8f) && fits(1.5f)) sneaking = true;
}

void Player::StepSwingClock(float dt) {
    swingTickAcc += dt * kSwingClockRate;
    while (swingTickAcc >= 1.0f) {
        swingTickAcc -= 1.0f;
        swingPhasePrev = swingPhaseNow;
        if (swinging) {
            ++swingPhaseTicks;
            if (swingPhaseTicks >= kSwingDurationTicks) {
                swingPhaseTicks = 0;
                swinging = false;
            }
        } else {
            swingPhaseTicks = 0;
        }
        swingPhaseNow = (float)swingPhaseTicks / (float)kSwingDurationTicks;
    }
    float delta = swingPhaseNow - swingPhasePrev;
    if (delta < 0.0f) delta += 1.0f;
    attackTime = swingPhasePrev + delta * swingTickAcc;
}

void Player::Swing() {
    const bool canRestart = !swinging || swingPhaseTicks >= kSwingRestartTicks || swingPhaseTicks < 0;
    if (!canRestart) return;
    swingPhaseTicks = -1;
    swinging = true;
}

float Player::Rand(float a, float b) {
    std::uniform_real_distribution<float> d(a, b);
    return d(rng);
}

void Player::Update(float dt) {
    animTime += dt * 20.0f;   

    if (grabbed) {
        aiIdleMode_ = 0; aiIdleDur_ = 0.0f; aiIdleWaves_ = 0; riding = false;
        
        
        ResetFallState();   
        noCatch = false;   
        fgHwndPrev = nullptr;   
        st = St::Idle;          
        vx = vy = 0;
        vz = 0;                 
        limbAmount += (0.0f - limbAmount) * std::min(1.0f, dt * 8.0f);   
        limbSwing += limbAmount * 20.0f * dt;

        float k = 1.0f - std::pow(0.75f, dt * 20.0f);
        cloakPx += (x - cloakPx) * k;
        cloakPy += (y - cloakPy) * k;
        
        
        
        float block = BLOCK_PX * std::max(0.1f, pixelScale);
        float dX = (cloakPx - x) / block;
        float dY = (cloakPy - y) / block;
        capeLean = std::clamp(dX * std::sin(bodyYaw) * 100.0f, 0.0f, 150.0f);
        capeFlap = std::clamp(-dY * 10.0f, -6.0f, 32.0f);
        capeLean2 = std::clamp(dX * std::cos(bodyYaw) * 100.0f, -20.0f, 20.0f);
        return;
    }

    if (manual) {
        
        if (aiIdleMode_ != 0) { aiIdleMode_ = 0; aiIdleWaves_ = 0; }
        if (aiIdleWait_ < 1.5f) aiIdleWait_ = 1.5f;
        
        int mv = (manualIn.right ? 1 : 0) - (manualIn.left ? 1 : 0);
        st = mv ? St::Walk : St::Idle;
        if (mv && !manualIn.back) facing = mv;   
        riding = manualIn.sit;
        sneaking = manualIn.sneak && !riding;
        
        ResolveCrouchForCeiling();
        faceMode = manualIn.moveIn ? 1 : (manualIn.moveOut ? 2 : 0);
        lookGoal = 0;
        lookDX = 0; lookDY = 0;
        if (manualIn.jump && onGround && !riding && !sleeping) {
            
            
            
            
            
            
            
            vy = -8.94f * BLOCK_PX * std::max(0.1f, pixelScale);
            onGround = false;
            noCatch = true;      
            survival::OnJump(*g_cur);   
        }
    } else if (aiHold && !sleeping) {
        
        st = St::Idle;
        if (aiIdleMode_ == 1) {                     
            riding = true;
            aiIdleDur_ -= dt;
            if (aiIdleDur_ <= 0.0f) {
                riding = false; aiIdleMode_ = 0;
                aiIdleWait_ = Rand(2.5f, 6.0f);
            }
        } else if (aiIdleMode_ == 2) {              
            riding = false;
            aiIdleDur_ -= dt;
            lookGoal = 1;                           
            if (lookTime < 20.0f) lookTime = 20.0f;
            aiIdleSwingT_ -= dt;
            if (aiIdleSwingT_ <= 0.0f && aiIdleWaves_ > 0) {
                Swing();
                --aiIdleWaves_;
                aiIdleSwingT_ = 0.36f;
            }
            if (aiIdleDur_ <= 0.0f) {
                aiIdleMode_ = 0;
                aiIdleWait_ = Rand(2.0f, 5.0f);
            }
        } else {
            riding = false;
            aiIdleWait_ -= dt;
            if (aiIdleWait_ <= 0.0f) {
                const float r = Rand(0.0f, 1.0f);
                if (r < 0.50f) {                    
                    aiIdleMode_ = 1;
                    aiIdleDur_ = Rand(4.5f, 10.0f);
                    riding = true;
                } else if (r < 0.88f) {             
                    aiIdleMode_ = 2;
                    aiIdleDur_ = Rand(2.2f, 3.8f);
                    aiIdleWaves_ = 2 + (int)Rand(0.0f, 2.99f);
                    aiIdleSwingT_ = 0.0f;
                    lookGoal = 1;
                    lookTime = 90.0f;
                } else {                            
                    aiIdleWait_ = Rand(1.5f, 3.0f);
                }
            }
        }
    } else if (!aiHold && !sleeping) {
        
        
        
        stLeft -= dt;
        if (st == St::Idle) {
            if (stLeft <= 0 && !gazeHold) {   
                st = St::Walk;
                stLeft = Rand(1.2f, 4.0f);
                facing = Rand(0, 1) < 0.5f ? -1 : 1;
                sneaking = Rand(0, 1) < 0.25f;   
                riding = false;
                faceMode = 0;
            }
        } else {
            if (stLeft <= 0) {
                st = St::Idle;
                stLeft = Rand(0.8f, 3.0f);
                riding = Rand(0, 1) < 0.15f;     
                if (!riding) {
                    float r = Rand(0, 1);
                    faceMode = r < 0.6f ? 0 : (r < 0.8f ? 1 : 2);
                }
            }
            if (onGround && Rand(0, 1) < dt * 0.25f) {
                vy = -8.4f * BLOCK_PX * std::max(0.1f, pixelScale);   
                onGround = false;
                noCatch = true;      
                survival::OnJump(*g_cur);   
            }
        }
    }

    
    
    if (!manual && !grabbed) {
        if (st != St::Idle) {
            lookGoal = 0;
            lookDX = 0; lookDY = 0;
        } else if (lookGoal == 1) {
            
            
            
            POINT mp;
            GetCursorPos(&mp);
            lookDX = mp.x - x;
            lookDY = mp.y - (y - (sneaking ? 1.27f : 1.62f) * BLOCK_PX * std::max(0.1f, pixelScale));
            float b = BLOCK_PX * std::max(0.1f, pixelScale);
            float dxB = lookDX / b;
            float dyB = -lookDY / b;
            const float DZ = 8.0f;
            lookYawMC = std::atan2(DZ, dxB) * 180.0f / PI - 90.0f;
            lookPitchMC = -std::atan2(dyB, std::sqrt(dxB * dxB + DZ * DZ)) * 180.0f / PI;
            lookTime -= dt * 20.0f;
            if (lookTime <= 0) lookGoal = 0;
        } else if (lookGoal == 2) {
            
            lookTime -= dt * 20.0f;
            lookDX = 0; lookDY = 0;
            if (lookTime <= 0) lookGoal = 0;
        } else if (!headOnlyAim) {              
            float pTick = 0.02f * dt * 20.0f;   
            if (Rand(0, 1) < pTick) {           
                lookGoal = 1;                                   
                lookTime = 40.0f + Rand(0, 40.0f);
            } else if (Rand(0, 1) < pTick) {
                lookGoal = 2;                                   
                lookGoalYaw = Rand(0, 2.0f * PI);               
                lookTime = 20.0f + Rand(0, 20.0f);
            }
        }
    }

    
    
    
    
    if (aimLatch) {
        float b = BLOCK_PX * std::max(0.1f, pixelScale);
        
        
        
        float eyeY = y - (sneaking ? 1.27f : 1.62f) * BLOCK_PX * std::max(0.1f, pixelScale);
        float dxB = (aimTx - x) / b;
        float dyB = -(aimTy - eyeY) / b;
        
        
        
        
        float depth = std::sqrt(dxB * dxB + aimDz * aimDz);
        lookPitchMC = -std::atan2(dyB, depth) * 180.0f / PI;
        if (lookPitchMC > 90.0f) lookPitchMC = 90.0f;
        if (lookPitchMC < -90.0f) lookPitchMC = -90.0f;
    }

    
    
    
    
    
    
    
    const float aiPace = (manual && aiHold) ? 0.68f : 1.0f;
    float speedBps = 4.317f * aiPace * (sneaking ? 0.3f : 1.0f) * (usingItem ? 0.2f : 1.0f);
    int dir = manual ? (manualIn.right ? 1 : 0) - (manualIn.left ? 1 : 0)
                     : ((st == St::Walk) ? facing : 0);
    int mvZ = manual ? (manualIn.moveIn ? 1 : 0) - (manualIn.moveOut ? 1 : 0) : 0;
    if (riding || sleeping) { dir = 0; mvZ = 0; }   
    
    
    
    bool kbTurn = manual && manualIn.turnMode;
    if (kbTurn) { dir = 0; mvZ = 0; }
    float Spx = BLOCK_PX * std::max(0.1f, pixelScale);
    if (onGround) {
        
        
        
        
        float tv = (st == St::Walk && !riding && !kbTurn)
                 ? speedBps * 0.98f * Spx * (manual && manualIn.back ? dir : facing) : 0.0f;
        vx += (tv - vx) * std::min(1.0f, dt * 12.0f);
        float tvz = mvZ * speedBps * 0.98f;
        vz += (tvz - vz) * std::min(1.0f, dt * 12.0f);
    } else {
        
        
        vx += dir * 0.02f * 400.0f * Spx * dt * aiPace * (sneaking ? 0.3f : 1.0f) * (usingItem ? 0.2f : 1.0f);
        vx *= std::pow(0.91f, dt * 20.0f);
        vz += mvZ * 8.0f * dt * aiPace * (sneaking ? 0.3f : 1.0f) * (usingItem ? 0.2f : 1.0f);   
        vz *= std::pow(0.91f, dt * 20.0f);
    }

    StepSwingClock(dt);

    
    
    
    
    
    
    float headTarget;
    float bodyTargetOverride = 0.0f;
    bool  hasBodyOverride = false;
    if (!manual) aimLatch = false;              
    else if (st == St::Walk && !headOnlyAim) aimLatch = false;  
                                                
                                                
                                                
    
    
    
    const bool gazeActive = gazeHold && !manual && st == St::Idle && !sleeping;
    if (gazeActive) {
        float gb = BLOCK_PX * std::max(0.1f, pixelScale);
        float gdxB = (gazeX - x) / gb;
        float gdz = z - gazeZ;
        float gyaw = std::atan2(-gdxB, -gdz);
        float geye = y - (sneaking ? 1.27f : 1.62f) * gb;
        float gdyB = -(gazeY - geye) / gb;
        float gpitch = -std::atan2(gdyB, std::sqrt(gdxB * gdxB + gdz * gdz)) * 180.0f / PI;
        lookPitchMC = std::clamp(gpitch, -90.0f, 90.0f);
        headTarget = gyaw;
        if (!headOnlyAim) { bodyTargetOverride = gyaw; hasBodyOverride = true; }
    } else if (aimLatch) {
        
        
        if (aimSide != 0) {
            headTarget = aimYawTarget;
            if (!headOnlyAim) {                 
                bodyTargetOverride = headTarget;
                hasBodyOverride = true;
            }
        } else {
            headTarget = headYaw;
        }
    } else if (lookGoal == 1 && st == St::Idle && !headOnlyAim) {
        headTarget = PI - lookYawMC * PI / 180.0f;   
        bodyTargetOverride = PI;                     
        hasBodyOverride = true;
    } else if (lookGoal == 2 && st == St::Idle) {
        headTarget = lookGoalYaw;         
    } else {
        
        
        int mxi = manual ? (manualIn.right ? 1 : 0) - (manualIn.left ? 1 : 0)
                         : ((st == St::Walk) ? facing : 0);
        if (st == St::Walk && std::abs(mvZ) > std::abs(mxi))
            headTarget = mvZ > 0 ? 0.0f : PI;
        else if (st == St::Walk)
            headTarget = -PI * 0.5f * facing;
        else
            headTarget = faceMode == 0 ? -PI * 0.5f * facing
                       : faceMode == 1 ? 0.0f : PI;
    }
    
    
    headYaw += wrapPi(headTarget - headYaw) * std::min(1.0f, dt * 15.0f);

    
    float xPrev = x;
    float zPrev = z;
    x += vx * dt;
    z += vz * dt;
    
    
    
    
    
    if (layer == 0 || layer == 3) {
        float bs2 = BLOCK_PX * std::max(0.1f, pixelScale);
        float half = 0.3f * bs2;
        float H = (sneaking ? 1.5f : 1.8f) * bs2;
        float xClip0 = x;
        
        
        
        
        
        
        
        
        
        
        
        for (const auto& b : collBoxes) {
            if (!(x + half > b.x0 && x - half < b.x1 && y > b.topY && y - H < b.botY &&
                  z + 0.3f > b.z0 && z - 0.3f < b.z1)) continue;
            
            
            const float eps = 0.02f * bs2;
            bool sliding = false;
            for (const auto& nb : collBoxes) {
                if (std::fabs(nb.z0 - b.z0) > 1e-4f || std::fabs(nb.z1 - b.z1) > 1e-4f ||
                    std::fabs(nb.topY - b.topY) > 1e-4f || std::fabs(nb.botY - b.botY) > 1e-4f)
                    continue;
                if (!((vx > 0.0f && std::fabs(nb.x1 - b.x0) <= eps) ||
                      (vx < 0.0f && std::fabs(nb.x0 - b.x1) <= eps))) continue;
                if (xPrev + half > nb.x0 && xPrev - half < nb.x1) { sliding = true; break; }
            }
            if (sliding) continue;
            
            
            
            if (vx > 0.0f && xPrev + half <= b.x0 + eps) { x = b.x0 - half; vx = 0.0f;
                Plog("[xclip] %s x=%.1f->%.1f y=%.1f z=%.2f box=[%.2f,%.2f]x[%.2f,%.2f] lay=%d\n",
                     b.wall ? "WALL" : "blk", xClip0, x, y, z, b.x0, b.x1, b.z0, b.z1, layer); }
            else if (vx < 0.0f && xPrev - half >= b.x1 - eps) { x = b.x1 + half; vx = 0.0f;
                Plog("[xclip] %s x=%.1f->%.1f y=%.1f z=%.2f box=[%.2f,%.2f]x[%.2f,%.2f] lay=%d\n",
                     b.wall ? "WALL" : "blk", xClip0, x, y, z, b.x0, b.x1, b.z0, b.z1, layer); }
        }
        if (x != xClip0)
            Plog("[xclip] x=%.1f->%.1f y=%.1f vx=%.1f H=%.1f layer=%d\n",
                 xClip0, x, y, vx, H, layer);
        
        
        
        
        float zClip0 = z;
        for (const auto& b : collBoxes) {
            if (z + 0.3f > b.z0 && z - 0.3f < b.z1 &&
                x + half > b.x0 && x - half < b.x1 && y > b.topY && y - H < b.botY) {
                
                
                
                
                
                
                
                if (vz > 0.0f && zPrev + 0.3f <= b.z0 + 0.02f) {
                    z = b.z0 - 0.3f; vz = 0.0f;
                    Plog("[zclip] %s pushZ0 z=%.3f box=[%.1f,%.1f] x=%.1f lay=%d\n",
                         b.wall ? "WALL" : "blk", zClip0, b.z0, b.z1, x, layer);
                } else if (vz < 0.0f && zPrev - 0.3f >= b.z1 - 0.02f) {
                    z = b.z1 + 0.3f; vz = 0.0f;
                    Plog("[zclip] %s pushZ1 z=%.3f box=[%.1f,%.1f] x=%.1f lay=%d\n",
                         b.wall ? "WALL" : "blk", zClip0, b.z0, b.z1, x, layer);
                }
            }
        }
    }
    
    
    if (z < 0.3f) { float zc = z; z = 0.3f; if (vz < 0.0f) vz = 0.0f;
        Plog("[zsb] front %.3f->0.3 vz=%.2f lay=%d\n", zc, vz, layer); }
    if (z > 1.7f) { float zc = z; z = 1.7f; if (vz > 0.0f) vz = 0.0f;
        Plog("[zsb] back %.3f->1.7 vz=%.2f lay=%d\n", zc, vz, layer); }
    
    
    
    {
        float bsW = BLOCK_PX * std::max(0.1f, pixelScale);
        float halfW = 0.3f * bsW;
        float HW = (sneaking ? 1.5f : 1.8f) * bsW;
        
        
        
        
        
        for (const auto& w : winBoxes) {
            if (y > w.sillY && y - HW < w.sillY &&
                x + halfW > w.l && x - halfW < w.r) {
                if (vz > 0.0f && zPrev + 0.3f <= w.z0 + 0.02f && z + 0.3f > w.z0) {
                    z = w.z0 - 0.3f; vz = 0.0f;
                    Plog("[sillbar] cross-sill push z=%.2f->%.2f y=%.1f sill=%.1f lay=%d\n",
                         z, w.z0 - 0.3f, y, w.sillY, layer);
                } else if (vz < 0.0f && zPrev - 0.3f >= w.z1 - 0.02f && z - 0.3f < w.z1) {
                    z = w.z1 + 0.3f; vz = 0.0f;
                }
            }
        }
        
        
        
        for (const auto& w : winBoxes) {
            if (z + 0.3f <= w.z0 || z - 0.3f >= w.z1) continue;      
            if (x + halfW <= w.l || x - halfW >= w.r) continue;      
            if (y > w.sillY || y - HW <= w.topY) continue;           
            if (!depthHost) {                                        
                depthHost = w.host; depthHostZ0 = w.z0; depthHostZ1 = w.z1;
            }
        }
    }
    
    
    
    
    if (layer == 3 && sneaking && onGround) {
        float bsz3 = BLOCK_PX * std::max(0.1f, pixelScale);
        float half3 = 0.3f * bsz3;
        auto supported = [&](float px, float pz) {
            for (const auto& b : collBoxes)
                if (std::fabs(b.topY - groundY) < 1.0f && px + half3 > b.x0 && px - half3 < b.x1 &&
                    pz + 0.3f > b.z0 && pz - 0.3f < b.z1) return true;
            
            
            
            
            for (const auto& w : winBoxes)
                if (std::fabs(w.sillY - groundY) < 1.0f && px + half3 > w.l && px - half3 < w.r &&
                    pz + 0.3f > w.z0 && pz - 0.3f < w.z1) return true;
            return false;
        };
        if (!supported(x, z)) {
            if (supported(xPrev, z)) { x = xPrev; vx = 0.0f; }
            else if (supported(x, zPrev)) { z = zPrev; vz = 0.0f; }
            else { x = xPrev; vx = 0.0f; z = zPrev; vz = 0.0f; }   
        }
    }
    if (layer == 2) {
        
        
        
        
        if (sneaking && onGround) {
            if (x < minX) x = minX;
            if (x > maxX) x = maxX;
        } else if (onGround && (x < minX || x > maxX)) {
            layer = 0; layerHwnd = nullptr;
            groundY = savedGroundY; minX = savedMinX; maxX = savedMaxX;   
            onGround = false;
        }
    } else if (layer == 1) {
        
        if (onGround) {
            if (x < minX + 14) { x = minX + 14; if (st == St::Walk) { facing = 1; stLeft = std::max(stLeft, 0.6f); } }
            if (x > maxX - 14) { x = maxX - 14; if (st == St::Walk) { facing = -1; stLeft = std::max(stLeft, 0.6f); } }
        }
    }

    
    
    
    
    
    float dxM = std::fabs(x - xPrev) / std::max(0.1f, pixelScale);
    float dzM = std::fabs(z - zPrev) * BLOCK_PX;
    float speedM = std::sqrt(dxM * dxM + dzM * dzM) / std::max(dt, 1e-4f);   
    float distPerTick = speedM / BLOCK_PX / 20.0f;
    float target = std::min(1.0f, distPerTick * 4.0f);
    limbAmount += (target - limbAmount) * std::min(1.0f, dt * 8.0f);   

    
    limbSwing += limbAmount * 20.0f * dt;

    
    
    float bodyTarget = bodyYaw;
    if (distPerTick * distPerTick > 0.0025f) {          
        float mvDx = x - xPrev;                         
        float mvDzB = z - zPrev;
        if (std::fabs(mvDx) >= std::fabs(mvDzB) * Spx) {
            bodyTarget = -PI * 0.5f * facing;           
            float dd = std::abs(wrapPi(headYaw - bodyTarget)) * 180.0f / PI;
            
            
            
            if (!headOnlyAim && dd > 95.0f && dd < 265.0f) bodyTarget += PI;
        } else {
            bodyTarget = mvDzB > 0 ? 0.0f : PI;         
            float dd = std::abs(wrapPi(headYaw - bodyTarget)) * 180.0f / PI;
            if (!headOnlyAim && dd > 95.0f && dd < 265.0f) bodyTarget += PI; 
        }
    }
    if (attackTime > 0.0f) bodyTarget = headYaw;        
    if (hasBodyOverride) bodyTarget = bodyTargetOverride;   
    bodyTarget += bodyYawBias;      

    
    bodyYaw += wrapPi(bodyTarget - bodyYaw) * (1.0f - std::pow(0.7f, dt * 20.0f));
    
    float hd = wrapPi(headYaw - bodyYaw);
    float lim = (headOnlyAim ? 150.0f : 50.0f) * PI / 180.0f;
    
    
    if (std::abs(hd) > lim) {
        if (headOnlyAim)
            headYaw = bodyYaw + (hd > 0 ? lim : -lim);   
                                                         
                                                         
        else
            bodyYaw += hd - (hd > 0 ? lim : -lim);       
    }

    
    
    if (aimLatch || gazeActive || (lookGoal == 1 && st == St::Idle)) {
        float maxP = 40.0f * dt * 20.0f;
        float pd = std::clamp(lookPitchMC - lookPitchCur, -maxP, maxP);
        lookPitchCur += pd;
    } else {
        lookPitchCur = 0.0f;
    }

    
    {
        float k = 1.0f - std::pow(0.75f, dt * 20.0f);
        cloakPx += (x - cloakPx) * k;
        cloakPy += (y - cloakPy) * k;
        float block = BLOCK_PX * std::max(0.1f, pixelScale);   
        float dX = (cloakPx - x) / block;                      
        float dY = (cloakPy - y) / block;
        
        
        
        
        capeLean = std::clamp(dX * std::sin(bodyYaw) * 100.0f, 0.0f, 150.0f);
        capeFlap = std::clamp(-dY * 10.0f, -6.0f, 32.0f)
                 + std::sin(walkDist * 6.0f) * 32.0f * bob;
        capeLean2 = std::clamp(dX * std::cos(bodyYaw) * 100.0f, -20.0f, 20.0f);
        
        walkDist += speedM / BLOCK_PX * 0.6f * dt;
        
        
        float tBob = (onGround && !riding) ? std::min(0.1f, speedM / BLOCK_PX / 20.0f) : 0.0f;
        float kb = 1.0f - std::pow(0.6f, dt * 20.0f);
        this->bob += (tBob - this->bob) * kb;
        if (riding) this->bob = 0.0f;
    }

    
    if (!onGround || y < groundY) {
        float vy0 = vy, y0v = y;   
        vy += 32.0f * BLOCK_PX * std::max(0.1f, pixelScale) * dt;
        float yPrev = y;
        y += vy * dt;
        
        StepFallDistance(y - yPrev, BLOCK_PX * std::max(0.1f, pixelScale));
        
        if (boundsR > boundsL) {
            if (x < boundsL + 14) { x = boundsL + 14; vx = -vx * 0.5f; }
            if (x > boundsR - 14) { x = boundsR - 14; vx = -vx * 0.5f; }
            if (y < boundsT + 16 && vy < 0) { y = boundsT + 16; vy = -vy * 0.5f; }
        }
        
        
        if (vy < 0.0f && (layer == 0 || layer == 3)) {
            float bsC = BLOCK_PX * std::max(0.1f, pixelScale);
            float halfC = 0.3f * bsC;
            float HC = (sneaking ? 1.5f : 1.8f) * bsC;
            float topPrev = (y - vy * dt) - HC, topCur = y - HC;
            for (const auto& b : collBoxes) {
                if (topPrev >= b.botY && topCur < b.botY &&
                    x + halfC > b.x0 && x - halfC < b.x1 &&
                    z + 0.3f > b.z0 && z - 0.3f < b.z1) {
                    Plog("[headhit] y=%.1f->%.1f bot=%.1f top=%.1f pin=%.1f vx=%.1f layer=%d\n",
                         y - vy * dt, y, b.botY, b.topY, b.botY + HC, vx, layer);
                    
                    
                    
                    y = b.botY + HC + 0.01f;
                    vy = 0.0f;
                    break;
                }
            }
            
            
            for (const auto& w : winBoxes) {
                if (topPrev >= w.sillY && topCur < w.sillY &&
                    x + halfC > w.l && x - halfC < w.r &&
                    z + 0.3f > w.z0 && z - 0.3f < w.z1) {
                    y = w.sillY + HC + 0.01f;
                    vy = 0.0f;
                    break;
                }
            }
        }
        
        
        
        if (vy > 0 && (layer == 0 || layer == 3) && !noCatch) {
            HWND fg = GetForegroundWindow();
            if (fg && IsWindow(fg) && !IsIconic(fg)) {
                RECT fr{};
                if (FAILED(DwmGetWindowAttribute(fg, DWMWA_EXTENDED_FRAME_BOUNDS, &fr, sizeof(fr))))
                    GetWindowRect(fg, &fr);
                float ftop = (float)fr.top;
                
                
                
                
                bool same = (fg == (HWND)fgHwndPrev);
                float tPrev = same ? fgTopPrev : ftop;
                fgHwndPrev = (void*)fg; fgTopPrev = ftop;
                if (x >= (float)fr.left && x <= (float)fr.right) {
                    
                    
                    
                    
                    
                    
                    bool inSlice = false;
                    for (const auto& w : winBoxes)
                        if (w.host == (void*)fg &&
                            z + 0.3f > w.z0 && z - 0.3f < w.z1) { inSlice = true; break; }
                    if (inSlice) {
                    float rT0 = yPrev - tPrev, rT1 = y - ftop;       
                    
                    
                    
                    
                    float wT = fabsf(ftop - tPrev);
                    
                    
                    
                    if (wT < 100.0f
                     && ((rT0 < 0 && rT1 >= 0) || (rT0 >= 0 && rT1 < 0))) {
                        float sT = rT0 / (rT0 - rT1);            
                        float catchY = tPrev + (ftop - tPrev) * sT;
                        Plog("[catch] TOP y=%.1f->%.1f ftop=%.1f catchY=%.1f x=%.1f\n",
                             yPrev, y, ftop, catchY, x);
                        {   
                            const float bsF = BLOCK_PX * std::max(0.1f, pixelScale);
                            TrimFallOvershoot((y - catchY) / bsF);
                            landedBlockId = -1;   
                            OnLand();
                        }
                        y = catchY; vy = 0; onGround = true;
                        groundY = ftop;
                        layer = 2; layerHwnd = (void*)fg; layerLeft = (float)fr.left;
                        minX = (float)fr.left; maxX = (float)fr.right;
                        x = std::clamp(x, minX + 14.0f, maxX - 14.0f);
                    }
                    }
                }
            }
        }
        
        
        if (y >= groundY && vy > 0) {
            {   
                const float bsF = BLOCK_PX * std::max(0.1f, pixelScale);
                TrimFallOvershoot((y - groundY) / bsF);
                landedBlockId = -1;
                OnLand();
            }
            y = groundY; vy = 0; onGround = true; noCatch = false; noCatchBlockCol = INT_MIN; noCatchBlockRow = INT_MIN;
            
            
            
            
            if (depthHost && std::fabs(groundY - savedGroundY) < 2.0f) {
                Plog("[land-home] z=%.2f->0.5 y=%.1f gy=%.1f\n", z, y, groundY);
                z = 0.5f; vz = 0.0f; depthHost = nullptr;
            }
        }
        
        
        
        
        
        if (vy > 0.0f && (layer == 0 || layer == 3)) {
            float bsy = BLOCK_PX * std::max(0.1f, pixelScale);
            float halfY = 0.3f * bsy;
            float yPrevE = y - vy * dt;          
            for (const auto& b : collBoxes) {
                if (b.noLand) continue;          
                if (yPrevE <= b.topY && y > b.topY &&
                    x + halfY > b.x0 && x - halfY < b.x1 &&
                    z + 0.3f > b.z0 && z - 0.3f < b.z1) {   
                    {   
                        const float bsF2 = BLOCK_PX * std::max(0.1f, pixelScale);
                        TrimFallOvershoot((y - b.topY) / bsF2);
                    }
                    y = b.topY;
                    break;
                }
            }
        }
        
        if (!grabbed && vy0 > 150.0f) {
            float vyExp = vy0 + 32.0f * BLOCK_PX * std::max(0.1f, pixelScale) * dt;
            if (fabsf(vy - vyExp) > 80.0f)
                Plog("[vy] %.1f->%.1f (exp %.1f) y %.1f->%.1f layer=%d onG=%d gY=%.1f\n",
                     vy0, vy, vyExp, y0v, y, layer, (int)onGround, groundY);
        }
    } else {
        y = groundY;
        noCatch = false;                 
        noCatchBlockCol = INT_MIN;
        noCatchBlockRow = INT_MIN;
    }

    
    
    
    
    
    
    if (!grabbed) {
        float bsE = BLOCK_PX * std::max(0.1f, pixelScale);
        float halfE = 0.3f * bsE;
        for (const auto& w : winBoxes) {
            if (z + 0.3f <= w.z0 || z - 0.3f >= w.z1) continue;
            if (x + halfE <= w.l || x - halfE >= w.r) continue;
            if (w.focused && onGround && std::fabs(y - w.topY) < 0.5f) { layer = 2; break; } 
        }
    }

    
    
    
    
    
    
    
    
    
    
    if (boundsR > boundsL) {
        const float lo = boundsL + 14.0f, hi = boundsR - 14.0f;
        if (x < lo) {
            x = lo;
            if (vx < 0.0f) vx = 0.0f;
            if (!manual && st == St::Walk && facing < 0) { facing = 1; stLeft = std::max(stLeft, 0.6f); }
        } else if (x > hi) {
            x = hi;
            if (vx > 0.0f) vx = 0.0f;
            if (!manual && st == St::Walk && facing > 0) { facing = -1; stLeft = std::max(stLeft, 0.6f); }
        }
    }
}


namespace {

constexpr float kHeadYawLimit = 50.0f * PI / 180.0f;

float ClampHeadYawOffset(float diff) {
    return std::max(-kHeadYawLimit, std::min(kHeadYawLimit, diff));
}

void ApplyStridePose(ModelPose& p, float amount, float pos) {
    p.armR.rx = std::cos(pos * 0.6662f + PI) * 2.0f * 0.5f * amount;
    p.armL.rx = std::cos(pos * 0.6662f) * 2.0f * 0.5f * amount;
    p.legR.rx = std::cos(pos * 0.6662f) * 1.4f * amount;
    p.legL.rx = std::cos(pos * 0.6662f + PI) * 1.4f * amount;
    p.legR.ry = 0.005f;  p.legL.ry = -0.005f;
    p.legR.rz = 0.005f;  p.legL.rz = -0.005f;
}

void ApplyRidePose(ModelPose& p) {
    p.riding = true;
    p.armR.rx += -PI / 5.0f;
    p.armL.rx += -PI / 5.0f;
    p.legR.rx = -1.4137167f; p.legR.ry = PI / 10.0f;  p.legR.rz = 0.07853982f;
    p.legL.rx = -1.4137167f; p.legL.ry = -PI / 10.0f; p.legL.rz = -0.07853982f;
    p.sitDrop = 10.0f;       
}

void ApplyHoldPose(ModelPose& p, bool mainHand, bool bow, bool spear, bool trident,
                   float headYawOff, float headPitch) {
    if (!mainHand) return;
    if (bow) {
        p.armR.ry = -0.1f + headYawOff;
        p.armL.ry = 0.1f + headYawOff + 0.4f;
        p.armR.rx = -PI / 2.0f + headPitch;
        p.armL.rx = -PI / 2.0f + headPitch;
    } else if (spear) {
        p.armR.rx = -PI / 2.0f + headPitch + 0.8f;
        p.armR.ry = -0.1f + headYawOff;
        p.armR.ry = std::clamp(p.armR.ry, -PI / 3.0f, PI / 3.0f);
        p.armR.rx = std::clamp(p.armR.rx, -2.0f * PI / 3.0f, PI / 6.0f);
    } else if (trident) {
        
        p.armR.rx = p.armR.rx * 0.5f - PI;
        p.armR.ry = 0.0f;
    } else {
        p.armR.rx = p.armR.rx * 0.5f - PI / 10.0f;
        p.armR.ry = 0.0f;
    }
}

void ApplyCrouchPose(ModelPose& p) {
    p.body.rx = 0.5f;
    p.armR.rx += 0.4f;
    p.armL.rx += 0.4f;
    p.legR.pz += 4.0f;
    p.legL.pz += 4.0f;
    p.head.py += 4.2f;
    p.body.py += 3.2f;
    p.armR.py += 3.2f;
    p.armL.py += 3.2f;
}

void ApplySleepPose(ModelPose& p, float t, int facing) {
    p.lieRot = (facing >= 0 ? 1.0f : -1.0f) * PI / 2.0f;
    const float breath = std::sin(t * 0.067f) * 0.06f;
    p.armR.rx = breath;            p.armL.rx = -breath;
    p.armR.rz = 0.10f;             p.armL.rz = -0.10f;
    p.legR.rx = 0.0f;              p.legL.rx = 0.0f;
}

void ApplyBreathPose(ModelPose& p, float t) {
    p.armR.rz += (std::cos(t * 0.09f) * 0.05f + 0.05f);
    p.armR.rx += std::sin(t * 0.067f) * 0.05f;
    p.armL.rz += -(std::cos(t * 0.09f) * 0.05f + 0.05f);
    p.armL.rx += -std::sin(t * 0.067f) * 0.05f;
}

void ApplyAttackPose(ModelPose& p, float attackTime) {
    if (attackTime <= 0.0f) return;
    const float a = attackTime;
    const float twist = std::sin(std::sqrt(a) * 2.0f * PI) * 0.2f;
    p.body.ry += twist;
    p.armR.px = -std::cos(twist) * 5.0f - (-5.0f);
    p.armR.pz =  std::sin(twist) * 5.0f;
    p.armL.px =  std::cos(twist) * 5.0f - 5.0f;
    p.armL.pz = -std::sin(twist) * 5.0f;
    p.armR.ry += twist;
    p.armL.ry += twist;
    p.armL.rx += twist;
    const float swing = 1.0f - std::pow(1.0f - a, 4.0f);
    const float arc = std::sin(swing * PI);
    const float dip = std::sin(a * PI) * -(0.0f - 0.7f) * 0.75f;
    p.armR.rx -= arc * 1.2f + dip;
    p.armR.ry += twist * 2.0f;
    p.armR.rz += std::sin(a * PI) * -0.4f;
}

}   

ModelPose Player::GetPose() {
    ModelPose p;
    const float amount = limbAmount;
    const float pos = limbSwing;
    const float t = animTime;

    ApplyStridePose(p, amount, pos);
    if (riding) ApplyRidePose(p);

    const float headYawOff = ClampHeadYawOffset(wrapPi(headYaw - bodyYaw));
    const float holdPitch = (aimLatch || (lookGoal == 1 && st == St::Idle))
                          ? std::clamp(lookPitchCur * PI / 180.0f, -1.3f, 1.3f) : 0.0f;
    
    
    ApplyHoldPose(p, holdingMainHand, holdingBow, holdingSpear, holdingTrident,
                  headYawOff, holdPitch);
    if (sneaking && !riding) ApplyCrouchPose(p);
    if (sleeping) ApplySleepPose(p, t, facing);
    ApplyBreathPose(p, t);
    ApplyAttackPose(p, attackTime);

    p.yRot = bodyYaw;
    p.headYawOff = headYawOff;
    p.head.ry = -p.headYawOff;   
    if (sleeping) {
        p.yRot = PI;
        p.headYawOff = 0;
        p.head.ry = 0;
        p.head.rx = 0;
        p.body.ry = 0;
    }
    
    if (aimLatch || (lookGoal == 1 && st == St::Idle)) {
        p.head.rx = std::clamp(lookPitchCur * PI / 180.0f, -PI / 2.0f, PI / 2.0f);
    }
    p.attackTime = attackTime;
    p.sneaking = sneaking && !riding;
    p.capeLean = capeLean;
    p.capeFlap = capeFlap;
    p.capeLean2 = capeLean2;

    
    if (sleeping) {
        p.head.rx = 0;
        p.sneaking = false;
    }

    
    p.headTop = 32.0f - p.head.py - p.sitDrop;
    if (sleeping) p.headTop = 12.0f;
    return p;
}

