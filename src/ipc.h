










#pragma once

enum IpcCmd : unsigned long {
    IPC_STATUS    = 1,   
    IPC_NAME      = 2,   
    IPC_CAPE      = 3,   
    IPC_CAPEOF    = 4,   
    IPC_TAGSCALE  = 5,   
    IPC_MCPATH    = 6,   
    IPC_START     = 7,   
    IPC_STOP      = 8,   
    IPC_MANUAL    = 9,   
    IPC_HITBOX    = 10,  
    IPC_GRAB      = 11,  
    IPC_PINTOP    = 12,  
    IPC_RBTN      = 13,  
    IPC_VIEW      = 15,  
    IPC_VIEWTEX   = 16,  
    IPC_SAY       = 17,  
    IPC_OPEN      = 18,  
                         
    IPC_WALK      = 19,  
    IPC_WAVE      = 20,  
    IPC_BRAINSTOP = 21,  
    IPC_LOOK      = 22,  
    IPC_FOLLOW    = 23,  
    IPC_JUMP      = 24,  
    IPC_AIMODE    = 25,  
    IPC_CLICKICON = 26,  
                         
    IPC_ICONQ     = 27,  
    IPC_AIV       = 28,  
    IPC_MODEL     = 29,  
    IPC_KEY       = 30,  
    IPC_THINK     = 31,  
    IPC_BASE      = 32,  
    IPC_CLEARMEM  = 33,  
    IPC_DIG       = 34,  
    IPC_PLACE     = 35,  
    IPC_JUMPOON   = 36,  
    IPC_DANCE     = 37,  
    IPC_SLEEP     = 38,  
    IPC_SIT       = 39,  
    IPC_SKILL     = 45,  
                         
    IPC_INTERRUPT = 46,  
    IPC_BUSYQ     = 47,  
    IPC_UIAQ      = 48,  
                         
    IPC_UIAA      = 49,  
                         
                         
                         
    IPC_OVERLAY   = 51,  
                         
    IPC_UIAR      = 50,  
                         
    IPC_PATROL    = 41,  
    IPC_FPS       = 53,  
                         
    IPC_QUIT      = 14,  
    
    IPC_SUMMON    = 54,  
    IPC_DESPAWN   = 55,  
    IPC_SIBQ      = 56,  
                         
    IPC_HOTBARQ   = 57,  
                         
    IPC_VIEWFP    = 58,  
                         
    IPC_VIEWPET   = 59,  
    IPC_SESSION   = 60,  
    IPC_SAVE      = 61,  
    IPC_LOAD      = 62,  
    IPC_GAMEMODE  = 63,  
    IPC_GAMEMODE_ALL = 64,  
    IPC_MCCHAT    = 65,  
    IPC_MCCHATTEXT = 66, 
    IPC_USERMODE  = 68,  
    
};


struct SibQReq {
    void* req;          
    char  facing[12];   
};

struct IpcStatus {
    unsigned long mcReady;      
    unsigned long running;      
    unsigned long manual;       
    unsigned long loadingMc;    
    unsigned long showCape, capeOF;
    unsigned long showHitbox, grabEnabled, pinTop, rbtnGlobal;
    unsigned long tagScaleX10;
    unsigned long fgBlocks, bgBlocks, mobs;   
    unsigned long viewOn;                     
    unsigned long viewTexOn;                  
    long petX;                                
    long heading;                             
    long aiMode;                              
    unsigned long overlayOn;                  
    unsigned long viewFpOn;                   
    long viewPetId;                           
    unsigned long saveSessionOn;              
    unsigned long mcChatOn;                   
    wchar_t name[64];
};
