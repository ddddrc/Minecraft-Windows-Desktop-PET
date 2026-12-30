#pragma once
#include <random>
#include <vector>



struct PartPose {
    float px = 0, py = 0, pz = 0;
    float rx = 0, ry = 0, rz = 0;
};


struct ModelPose {
    float yRot = 0;          
    float headYawOff = 0;    
    float sitDrop = 0;       
    float lieRot = 0;        
                             
    float headTop = 32;      
    bool riding = false;
    bool sneaking = false;
    float attackTime = 0;    
    float deathRot = 0;      
    bool  hurtRed = false;   
    float capeLean = 0;      
    float capeFlap = 0;      
    float capeLean2 = 0;     
    PartPose body, head, armR, armL, legR, legL;
};


struct ManualInput {
    bool left = false, right = false;
    bool jump = false, sneak = false, sit = false;
    bool back = false;                      
                                            
    bool moveIn = false, moveOut = false;   
    
    
    bool turnMode = false;
};



class Player {
public:
    float x = 0, y = 0;           
    float vx = 0, vy = 0;
    float z = 0.5f, vz = 0;       
                                  
    float groundY = 0;            
    float minX = 0, maxX = 0;     
    int facing = 1;               
    bool onGround = true;
    float pixelScale = 4.0f;      

    bool manual = false;          
    bool aiHold = false;          
                                  
    bool sleeping = false;        
    ManualInput manualIn{};
    bool grabbed = false;         
    int layer = 0;                
    float savedGroundY = 0, savedMinX = 0, savedMaxX = 0;   
    void* layerHwnd = nullptr;    
    float layerLeft = 0;          
    float hangTime = 0;           
    void* fgHwndPrev = nullptr;   
    float fgTopPrev = 0, fgBotPrev = 0;   
    bool noCatch = false;         
    int  noCatchBlockCol = INT_MIN;   
    int  noCatchBlockRow = INT_MIN;   
    bool occluded = false;        
    bool topLayer = true;         
    
    
    float fallDistance = 0.0f;
    bool  justLanded = false;
    float landedFall = 0.0f;
    int   landedBlockId = -1;     
    void ResetFallState() { fallDistance = 0.0f; justLanded = false; landedFall = 0.0f; landedBlockId = -1; }
    void OnLand();                

    
    bool blockAbove = false;      
    int  blockCol = -1;           

    bool TryEnterWindow();        
    
    
    
    static float (*s_blockQuery)(float l, float t, float r, float b);
    
    static bool s_pinTop;

    
    bool ExitWindow();            
    void SyncWindowLayer(float left, float ground, float right, bool topAsGround, float dt);   
    bool EnterBlock(float topY, float l, float r);   
    void LeaveBlock(bool leap, int col, int row);   

    void SetGround(float top, float left, float right);
    void SetBounds(float l, float t, float r);   
    void Teleport(float px, float py);
    void Throw(float tvx, float tvy);            
    void Swing();                 
    void AimAt(float tx, float ty, float dz = 0.0f);   
                                                       
                                                       
                                                       
    bool  headOnlyAim = false;   
    float bodyYawBias = 0.0f;    
                                                       
    void ClearAim();                                          
    
    void SnapAimNow();        
    void SnapAimYawNow();     
    
    
    
    void SocialGaze(float tx, float ty, float tz);
    void ClearSocialGaze() { gazeHold = false; }
    bool gazeHold = false;                                    
    float gazeX = 0, gazeY = 0, gazeZ = 0;                    
    void BreakIdleLook() { lookGoal = 0; lookTime = 0; }      
                                                              
    float BodyYawDbg() const { return bodyYaw; }              
    float HeadYawDbg() const { return headYaw; }              
    bool  SneakingDbg() const { return sneaking; }            
    bool  RidingDbg() const { return riding; }                
    
    void RestoreSnapshot(float nx, float ny, float nz, float nvx, float nvy, float nvz,
                         int nfacing, bool nSleeping, bool nSneaking, bool nRiding,
                         bool nOnGround, float nBodyYaw, float nHeadYaw) {
        x = nx; y = ny; z = nz; vx = nvx; vy = nvy; vz = nvz;
        facing = nfacing >= 0 ? 1 : -1;
        onGround = nOnGround;
        sleeping = nSleeping;
        riding = nRiding;
        sneaking = nSneaking && !nRiding;
        bodyYaw = std::atan2(std::sin(nBodyYaw), std::cos(nBodyYaw));
        headYaw = std::atan2(std::sin(nHeadYaw), std::cos(nHeadYaw));
        st = St::Idle; stLeft = 1.0f;
        aiIdleMode_ = 0; aiIdleWait_ = 2.0f; aiIdleDur_ = 0.0f; aiIdleWaves_ = 0; aiIdleSwingT_ = 0.0f;
        lookGoal = 0; lookTime = 0; gazeHold = false;
        aimLatch = false; headOnlyAim = false; bodyYawBias = 0.0f;
        usingItem = false; holdingMainHand = false; holdingBow = false;
        holdingTrident = false; holdingSpear = false;
        grabbed = false; manual = false;
        ResetFallState();   
    }
    void SnapBodyYaw(float yaw) {                             
        bodyYaw = std::atan2(std::sin(yaw), std::cos(yaw));   
    }                                                         
    void SnapHeadYaw(float yaw) {                             
        headYaw = std::atan2(std::sin(yaw), std::cos(yaw));
    }
    bool AimReady() const;
                                                              
    void GetViewVec(float& vx, float& vy, float& vz) const;   
    
    
    void GetViewVecAt(float yawOverride, float& vx, float& vy, float& vz) const;
    
    float AimYawTarget() const { return aimYawTarget; }
                                                              
                                                              
                                                              
    bool Aiming() const { return aimLatch; }                  
    void Update(float dt);        
    ModelPose GetPose();

    
    
    struct BlockBox { float x0, x1, topY, botY; float z0, z1; bool noLand = false; bool wall = false; };   
    std::vector<BlockBox> collBoxes;

    
    
    
    
    struct WinBox { float l, r, sillY, topY; float z0, z1; void* host = nullptr; bool focused = false; };
    std::vector<WinBox> winBoxes;
    
    
    
    void*  depthHost = nullptr;
    float  depthHostZ0 = 0, depthHostZ1 = 0;   
    
    
    void*  sillHost = nullptr;
    float  sillHostL = 0;                      

    bool holdingMainHand = false;   
    bool holdingSpear = false;      
    bool holdingBow = false;        
    bool holdingTrident = false;    
    bool usingItem = false;         

private:
    enum class St { Idle, Walk };
    St st = St::Idle;
    float stLeft = 1.0f;
    std::mt19937 rng{ 20261019 };

    
    int   aiIdleMode_ = 0;      
    float aiIdleWait_ = 2.0f;   
    float aiIdleDur_ = 0.0f;    
    int   aiIdleWaves_ = 0;     
    float aiIdleSwingT_ = 0.0f; 

    
    float limbSwing = 0;    
    float limbAmount = 0;   
    float animTime = 0;     
    bool sneaking = false;
    bool riding = false;    
    int   faceMode = 0;     

    
    float headYaw = 0;
    float bodyYaw = 0;

    
    bool swinging = false;
    int   swingPhaseTicks = 0;  
    float swingPhaseNow = 0;    
    float swingPhasePrev = 0;   
    float swingTickAcc = 0;     
    float attackTime = 0;       

    
    float cloakPx = 0, cloakPy = 0;
    float capeLean = 0, capeFlap = 0, capeLean2 = 0;   
    float walkDist = 0;                 
    float bob = 0;                      

    
    float boundsL = 0, boundsT = 0, boundsR = 0;

    
    
    int   lookGoal = 0;
    float lookGoalYaw = 0;   
    float lookTime = 0;      
    float lookDX = 0, lookDY = 0;  
    float lookYawMC = 0, lookPitchMC = 0;   
    float lookPitchCur = 0;                 
    float aimTx = 0, aimTy = 0;             
    bool  aimLatch = false;                 
    int   aimSide = 0;                      
                                            
    float aimDz = 0.0f;                     
    float aimYawTarget = 0.0f;              
                                            

    float Rand(float a, float b);
    void ResolveCrouchForCeiling();   
    void StepSwingClock(float dt);    
    void StepFallDistance(float dyPx, float pxPerBlock);   
    void TrimFallOvershoot(float overBlocks);              
};
