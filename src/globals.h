

#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <climits>
#include <unordered_map>
#include <utility>
#include <string>
#include <vector>
#include <memory>
#include "renderer.h"
#include "registry.h"
#include "inventory.h"
#include "mining.h"
#include "survival.h"
#include "player.h"
#include "skin.h"
#include "model.h"
#include "brain.h"


constexpr float BLOCK_PX = 32.0f / 1.8f;


inline long long CellKey(int col, int row) {
    return ((long long)col << 32) | (long long)(unsigned int)row;
}


extern Renderer g_wr, g_vr, g_fr;





constexpr int PET_MAX = 4;          
constexpr int PET_SOCIAL_RANGE = 16;       
constexpr int PET_SOCIAL_MAX_MSGS = 12;    
constexpr int PET_SOCIAL_MAX_DEPTH = 2;    
constexpr float PET_SOCIAL_MSG_TTL = 30.0f; 
constexpr float PET_SOCIAL_LOG_TTL = 90.0f; 
constexpr int   PET_SOCIAL_LOG_MAX = 10;    

constexpr int PET_REL_MAX = 200;

void PetRelAdd(int idA, int idB, int delta, const char* why);   


enum PetEventKind {
    PET_EV_BREAK = 1,    
    PET_EV_PLACE = 2,    
    PET_EV_EXPLODE = 3,  
    PET_EV_MOB_HIT = 4,  
    PET_EV_PICKUP = 5,   
    PET_EV_SLEEP = 6,    
    PET_EV_GIFT = 7,     
};

void PetEventPush(int kind, int actor, int target, float x, float y, int aux = 0);

void PetFxEmote(int petId, const wchar_t* sym, float dur);
void PetFxWave(int petId, float dur);
void PetFxSparkle(int petId, int count);
void PetFxHop(int petId);
int  PetRelScore(int selfId, int otherId);                      
int  PetRelLevel(int selfId, int otherId);                      
const wchar_t* PetRelLevelName(int level);                      

struct PetHeardMsg {
    int fromId = 0;             
    std::wstring fromName;      
    std::wstring text;          
    unsigned seq = 0;           
    bool targeted = false;      
    bool toAll = false;         
    int depth = 0;              
    float age = 0.0f;           
    bool handled = false;       
};
struct GrabSample { float t; float x, y; };
struct Pet;



struct PetHotbarIdView {
    Pet* pt = nullptr;
    int& operator[](int i) const;
};
struct PetHotbarCntView {
    Pet* pt = nullptr;
    int& operator[](int i) const;
};
struct Pet {
    Pet();                          
    int id = 1;                     
    Player p;                       
    bool alive = false;             
    
    bool pendDown = false;          
    bool grabbing = false;          
    float downCX = 0, downCY = 0;   
    float grabDX = 0, grabDY = 0;   
    GrabSample mh[16] = {};         
    int mhN = 0;
    Brain brain;                    
    std::wstring name = L"Steve";   
    Skin skin;                      
    PlayerModel model;              
    int modelKey = -1;              
    HWND hwnd = nullptr;            
    std::unique_ptr<Renderer> r;    
    UINT cw = 128, ch = 160;        
    float prevY = 0.0f;             
    std::wstring sayText;           
    float sayT = 0.0f;              
    float sayDur = 0.0f;            
    unsigned saySeq = 0;            
    int sayTarget = 0;              
    int sayDepth = 0;               
    int sayNextDepth = 0;           
    unsigned heardSaySeq[PET_MAX] = {};   
    float socialCooldown = 0.0f;    
    std::vector<PetHeardMsg> heardMsgs;   
    
    std::vector<PetHeardMsg> socialLog;
    
    float approachCooldown = 0.0f;  
    int   approachTarget = 0;       
    float approachDelay = 0.0f;     
    float approachFaceDur = 3.0f;   
    float approachFollowDur = 0.0f; 
    int   approachRel = 0;          
    float gazeT = 0.0f;             
    int   gazeId = 0;               
    float waveT = 0.0f;             
    float waveNext = 0.0f;          
    float hopCooldown = 0.0f;       
    std::wstring emoteText;         
    float emoteT = 0.0f;            
    float emoteDur = 0.0f;          
    unsigned emoteSeq = 0;          
    
    float socialNeed = 0.0f;            
    float socialNeedCooldown = 0.0f;    
    unsigned lastEventSeq = 0;          
    float eventReactCooldown = 0.0f;    
    float eventSayCooldown = 0.0f;      
    bool  gazeWorld = false;            
    float gazeWX = 0, gazeWY = 0, gazeWZ = 0;
    unsigned placeSeq = 0;              
    int lastPlaceCol = 0, lastPlaceRow = 0, lastPlaceDeep = 0, lastPlaceId = -1;
    
    bool socialEnable = true;       
    bool socialApproach = true;     
    bool socialNeedEnable = true;   
    bool socialEventEnable = true;  
    bool socialEmoteEnable = true;  
    int  socialMaxDepth = PET_SOCIAL_MAX_DEPTH;   
    int  socialRange = PET_SOCIAL_RANGE;          
    
    int   relScore[PET_MAX + 1] = {};           
    float pairGainCooldown[PET_MAX + 1] = {};   
    int lastWx = INT_MIN, lastWy = INT_MIN;   
    bool sizeDirty = true;          
    int bandSync = -1;              
    bool aiManual = false;          
    bool showCape = true;           
    bool capeOF = true;             
    float tagScale = 1.0f;          
    bool showHitbox = false;        
    bool grabEnabled = true;        
    bool pinTop = false;            
    bool rbtnGlobal = false;        
    PartMesh capeMesh;              
    bool userManual = false;        
    
    GameMode gameMode = GameMode::Creative;   
    int hotbarSel = 0;              
    
    
    PlayerInventory inv;
    PetHotbarIdView hotbarInv;      
    PetHotbarCntView hotbarCount;   
    bool invOpen = false;           
    bool aiUiOpen = false;          
    int uiKind = 0;                 
    int uiFurnaceBand = 0;          
    int uiFurnaceCol = 0;
    int uiFurnaceRow = 0;
    int uiChestBand = 0;            
    int uiChestCol = 0;
    int uiChestRow = 0;
    float hotbarA = 0.0f;           
    int invTab = 0;                 
    int invScroll[6] = {};          
    float mouseCX = 0, mouseCY = 0; 
    float invRect[4] = {};          
    float invTabRects[2][4] = {};   
    float invBotRects[6][4] = {};   
    float invHbRect[4] = {};        
    float invMainRect[4] = {};      
    float invPanelX = 0, invPanelY = 0;   
    mining::MiningState mining;           
    survival::State surv;                 
};
inline int& PetHotbarIdView::operator[](int i) const { return pt->inv.slots[i].item; }
inline int& PetHotbarCntView::operator[](int i) const { return pt->inv.slots[i].count; }
inline Pet::Pet() { hotbarInv.pt = this; hotbarCount.pt = this; }
extern Pet    g_pets[PET_MAX];      
extern int    g_petCount;           
extern Pet*   g_cur;                



std::string SiblingContextUtf8(int petId, const char* facing);

std::string SocialLogSnapshotUtf8(int petId);



bool PetHoldFromBackpack(const std::wstring& spec);


bool PetHotbarCmd(const std::wstring& spec);
#define g_p (g_cur->p)              
#define g_brain (g_cur->brain)
#define g_name (g_cur->name)
#define g_skin (g_cur->skin)
#define g_model (g_cur->model)
#define g_modelKey (g_cur->modelKey)
#define g_r (*g_cur->r)
#define g_cw (g_cur->cw)
#define g_ch (g_cur->ch)
#define g_prevY (g_cur->prevY)
#define g_sayText (g_cur->sayText)
#define g_sayT (g_cur->sayT)
#define g_sayDur (g_cur->sayDur)
#define g_showCape (g_cur->showCape)
#define g_capeOF (g_cur->capeOF)
#define g_tagScale (g_cur->tagScale)
#define g_showHitbox (g_cur->showHitbox)
#define g_grabEnabled (g_cur->grabEnabled)
#define g_pinTop (g_cur->pinTop)
#define g_rbtnGlobal (g_cur->rbtnGlobal)
#define g_capeMesh (g_cur->capeMesh)
#define g_lastWx (g_cur->lastWx)
#define g_lastWy (g_cur->lastWy)
#define g_sizeDirty (g_cur->sizeDirty)
#define g_bandSync (g_cur->bandSync)
#define g_pendDown (g_cur->pendDown)
#define g_grabbing (g_cur->grabbing)
#define g_downCX (g_cur->downCX)
#define g_downCY (g_cur->downCY)
#define g_grabDX (g_cur->grabDX)
#define g_grabDY (g_cur->grabDY)
#define g_mhN (g_cur->mhN)
#define g_mh (g_cur->mh)
#define g_hotbarSel (g_cur->hotbarSel)
#define g_hotbarInv (g_cur->hotbarInv)
#define g_hotbarCount (g_cur->hotbarCount)
#define g_inv (g_cur->inv)                     
#define g_carried (g_cur->inv.carried.item)
#define g_carriedCount (g_cur->inv.carried.count)
#define g_invOpen (g_cur->invOpen)
#define g_hotbarA (g_cur->hotbarA)
#define g_invTab (g_cur->invTab)
#define g_invScroll (g_cur->invScroll)
#define g_mouseCX (g_cur->mouseCX)
#define g_mouseCY (g_cur->mouseCY)
#define g_invRect (g_cur->invRect)
#define g_invTabRects (g_cur->invTabRects)
#define g_invBotRects (g_cur->invBotRects)
#define g_invHbRect (g_cur->invHbRect)
#define g_invMainRect (g_cur->invMainRect)


extern float    g_scale;                


extern RECT     g_workRC;               
extern HWND     g_ipcHwnd;              
extern DWORD    g_mainTid;              
extern bool     g_manual, g_running, g_mcReady, g_loadingMc;
extern int      g_ctrlSlot;   



extern std::unordered_map<long long, int> g_world;   
extern std::unordered_map<long long, int> g_worldBg; 
extern float    g_worldOx;              
extern float    g_worldGround;          
extern bool     g_worldInit;
extern int      g_cw3d, g_ch3d;         
extern HWND     g_worldHwnd;            
extern bool     g_worldReady;
extern HWND     g_foreHwnd;             
extern float    g_worldStripTop;        
extern bool     g_foreReady;


extern HWND     g_viewHwnd;
extern bool     g_viewReady, g_viewVisible, g_viewTexOn;


extern volatile long g_conClearFg, g_conClearBg;   



std::vector<std::pair<RECT, std::wstring>> DeskIconBoxes();
