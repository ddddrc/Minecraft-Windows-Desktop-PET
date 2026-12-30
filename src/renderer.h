#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include <cstdint>
#include "math3d.h"
#include "model.h"

struct Skin;



class Renderer {
public:
    bool Init(HWND hwnd, UINT w, UINT h);
    bool SetCanvasSize(UINT w, UINT h);
    bool SetSkin(const Skin& s);
    bool SetCape(const Skin& s);          
    bool SetCapeOF(const Skin& s);        
    
    
    static const int N_SKIN_SLOTS = 4;
    bool SetSkinSlot(int slot, const Skin& s);
    bool SetCapeSlot(int slot, const Skin& s);
    bool SetCapeOFSlot(int slot, const Skin& s);
    void SetSkinSlotCur(int slot) { skinSlotCur = (slot >= 0 && slot < N_SKIN_SLOTS) ? slot : 0; }
    int  SkinSlotCur() const { return skinSlotCur; }
    
    void SetHurtOverlay(bool on) { hurtOverlay = on; }
    bool BuildNametag(const std::wstring& name, float fontSize);
    
    void SetMcRoot(const std::wstring& root);   
    bool LoadFontFromMc();                       
    bool LoadBlockTextures();                    
    bool LoadMobTextures();                      
    
    bool LoadJarTexture(const char* rel, std::vector<uint8_t>& bgra, int& w, int& h);
    bool BuildShadow();   
    bool BuildWhite();    
    void BeginFrame();
    
    void PushShadow(float cx, float cy, float w, float h, float alpha, float z = 0.95f);
    
    void PushBox(const PartMesh& mesh, const Mat4& m, float zScale,
                 float r = 1.0f, float g = 1.0f, float b = 1.0f); 
    void PushCape(const PartMesh& mesh, const Mat4& m, float zScale, bool of,
                  float r = 1.0f, float g = 1.0f, float b = 1.0f); 
    
    
    
    
    void PushMobBox(const PartMesh& mesh, const Mat4& m, float zScale, int texIdx,
                    float r = 1.0f, float g = 1.0f, float b = 1.0f, float zBase = 0.5f);
    
    
    void PushWMobBox(const PartMesh& mesh, const Mat4& m, int texIdx,
                     float r = 1.0f, float g = 1.0f, float b = 1.0f);
    
    
    void PushBlockFace(float x0, float y0, float x1, float y1, float z, float shade, int defId);
    
    
    void PushBlockFaceV(float x0, float y0, float x1, float y1, float z,
                        const float v[4][3], int defId);
    
    
    void PushParticle(float x0, float y0, float x1, float y1, float z,
                      float u0, float v0, float u1, float v1, float shade, int defId);
    
    void PushUiSprite(float x0, float y0, float x1, float y1, float z,
                      float u0, float v0, float u1, float v1, int which, float a);
    
    
    
    
    
    void PushBlockIcon(float cx, float cy, float unit, int defId, float a, float z = 0.04f);
    
    void PushQuad(float x0, float y0, float x1, float y1, float z, float r, float g, float b, float a);
    
    
    enum GuiTex {
        GT_ITEMS_BG = 0,    
        GT_INV_BG = 1,      
        GT_TOP_SEL = 2,     
        GT_TOP_UNSEL = 9,   
        GT_BOT_SEL = 16,    
        GT_BOT_UNSEL = 23,  
        GT_SCROLLER = 30,   
        GT_SCROLLER_DIS = 31,
        GT_TEXT_FIELD = 32, 
        GT_TEXT_FIELD_HL = 33,
        
        GT_SURV_INV = 34,      
        GT_HEART_BG = 35,      
        GT_HEART_FULL = 36,    
        GT_HEART_HALF = 37,    
        GT_FOOD_EMPTY = 38,    
        GT_FOOD_FULL = 39,     
        GT_FOOD_HALF = 40,     
        GT_ASCII_FONT = 41,    
        GT_WHITE = 42,         
        GT_XP_BG = 43,         
        GT_XP_FILL = 44,       
        
        GT_HEART_BG_BLINK = 45,   
        GT_HEART_FULL_BLINK = 46, 
        GT_HEART_HALF_BLINK = 47, 
        
        GT_CRAFTING = 48,         
        GT_FURNACE = 49,          
        GT_FURNACE_LIT = 50,      
        GT_FURNACE_BURN = 51,     
        
        GT_CHEST = 52,
        N_GUI_TEX = 53
    };
    
    void PushUiTex(float x0, float y0, float x1, float y1, float z, int tex,
                   float u0, float v0, float u1, float v1, float a);
    
    void PushUiTexCol(float x0, float y0, float x1, float y1, float z, int tex,
                      float u0, float v0, float u1, float v1, float a,
                      float r, float g, float b);
    
    
    float UiTextWidth(const char* s, float px) const;
    float PushUiText(const char* s, float x, float y, float px, float z, float a,
                     float r = 1.0f, float g = 1.0f, float b = 1.0f, bool shadow = false);
    
    
    void PushNineSlice(float x0, float y0, float x1, float y1, float z, int tex, float gpx, float a);
    
    void PushTag(float cx, float cy, float w, float h, float alpha = 1.0f);
    void EndFrame();
    static const int N_BLOCK_DEF = 135;   
                                          
                                          
    
    
    
    
    static const int ITEM_BASE = 1000;
    static const int N_ITEM_DEF = 51;   
                                        
    
    
    static const int NEW_ITEM_BASE = 2000;
    static const int N_NEW_ITEM_DEF = 38;   
    
    static const int N_MOB_TEX = 5;     
    static bool IsItem(int id) { return id >= ITEM_BASE; }
    
    
    static const char* BlockDefName(int id);
    static const char* ItemDefName(int id);
    
    
    void PushItemSprite(int id, float cx, float cy, float w, float a, float z = 0.04f,
                        float rot = 0.0f);
    
    void PushItemCrumb(int id, float x0, float y0, float x1, float y1, float z, float a,
                       float uoNorm, float voNorm);
    
    
    
    
    
    void PushItemHeld(int id, const Mat4& m, float zScale, float a, float useSec = -1.0f,
                      float r = 1.0f, float g = 1.0f, float b = 1.0f);
    
    
    void PushBlockHeld(int defId, const Mat4& m, float zScale, float a,
                       float r = 1.0f, float g = 1.0f, float b = 1.0f);
    
    
    
    void PushTridentHeld(const Mat4& m, float zScale, float a,
                         float r = 1.0f, float g = 1.0f, float b = 1.0f);
    
    
    
    void PushArrow(float cx, float cy, float ang, float unit, float zBase, float zScale, float a, float axScale = 1.0f);

    
    
    void PushCritParticle(float x0, float y0, float x1, float y1, float z, float r, float g, float b);
    void PushLine(float x0, float y0, float x1, float y1, float z, float r, float g, float b, float a);
    
    
    
    
    
    
    void SetViewProj(const Mat4& vp) { wvp = vp; hasWvp = true; }
    
    
    bool wFlat = false;
    void SetFlat(bool f) { wFlat = f; }
    int dbgMeshVerts() const { return (int)meshVerts.size(); }
    bool dbgSkin() const { return skinSrv != nullptr; }
    void dbgMeshZ(float& mn, float& mx) const {
        mn = 1e9f; mx = -1e9f;
        for (const auto& v : meshVerts) { if (v.z < mn) mn = v.z; if (v.z > mx) mx = v.z; }
    }
    
    void PushWBox(const PartMesh& mesh, const Mat4& m, float lr, float lg, float lb);
    void PushWCape(const PartMesh& mesh, const Mat4& m, bool of);
    
    void PushWSolidBox(float x0, float y0, float z0, float x1, float y1, float z1,
                       float r, float g, float b, float a);
    
    
    void PushWGlassBox(float x0, float y0, float z0, float x1, float y1, float z1,
                       float r, float g, float b, float a, unsigned faceMask = 0x3Fu);
    
    
    void PushWBlock(float x0, float y0, float z0, float x1, float y1, float z1, int defId,
                    float lr, float lg, float lb, bool furnaceLit = false, int torchAttach = 0);
    
    
    void PushWBlockV(float x0, float y0, float z0, float x1, float y1, float z1, int defId,
                     const float vc[6][4][3], bool furnaceLit = false, int torchAttach = 0);
    
    
    void PushWChest(float x0, float y0, float z0, float x1, float y1, float z1,
                    float open, float lr, float lg, float lb, const float vc[6][4][3] = nullptr);
    
    
    void PushChestHeld(const Mat4& m, float zScale, float a, float r, float g, float b);
    
    
    
    
    void PushWDestroyStage(float x0, float y0, float x1, float y1, float z, int stage);
    
    
    
    void PushWDestroyStageBox(float x0, float y0, float z0, float x1, float y1, float z1, int stage);
    
    
    void PushWItemBlock(float wx, float wy, float wz, float spin, float size, int defId,
                        float lr, float lg, float lb);
    
    
    void PushWItemBlockSprite(int defId, float wx, float wy, float wz, float spin, float size,
                              float lr, float lg, float lb);
    
    void PushWItemSprite(int id, float wx, float wy, float wz, float spin, float size,
                         float lr, float lg, float lb);
    
    
    void PushWItemBed(float wx, float wyOrigin, float wz, float spin,
                      float lr, float lg, float lb);
    
    
    
    
    void PushWBedPiece(float x0, float y0, float z0, float z1, int facing, bool head,
                       const float vc[6][4][3]);
    
    void PushWLine(float x0, float y0, float z0, float x1, float y1, float z1,
                   float r, float g, float b, float a, float w = 0.03f, bool noDepth = false);
    
    
    
    void PushWDebugLine(float x0, float y0, float z0, float x1, float y1, float z1,
                        float r, float g, float b, float a, float wpx = 1.5f, bool noDepth = false);
    
    
    
    void PushWArrowView(float wx, float wy, float wz, float d3x, float d3y, float d3z);
    
    
    void PushWBoxFrame(float x0, float y0, float z0, float x1, float y1, float z1,
                       float r, float g, float b, float a, float w = 0.03f, bool noDepth = true,
                       bool thin = false);
    
    bool UpdateDynamicTex(int idx, const uint8_t* bgra, int w, int h);
    
    bool LoadDynamicTex(int idx, const wchar_t* path);
    
    
    void PushWTexQuad(float x0, float y0, float z, float x1, float y1,
                      int idx, float alpha, float light);
    
    
    void PushWDepthQuad(float x0, float y0, float z, float x1, float y1);
    
    void PushItemIcon(int id, float cx, float cy, float unit, float a, float z = 0.04f);
    
    
    void PushBedIcon(float cx, float cy, float w, float a, float z = 0.04f);
    
    
    void PushBedHeld(const Mat4& m, float zScale, float a, float r, float g, float b);
    
    
    bool UpdateSpeechTex(int idx, const uint8_t* bgra, int w, int h);
    
    
    void PushSpeechQuad(float cx, float cyTop, float w, float h, int idx, float alpha,
                        float uvU = 1.0f, float uvV = 1.0f);
    int SpeechTexSlot() const { return 30; }   
    
    const std::vector<uint8_t>& AsciiBits() const { return ascii; }
    int AsciiW() const { return asciiW; }
    float AsciiAdv(wchar_t c) const { return glyphAdv[(unsigned char)c]; }
    HANDLE Waitable() const { return waitable; }
    float TagW() const { return tagW; }
    float TagH() const { return tagH; }
    UINT  CanvasW() const { return cw; }
    UINT  CanvasH() const { return ch; }
    
    void SetClearColor(float r, float g, float b, float a) { clearCol[0]=r; clearCol[1]=g; clearCol[2]=b; clearCol[3]=a; }

private:
    
    
    
    
    struct Vert { float x, y, z; float u, v; float r, g, b, a; float w = 1.0f; };
    void EnsureVB(size_t vertCount);
    void CreateDepth(UINT w, UINT h);
    
    Mat4 wvp{}; bool hasWvp = false;
    float clearCol[4] = { 0, 0, 0, 0 };
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rastNoCull;    
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> dssNoWrite;  
    std::vector<Vert> wSolidVerts;   
    std::vector<Vert> wGlassVerts;   
    std::vector<Vert> wDepthVerts;   
    Microsoft::WRL::ComPtr<ID3D11BlendState> blendDepthOnly;   
    std::vector<Vert> speechVerts;   
    std::vector<std::pair<int, std::vector<Vert>>> wTexGroups;  
    std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> dynSrv;  
    
    std::vector<Microsoft::WRL::ComPtr<ID3D11Texture2D>> dynTex;
    std::vector<int> dynTexW, dynTexH;
    
    bool WProject(float x, float y, float z, Vert& v) const;
    
    bool MapVert(const Vec3& p, float zScale, Vert& v);
    
    
    
    void WClippedPoly(const Vert* in, int n, std::vector<Vert>& out);
    
    void WTri(const Vert* tri, std::vector<Vert>& out);
    
    
    
    
    void PushWFaces(std::vector<Vert>& out, float x0, float y0, float z0,
                    float x1, float y1, float z1, float r, float g, float b, float a, int defId,
                    float lr = 1.0f, float lg = 1.0f, float lb = 1.0f,
                    const float (*vvc)[4][3] = nullptr,
                    std::vector<Vert>* topOut = nullptr,
                    std::vector<Vert>* frontOut = nullptr,
                    unsigned faceMask = 0x3Fu, int frontBucketOverride = -1);
    
    void PushWTorchWorld(std::vector<Vert>& dst, float x0, float y0, float z0,
                         float x1, float y1, float z1, float lr, float lg, float lb,
                         const float (*vvc)[4][3], int torchAttach);

    HWND hwnd = nullptr;
    UINT cw = 0, ch = 0;
    int skinW = 64, skinH = 64;
    float tagW = 0, tagH = 0;

    Microsoft::WRL::ComPtr<ID3D11Device> dev;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swap;
    Microsoft::WRL::ComPtr<IDXGISwapChain2> swap2;
    HANDLE waitable = nullptr;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTex;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> dss;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthDisabled;   
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rast;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> psCrumbling;   
    Microsoft::WRL::ComPtr<ID3D11InputLayout> il;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blendCrumbling; 
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> skinSrv, capeSrv, capeOfSrv, tagSrv, whiteSrv, shadowSrv;
    
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> skinSlotSrv[N_SKIN_SLOTS], capeSlotSrv[N_SKIN_SLOTS], capeOfSlotSrv[N_SKIN_SLOTS];
    std::vector<Vert> meshSlotVerts[N_SKIN_SLOTS];   
    std::vector<Vert> capeSlotVerts[N_SKIN_SLOTS];   
    bool capeSlotOf[N_SKIN_SLOTS] = {};              
    int skinSlotCur = 0;                             
    bool hurtOverlay = false;                        

    Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp;
    Microsoft::WRL::ComPtr<IDCompositionTarget> target;
    Microsoft::WRL::ComPtr<IDCompositionVisual> visual;

    Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2d;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDev;
    Microsoft::WRL::ComPtr<IDWriteFactory> dw;

    std::vector<Vert> shadowVerts; 
    std::vector<Vert> meshVerts;   
    std::vector<Vert> capeVerts;   
    bool capeOfThisFrame = false;  
    std::vector<Vert> tagVerts;    
    std::vector<Vert> tagBgVerts;  
    
    static const int MAX_BLOCK_TEX = 192;
    std::vector<Vert> blockVerts[MAX_BLOCK_TEX];
    std::vector<Vert> partVerts[MAX_BLOCK_TEX];
    std::vector<Vert> overlayVerts;  
    std::vector<Vert> uiHotVerts;    
    std::vector<Vert> uiSelVerts;    
    UINT vbCap = 0;

    
    std::vector<uint8_t> ascii;    
    int asciiW = 0, asciiH = 0;
    float glyphAdv[256] = {};      
    void ScanAsciiGlyphs();        
    std::wstring tagName;
    float tagFp = 0;               

    
    struct BlockTex {
        std::vector<uint8_t> bgra;
        int w = 0, h = 0;
        float vSpan = 1.0f;   
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    };
    BlockTex hotbar, hotbarSel;    

    
    
    struct BlockDef {
        const char* top;    
        const char* side;   
        bool tint;          
    };
    BlockTex btex[MAX_BLOCK_TEX];  
    BlockTex guiTex[N_GUI_TEX];      
    std::vector<Vert> guiVerts[N_GUI_TEX];   
    BlockTex itemTex[N_ITEM_DEF];    
    std::vector<Vert> itemVerts[N_ITEM_DEF]; 
    BlockTex newItemTex[N_NEW_ITEM_DEF];     
    std::vector<Vert> newItemVerts[N_NEW_ITEM_DEF];   
    std::vector<Vert> heldNewVerts[N_NEW_ITEM_DEF]; 
    std::vector<Vert> heldVerts[N_ITEM_DEF]; 
    std::vector<Vert> bowPullVerts[3];       
    std::vector<Vert> heldTridentVerts;      
    BlockTex tridentTex;                     
    BlockTex spearHeldTex[7];                
    std::vector<Vert> arrowVerts;            
    BlockTex arrowsTex;                      
    BlockTex bowPullTex[3];                  
    std::vector<Vert> critVerts;             
    BlockTex critTex;                        
    BlockTex mobTex[N_MOB_TEX];              
    std::vector<Vert> mobVerts[N_MOB_TEX];   
    BlockTex bedItemTex;                     
    std::vector<Vert> bedItemVerts;          
    BlockTex bedTex;                         
    std::vector<Vert> bedVerts;              
    BlockTex chestAtlas;                     
    std::vector<Vert> chestVerts;            
    BlockTex destroyTex[10];                 
    std::vector<Vert> destroyVerts[10];      
    int nBtex = 0;                 
    int defTopIdx[N_BLOCK_DEF];    
    int defFrontIdx[N_BLOCK_DEF];  
    int furnaceFrontLitIdx = -1;   

    
    void EmitWGeneratedSprite(const BlockTex& t, std::vector<Vert>& dst,
                              float wx, float wy, float wz, float spin, float size,
                              float lr, float lg, float lb);
    
    void EmitGeneratedHeld(const BlockTex& t, std::vector<Vert>& dst, const Mat4& m,
                           float zScale, float a, float r, float g, float b);
};
